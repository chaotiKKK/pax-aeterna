#include "PaxRigidDebrisPool.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Math/RandomStream.h"
#include "Misc/PackageName.h"
#include "UObject/SoftObjectPath.h"

namespace
{
    constexpr const TCHAR* FragmentPaths[3][3] = {
        {
            TEXT("/Game/Pax/Generated/Meshy/VisualOverhaul_20261127/Meshes/SM_MeshyFragment_Terran.SM_MeshyFragment_Terran"),
            TEXT("/Game/Pax/Generated/Meshy/VisualOverhaul_20261128/Meshes/SM_MeshyFragment_Terran_ArmorShard.SM_MeshyFragment_Terran_ArmorShard"),
            TEXT("/Game/Pax/Generated/Meshy/VisualOverhaul_20261128/Meshes/SM_MeshyFragment_Terran_ReactorShard.SM_MeshyFragment_Terran_ReactorShard"),
        },
        {
            TEXT("/Game/Pax/Generated/Meshy/VisualOverhaul_20261127/Meshes/SM_MeshyFragment_Organic.SM_MeshyFragment_Organic"),
            TEXT("/Game/Pax/Generated/Meshy/VisualOverhaul_20261128/Meshes/SM_MeshyFragment_Organic_CarapaceShard.SM_MeshyFragment_Organic_CarapaceShard"),
            TEXT("/Game/Pax/Generated/Meshy/VisualOverhaul_20261128/Meshes/SM_MeshyFragment_Organic_BiostrutShard.SM_MeshyFragment_Organic_BiostrutShard"),
        },
        {
            TEXT("/Game/Pax/Generated/Meshy/VisualOverhaul_20261127/Meshes/SM_MeshyFragment_Crystalline.SM_MeshyFragment_Crystalline"),
            TEXT("/Game/Pax/Generated/Meshy/VisualOverhaul_20261128/Meshes/SM_MeshyFragment_Crystalline_PrismShard.SM_MeshyFragment_Crystalline_PrismShard"),
            TEXT("/Game/Pax/Generated/Meshy/VisualOverhaul_20261128/Meshes/SM_MeshyFragment_Crystalline_LatticeShard.SM_MeshyFragment_Crystalline_LatticeShard"),
        },
    };
    constexpr double VelocityDamping = 2.4;
}

FTransform FPaxRigidDebrisPool::FFragment::Transform() const
{
    const double Fraction = FMath::Clamp(double(Age) / Lifetime, 0., 1.);
    const double Travel = (1. - FMath::Exp(-VelocityDamping * Age)) / VelocityDamping;
    const FVector Position = Origin + Velocity * Travel + FVector::UpVector * (Lift * FMath::Sin(UE_PI * Fraction));
    const FQuat Orientation = FQuat(SpinAxis, SpinRate * Age) * Rotation;
    const double Shrink = 1. - FMath::SmoothStep(.54, 1., Fraction);
    return FTransform(Orientation, Position, FVector(Scale * Shrink));
}

void FPaxRigidDebrisPool::LoadOptionalMeshes(AActor& Owner)
{
    if (bLoadAttempted || Owner.GetNetMode() == NM_DedicatedServer) { return; }
    bLoadAttempted = true;
    for (int32 Faction = 0; Faction < FactionCount; ++Faction)
    {
        for (int32 Variant = 0; Variant < MaxVariantsPerFaction; ++Variant)
        {
            const FSoftObjectPath Path(FragmentPaths[Faction][Variant]);
            if (FPackageName::DoesPackageExist(Path.GetLongPackageName()))
            {
                SetFactionMeshVariant(Owner, Faction, Cast<UStaticMesh>(Path.TryLoad()), Variant);
            }
        }
    }
}

UInstancedStaticMeshComponent* FPaxRigidDebrisPool::SetFactionMesh(AActor& Owner, int32 Faction, UStaticMesh* Mesh)
{
    return SetFactionMeshVariant(Owner, Faction, Mesh, 0);
}

