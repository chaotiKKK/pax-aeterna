#pragma once

#include "CoreMinimal.h"

/** Visual IDs follow FPaxCampaignDesign, never the old AssetLibrary array index. */
struct PAXGAME_API FPaxHullVisualRecipe
{
	int32 HullId = 0;
	FString AssetPath;
	TArray<FTransform> HardpointsCm;
	FTransform CoreTransformCm = FTransform::Identity;
};

struct PAXGAME_API FPaxModuleVisualRecipe
{
	int32 Id = 0;
	FString AssetPath;
	FVector MuzzleOffsetCm = FVector::ZeroVector;
	bool bWeapon = false;
	bool bFlagshipOnly = false;
};

struct PAXGAME_API FPaxResolvedShipPart
{
	FString AssetPath;
	FTransform RelativeTransformCm = FTransform::Identity;
	FVector MuzzleOffsetCm = FVector::ZeroVector;
	FName HardpointName;
	int32 DesignSlotIndex = INDEX_NONE;
	int32 ModuleId = 0;
	bool bWeapon = false;
};

struct PAXGAME_API FPaxResolvedShipVisual
{
	int32 HullId = 0;
	int32 CoreId = 0;
	int32 Style = 0;
	FString HullAssetPath;
	TArray<FPaxResolvedShipPart> Parts;
};

class PAXGAME_API FPaxShipVisualCatalog
{
public:
	static bool GetHull(int32 HullId, FPaxHullVisualRecipe& OutRecipe);
	/** Optional presentation only; canonical recipes, IDs and mount transforms stay unchanged. */
	static FString OptionalHullAssetPath(int32 HullId);
	static FString OptionalModuleAssetPath(int32 ModuleId, int32 Style);
	static bool GetModule(int32 ModuleId, FPaxModuleVisualRecipe& OutRecipe, int32 Style = 0);
	static bool GetCore(int32 CoreId, FPaxModuleVisualRecipe& OutRecipe, int32 Style = 0);
	/** Resolves visual compatibility only. Campaign remains research/rule authority. */
	static bool Resolve(int32 HullId, int32 CoreId, const TArray<int32>& ModuleIds,
		FPaxResolvedShipVisual& OutRecipe, FString& OutError);
};
