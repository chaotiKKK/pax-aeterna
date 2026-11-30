#include "PaxShipVisualComponent.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "PaxMaterialLibrary.h"
#include "PaxShipVisualCatalog.h"
#include "PhysicsEngine/BodySetup.h"
#include "Misc/PackageName.h"
#include "UObject/SoftObjectPath.h"
#include "UObject/UObjectGlobals.h"
#if WITH_EDITOR
#include "AssetCompilingManager.h"
#endif

namespace
{
#if WITH_DEV_AUTOMATION_TESTS
	TFunction<UStaticMesh*(const FString&)> OptionalHullTestLoader;
#endif
	UStaticMesh* LoadOptionalMesh(const FString& Path)
	{
		if(Path.IsEmpty())return nullptr;
#if WITH_DEV_AUTOMATION_TESTS
		if(OptionalHullTestLoader)return OptionalHullTestLoader(Path);
#endif
		// Optional meshes are intentionally absent from legacy/public packages.
		if(!FPackageName::DoesPackageExist(FSoftObjectPath(Path).GetLongPackageName()))return nullptr;
		return LoadObject<UStaticMesh>(nullptr,*Path);
	}
	bool ValidHullBox(const FBox& Box)
	{
		if(!Box.IsValid||Box.Min.ContainsNaN()||Box.Max.ContainsNaN())return false;
		const FVector Size=Box.GetSize();
		return Size.X>UE_SMALL_NUMBER&&Size.Y>UE_SMALL_NUMBER&&Size.Z>UE_SMALL_NUMBER;
	}
	bool ValidOptionalMesh(const UStaticMesh* Mesh, const int32 (&Limits)[3])
	{
		if(!Mesh||Mesh->GetNumLODs()!=3||Mesh->GetStaticMaterials().Num()!=1||!Mesh->GetMaterial(0))return false;
		for(int32 Lod=0;Lod<3;++Lod)
			if(Mesh->GetNumSections(Lod)!=1||Mesh->GetNumTexCoords(Lod)<1
				||Mesh->GetNumTriangles(Lod)<=0||Mesh->GetNumTriangles(Lod)>Limits[Lod])return false;
		return true;
	}
	bool FitOptionalHull(UStaticMesh* Mesh, int32 HullId, const FBox& Stock, FTransform& Transform)
	{
		constexpr int32 StockStyleLimits[]={10000,4500,1200};
		constexpr int32 CruiserLimits[]={30000,9000,1200};
		constexpr int32 TerranCruiserLimits[]={30000,9000,2200};
		const bool bCruiser=HullId==3053||HullId==3028;
		const auto& Limits=HullId==3010?TerranCruiserLimits:(bCruiser?CruiserLimits:StockStyleLimits);
		if(!ValidOptionalMesh(Mesh,Limits)
			||!Mesh->GetBodySetup()||Mesh->GetBodySetup()->AggGeom.GetElementCount()==0)return false;
		const FBox Imported=Mesh->GetBoundingBox();
		if(!ValidHullBox(Stock)||!ValidHullBox(Imported))return false;
		const FVector A=Stock.GetSize(),B=Imported.GetSize();
		// Only accept an asset normalized for this recipe. Tiny import/bounds
		// differences are fitted exactly; a differently sized ship stays stock.
		if(FMath::Abs(B.X/A.X-1.)>.08||FMath::Abs(B.Y/A.Y-1.)>.08||FMath::Abs(B.Z/A.Z-1.)>.08
			||Imported.GetCenter().GetAbsMax()>B.GetMax()*.02+1.)return false;
		const FVector Scale=A/B;
		Transform=FTransform(FQuat::Identity,Stock.GetCenter()-Imported.GetCenter()*Scale,Scale);
		return true;
	}
	bool FitsOptionalModule(const UStaticMesh* Mesh, const FBox& Stock)
	{
		constexpr int32 Limits[]={3000,1200,320};
		if(!ValidOptionalMesh(Mesh,Limits)||!ValidHullBox(Stock))return false;
		const FBox Imported=Mesh->GetBoundingBox();
		if(!ValidHullBox(Imported))return false;
		const FVector Tolerance=Stock.GetSize()*.08;
		const FVector MinDifference=(Imported.Min-Stock.Min).GetAbs();
		const FVector MaxDifference=(Imported.Max-Stock.Max).GetAbs();
		return MinDifference.X<=Tolerance.X&&MinDifference.Y<=Tolerance.Y&&MinDifference.Z<=Tolerance.Z
			&&MaxDifference.X<=Tolerance.X&&MaxDifference.Y<=Tolerance.Y&&MaxDifference.Z<=Tolerance.Z;
	}
}

#if WITH_DEV_AUTOMATION_TESTS
void UPaxShipVisualComponent::SetOptionalHullLoaderForTesting(TFunction<UStaticMesh*(const FString&)> Loader)
{OptionalHullTestLoader=MoveTemp(Loader);}
#endif

UPaxShipVisualComponent::UPaxShipVisualComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetMobility(EComponentMobility::Movable);
}

