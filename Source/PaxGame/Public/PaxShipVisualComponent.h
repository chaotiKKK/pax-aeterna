#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "PaxShipVisualComponent.generated.h"

class UStaticMeshComponent;
class UStaticMesh;
class UMaterialInstanceDynamic;

/** One design assembly shared by the designer, fleet detail and live battle. */
UCLASS(ClassGroup=(Pax), meta=(BlueprintSpawnableComponent))
class PAXGAME_API UPaxShipVisualComponent : public USceneComponent
{
	GENERATED_BODY()
public:
	UPaxShipVisualComponent();
	bool SetDesign(int32 HullId, int32 CoreId, const TArray<int32>& ModuleIds, const FLinearColor& Accent);
	bool MatchesDesign(int32 HullId, int32 CoreId, const TArray<int32>& ModuleIds, const FLinearColor& Accent) const;
	void Clear();
	void SetDisplayLength(float LengthCm);
	void SetDisplayMaxDimension(float SizeCm,bool bPhysicalScale=false);
	void SetPreviewMode(bool bPreview);
	bool GetMuzzleTransform(int32 DesignSlotIndex, FTransform& OutWorldTransform) const;
	FBox GetLocalVisualBounds() const;
	const FString& GetLastError() const { return LastError; }
	int32 GetPartCount() const { return Meshes.Num(); }
	const TArray<TObjectPtr<UStaticMeshComponent>>& GetMeshes() const { return Meshes; }
	int32 GetHullId() const { return CurrentHullId; }
	int32 GetCoreId() const { return CurrentCoreId; }
#if WITH_DEV_AUTOMATION_TESTS
	/** Scoped fixtures can exercise missing/invalid optional assets without altering stock content. */
	static void SetOptionalHullLoaderForTesting(TFunction<UStaticMesh*(const FString&)> Loader);
#endif
private:
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Meshes;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> HullMaterial;
	TMap<int32, FTransform> LocalMuzzles;
	FString LastError;
	bool bPreviewMode = false;
	int32 CurrentHullId = 0;
	int32 CurrentCoreId = 0;
	TArray<int32> CurrentModuleIds;
	FLinearColor CurrentAccent = FLinearColor::Transparent;
	// Parts keep their relative geometry for the lifetime of one assembly.
	FBox CachedLocalVisualBounds = FBox(ForceInit);
	float CachedDisplayLength = 0.0f;
	FVector CachedDisplayScale = FVector::OneVector;
	bool bHasDisplayLength = false;
	bool bDisplayMaxDimension = false;
};