UInstancedStaticMeshComponent* FPaxRigidDebrisPool::SetFactionMeshVariant(AActor& Owner, int32 Faction,
    UStaticMesh* Mesh, int32 VariantIndex)
{
    if (Faction < 0 || Faction >= FactionCount || VariantIndex < 0 || VariantIndex >= MaxVariantsPerFaction
        || !Mesh || !Owner.GetRootComponent()) { return nullptr; }
    auto& Pool = Factions[Faction];
    Pool.Variants.SetNum(FMath::Max(Pool.Variants.Num(), VariantIndex + 1));
    auto& Variant = Pool.Variants[VariantIndex];
    if (auto* Existing = Variant.Instances.Get())
    {
        return Existing->GetStaticMesh() == Mesh ? Existing : nullptr;
    }
    const double Radius = Mesh->GetBounds().BoxExtent.GetMax();
    if (!FMath::IsFinite(Radius) || Radius <= UE_SMALL_NUMBER) { return nullptr; }
    const FString ComponentName = VariantIndex == 0
        ? FString::Printf(TEXT("CombatDebrisFaction%d"), Faction)
        : FString::Printf(TEXT("CombatDebrisFaction%dVariant%d"), Faction, VariantIndex);
    auto* Instances = NewObject<UInstancedStaticMeshComponent>(&Owner,
        FName(*ComponentName), RF_Transient);
    Instances->SetupAttachment(Owner.GetRootComponent());
    Instances->SetMobility(EComponentMobility::Movable);
    Instances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Instances->SetGenerateOverlapEvents(false);
    Instances->SetCanEverAffectNavigation(false);
    Instances->SetCastShadow(false);
    Instances->SetReceivesDecals(false);
    Instances->SetStaticMesh(Mesh);
    Instances->PreAllocateInstancesMemory(Capacity);
    Owner.AddInstanceComponent(Instances);
    Instances->RegisterComponent();
    Variant.Instances = Instances;
    Variant.MeshRadius = Radius;
    return Instances;
}

bool FPaxRigidDebrisPool::HasMeshes() const
{
    for (const auto& Pool : Factions)
    {
        for (const auto& Variant : Pool.Variants)
        {
            if (Variant.Instances.IsValid()) { return true; }
        }
    }
    return false;
}