void UPaxShipVisualComponent::Clear()
{
	for (UStaticMeshComponent* Mesh : Meshes)
	{
		if (IsValid(Mesh))
		{
			if (AActor* Owner = Mesh->GetOwner()) { Owner->RemoveInstanceComponent(Mesh); }
			Mesh->DestroyComponent();
		}
	}
	Meshes.Reset();
	LocalMuzzles.Reset();
	HullMaterial = nullptr;
	CurrentHullId = 0;
	CurrentCoreId = 0;
	CurrentModuleIds.Reset();
	CurrentAccent = FLinearColor::Transparent;
	CachedLocalVisualBounds = FBox(ForceInit);
	CachedDisplayLength = 0.0f;
	CachedDisplayScale = FVector::OneVector;
	bHasDisplayLength = false;
	bDisplayMaxDimension = false;
}

bool UPaxShipVisualComponent::MatchesDesign(int32 HullId, int32 CoreId, const TArray<int32>& ModuleIds, const FLinearColor& Accent) const
{
	return Meshes.Num() > 0 && CurrentHullId == HullId && CurrentCoreId == CoreId
		&& CurrentModuleIds == ModuleIds && CurrentAccent.Equals(Accent, .0001f);
}

bool UPaxShipVisualComponent::SetDesign(int32 HullId, int32 CoreId, const TArray<int32>& ModuleIds, const FLinearColor& Accent)
{
	if (MatchesDesign(HullId, CoreId, ModuleIds, Accent)) { LastError.Reset(); return true; }
	FPaxResolvedShipVisual Recipe;
	if (!FPaxShipVisualCatalog::Resolve(HullId, CoreId, ModuleIds, Recipe, LastError)) { return false; }
	if (GetOwner() == nullptr) { LastError = TEXT("Die Schiffsdarstellung hat keinen Besitzer."); return false; }
	TArray<UStaticMesh*> Loaded;
	Loaded.Add(LoadObject<UStaticMesh>(nullptr, *Recipe.HullAssetPath));
	for (const FPaxResolvedShipPart& Part : Recipe.Parts) { Loaded.Add(LoadObject<UStaticMesh>(nullptr, *Part.AssetPath)); }
	for (int32 Index = 0; Index < Loaded.Num(); ++Index)
	{
		if (Loaded[Index] == nullptr)
		{
			LastError = TEXT("Pflichtasset fehlt: ") + (Index == 0 ? Recipe.HullAssetPath : Recipe.Parts[Index - 1].AssetPath);
			return false;
		}
	}
	UStaticMesh* OptionalHull=LoadOptionalMesh(FPaxShipVisualCatalog::OptionalHullAssetPath(HullId));
	TArray<UStaticMesh*,TInlineAllocator<16>> OptionalModules;
	OptionalModules.Reserve(Recipe.Parts.Num());
	for(const FPaxResolvedShipPart& Part:Recipe.Parts)
	{
		const FString Path=Part.bWeapon?FPaxShipVisualCatalog::OptionalModuleAssetPath(Part.ModuleId,Recipe.Style):FString();
		OptionalModules.Add(Path.IsEmpty()?nullptr:LoadOptionalMesh(Path));
	}
	const TCHAR* MaterialName = Recipe.Style == 1 ? TEXT("M_PaxOrganic") : Recipe.Style == 2 ? TEXT("M_PaxCrystal") : TEXT("M_PaxHull");
	UMaterialInterface* Master = UPaxMaterialLibrary::LoadMaster(MaterialName);
	if (Master == nullptr) { LastError = TEXT("Das PBR-Schiffsmaterial fehlt: ") + FString(MaterialName); return false; }
#if WITH_EDITOR
	// Cold mesh/material loads may finish their render/parameter data later.
	// Resolve that data before constructing and assigning faction overrides;
	// waiting only at CaptureScene is too late for those initial assignments.
	FAssetCompilingManager::Get().FinishAllCompilation();
	// On-demand shader maps can exist before their jobs have been submitted.
	// Ensure the master is ready for its first draw before creating MID overrides.
	Master->EnsureIsComplete();
#endif
	const FBox StockHullBounds=Loaded[0]->GetBoundingBox();
	FTransform HullTransform=FTransform::Identity;
	const bool bImportedHull=FitOptionalHull(OptionalHull,HullId,StockHullBounds,HullTransform);
	if(bImportedHull)
	{
		Loaded[0]=OptionalHull;
#if WITH_EDITOR
		OptionalHull->GetMaterial(0)->EnsureIsComplete();
#endif
	}
	UMaterialInstanceDynamic* NewMaterial = UPaxMaterialLibrary::CreateHullInstance(this, FLinearColor::White, Accent, Recipe.Style);
	if (NewMaterial == nullptr) { LastError = TEXT("Das Schiffsmaterial konnte nicht erstellt werden."); return false; }
	NewMaterial->SetScalarParameterValue(TEXT("AccentStrength"), 2.8f);
	// Check every required input before replacing the last valid preview.
	Clear();
	HullMaterial = NewMaterial;
	CurrentHullId = HullId;
	CurrentCoreId = CoreId;
	CurrentModuleIds = ModuleIds;
	CurrentAccent = Accent;
	for (int32 Index = 0; Index < Loaded.Num(); ++Index)
	{
		UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(GetOwner());
		GetOwner()->AddInstanceComponent(Mesh);
		Mesh->SetupAttachment(this);
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetGenerateOverlapEvents(false);
		UStaticMesh* OptionalModule=Index>0?OptionalModules[Index-1]:nullptr;
		const FBox StockBounds=Index==0?StockHullBounds:Loaded[Index]->GetBoundingBox();
		const bool bImportedModule=Index>0&&FitsOptionalModule(OptionalModule,StockBounds);
#if WITH_EDITOR
		if(bImportedModule){OptionalModule->GetMaterial(0)->EnsureIsComplete();}
#endif
		Mesh->SetStaticMesh(bImportedModule?OptionalModule:Loaded[Index]);
		const FTransform Local = Index == 0 ? HullTransform : Recipe.Parts[Index - 1].RelativeTransformCm;
		Mesh->SetRelativeTransform(Local);
		if(!bImportedModule&&(Index!=0||!bImportedHull))
			for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot) { Mesh->SetMaterial(Slot, HullMaterial); }
		Mesh->SetVisibleInSceneCaptureOnly(bPreviewMode);
		Mesh->SetLightingChannels(!bPreviewMode, bPreviewMode, false);
		Mesh->RegisterComponent();
		Meshes.Add(Mesh);
		// Selection, camera scale and hardpoints continue to use the original
		// complete recipe envelope, independent of optional visual geometry.
		CachedLocalVisualBounds += Index==0?StockBounds:StockBounds.TransformBy(Mesh->GetRelativeTransform());
		if (Index > 0 && Recipe.Parts[Index - 1].bWeapon)
		{
			const FPaxResolvedShipPart& Part = Recipe.Parts[Index - 1];
			LocalMuzzles.Add(Part.DesignSlotIndex, FTransform(FRotator::ZeroRotator, Part.MuzzleOffsetCm) * Local);
		}
	}
	LastError.Reset();
	return true;
}

