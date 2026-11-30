#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"

class AActor;
class UInstancedStaticMeshComponent;
class UStaticMesh;

/** Shared render-only debris. The owner supplies its clock and clears the pool between presentations. */
class PAXGAME_API FPaxRigidDebrisPool
{
public:
#if PLATFORM_ANDROID || PLATFORM_IOS
    static constexpr int32 Capacity = 12;
#else
    static constexpr int32 Capacity = 24;
#endif
    static constexpr int32 DefaultFragmentCount = 6;
    void LoadOptionalMeshes(AActor& Owner);
    UInstancedStaticMeshComponent* SetFactionMesh(AActor& Owner, int32 Faction, UStaticMesh* Mesh);
    UInstancedStaticMeshComponent* SetFactionMeshVariant(AActor& Owner, int32 Faction, UStaticMesh* Mesh,
        int32 VariantIndex);
    bool HasMeshes() const;
    bool Burst(int32 Faction, const FVector& Origin, double HullRadius, uint64 Seed,
        int32 FragmentCount = DefaultFragmentCount, FVector ImpulseDirection = FVector::ZeroVector);
    void Advance(float DeltaSeconds);
    void Clear();
    int32 NumActive() const { return ActiveCount; }

private:
    struct FFragment
    {
        FVector Origin;
        FVector Velocity;
        FVector SpinAxis;
        FQuat Rotation;
        double Lift = 0.;
        double Scale = 1.;
        double SpinRate = 0.;
        float Age = 0.f;
        float Lifetime = 0.f;

        FTransform Transform() const;
    };

    struct FFactionPool
    {
        struct FVariantPool
        {
            TWeakObjectPtr<UInstancedStaticMeshComponent> Instances;
            TArray<FFragment, TInlineAllocator<Capacity>> Active;
            double MeshRadius = 1.;
        };
        TArray<FVariantPool, TInlineAllocator<3>> Variants;
    };

    static constexpr int32 FactionCount = 3;
    static constexpr int32 MaxVariantsPerFaction = 3;
    FFactionPool Factions[FactionCount];
    int32 ActiveCount = 0;
    bool bLoadAttempted = false;
};