bool FPaxRigidDebrisPool::Burst(int32 Faction, const FVector& Origin, double HullRadius, uint64 Seed,
    int32 FragmentCount, FVector ImpulseDirection)
{
    if (Faction < 0 || Faction >= FactionCount || ActiveCount >= Capacity || Origin.ContainsNaN()
        || !FMath::IsFinite(HullRadius) || HullRadius <= 0.) { return false; }
    auto& Pool = Factions[Faction];
    TArray<int32, TInlineAllocator<MaxVariantsPerFaction>> AvailableVariants;
    for (int32 VariantIndex = 0; VariantIndex < Pool.Variants.Num(); ++VariantIndex)
    {
        if (Pool.Variants[VariantIndex].Instances.IsValid()) { AvailableVariants.Add(VariantIndex); }
    }
    if (AvailableVariants.IsEmpty()) { return false; }
    if (ImpulseDirection.ContainsNaN()) { ImpulseDirection=FVector::ZeroVector; }
    ImpulseDirection=ImpulseDirection.GetSafeNormal();
    FRandomStream Random(static_cast<int32>(Seed ^ (Seed >> 32) ^ uint32(Faction + 1) * 0x9e3779b9u));
    const int32 Count = FMath::Min(FMath::Clamp(FragmentCount,1,Capacity), Capacity - ActiveCount);
    TArray<FTransform> NewTransforms[MaxVariantsPerFaction];
    for (int32 Slot = 0; Slot < AvailableVariants.Num(); ++Slot)
    {
        NewTransforms[Slot].Reserve((Count + AvailableVariants.Num() - 1) / AvailableVariants.Num());
    }
    const double Offset = Random.FRandRange(0.f, float(2. * UE_PI));
    for (int32 Index = 0; Index < Count; ++Index)
    {
        const int32 VariantSlot = Index % AvailableVariants.Num();
        auto& Variant = Pool.Variants[AvailableVariants[VariantSlot]];
        const double Angle = Offset + 2. * UE_PI * Index / Count + Random.FRandRange(-.22f,.22f);
        FVector Direction = FVector(FMath::Cos(Angle), FMath::Sin(Angle), Random.FRandRange(-.38f, .62f)).GetSafeNormal();
        if (!ImpulseDirection.IsNearlyZero())
        {
            Direction=(Direction+ImpulseDirection*.55).GetSafeNormal();
        }
        auto& Piece = Variant.Active.AddDefaulted_GetRef();
        Piece.Origin = Origin + Direction * (HullRadius * Random.FRandRange(.16f, .44f));
        Piece.Velocity = Direction * (HullRadius * Random.FRandRange(1.8f, 4.6f));
        Piece.SpinAxis = Random.VRand();
        Piece.Rotation = FQuat(Random.VRand(), Random.FRandRange(0.f, float(2. * UE_PI)));
        Piece.Lift = HullRadius * Random.FRandRange(.14f, .48f);
        Piece.Scale = HullRadius / Variant.MeshRadius * Random.FRandRange(.16f, .34f);
        Piece.SpinRate = Random.FRandRange(4.0f, 11.0f);
        Piece.Lifetime = Random.FRandRange(.72f, 1.18f);
        NewTransforms[VariantSlot].Add(Piece.Transform());
    }
    for (int32 Slot = 0; Slot < AvailableVariants.Num(); ++Slot)
    {
        if (!NewTransforms[Slot].IsEmpty())
        {
            if (auto* Instances = Pool.Variants[AvailableVariants[Slot]].Instances.Get())
            {
                Instances->AddInstances(NewTransforms[Slot], false, true, false);
            }
        }
    }
    ActiveCount += Count;
    return true;
}

void FPaxRigidDebrisPool::Advance(float DeltaSeconds)
{
    if (!ActiveCount || !FMath::IsFinite(DeltaSeconds) || DeltaSeconds <= 0.f) { return; }
    for (auto& Pool : Factions)
    {
        for (auto& Variant : Pool.Variants)
        {
            if (Variant.Active.IsEmpty()) { continue; }
            auto* Instances = Variant.Instances.Get();
            if (!Instances)
            {
                ActiveCount -= Variant.Active.Num();
                Variant.Active.Reset();
                continue;
            }
            for (int32 Index = Variant.Active.Num() - 1; Index >= 0; --Index)
            {
                auto& Piece = Variant.Active[Index];
                Piece.Age += DeltaSeconds;
                if (Piece.Age >= Piece.Lifetime)
                {
                    Variant.Active.RemoveAtSwap(Index, 1, EAllowShrinking::No);
                    --ActiveCount;
                }
            }
            if (Variant.Active.IsEmpty())
            {
                Instances->ClearInstances();
                continue;
            }
            for (int32 Index = Instances->GetInstanceCount() - 1; Index >= Variant.Active.Num(); --Index)
            {
                Instances->RemoveInstance(Index);
            }
            TArray<FTransform, TInlineAllocator<Capacity>> Transforms;
            for (const auto& Piece : Variant.Active) { Transforms.Add(Piece.Transform()); }
            Instances->BatchUpdateInstancesTransforms(0, TArrayView<const FTransform>(Transforms.GetData(), Transforms.Num()), true, true, true);
        }
    }
}

void FPaxRigidDebrisPool::Clear()
{
    for (auto& Pool : Factions)
    {
        for (auto& Variant : Pool.Variants)
        {
            if (auto* Instances = Variant.Instances.Get(); Instances && Instances->GetInstanceCount() > 0)
            { Instances->ClearInstances(); }
            Variant.Active.Reset();
        }
    }
    ActiveCount = 0;
}