void UPaxShipVisualComponent::SetPreviewMode(bool bPreview)
{
	if (bPreviewMode == bPreview) { return; }
	bPreviewMode = bPreview;
	for (UStaticMeshComponent* Mesh : Meshes)
	{
		Mesh->SetVisibleInSceneCaptureOnly(bPreview);
		Mesh->SetLightingChannels(!bPreview, bPreview, false);
	}
}

FBox UPaxShipVisualComponent::GetLocalVisualBounds() const
{
	return CachedLocalVisualBounds;
}

void UPaxShipVisualComponent::SetDisplayLength(float LengthCm)
{
	if (bDisplayMaxDimension) { bHasDisplayLength = false; bDisplayMaxDimension = false; }
	const float Length = FMath::Max(1.0f, LengthCm);
	if (bHasDisplayLength && Length == CachedDisplayLength)
	{
		// Retain the existing API's ability to repair an externally changed scale.
		if (GetRelativeScale3D() != CachedDisplayScale) { SetRelativeScale3D(CachedDisplayScale); }
		return;
	}
	if (CachedLocalVisualBounds.IsValid && CachedLocalVisualBounds.GetSize().X > UE_SMALL_NUMBER)
	{
		CachedDisplayLength = Length;
		CachedDisplayScale = FVector(Length / CachedLocalVisualBounds.GetSize().X);
		bHasDisplayLength = true;
		if (GetRelativeScale3D() != CachedDisplayScale) { SetRelativeScale3D(CachedDisplayScale); }
	}
}

void UPaxShipVisualComponent::SetDisplayMaxDimension(float SizeCm,bool bPhysicalScale)
{
	if(!FMath::IsFinite(SizeCm))return;
	const float Size = FMath::Max(bPhysicalScale?1.e-9f:1.f, SizeCm);
	if (bDisplayMaxDimension && bHasDisplayLength && Size == CachedDisplayLength)
	{
		if (GetRelativeScale3D() != CachedDisplayScale) { SetRelativeScale3D(CachedDisplayScale); }
		return;
	}
	if (CachedLocalVisualBounds.IsValid && CachedLocalVisualBounds.GetSize().GetMax() > UE_SMALL_NUMBER)
	{
		CachedDisplayLength = Size;
		CachedDisplayScale = FVector(Size / CachedLocalVisualBounds.GetSize().GetMax());
		bHasDisplayLength = bDisplayMaxDimension = true;
		SetRelativeScale3D(CachedDisplayScale);
	}
}

bool UPaxShipVisualComponent::GetMuzzleTransform(int32 DesignSlotIndex, FTransform& OutWorldTransform) const
{
	if (const FTransform* Local = LocalMuzzles.Find(DesignSlotIndex))
	{
		OutWorldTransform = *Local * GetComponentTransform();
		return true;
	}
	return false;
}
