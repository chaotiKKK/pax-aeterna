#pragma once
#include "CoreMinimal.h"
#include "FPaxSectorSurvival.h"

/** Player-facing units and names for catalogue values, shared by setup and loadout UI. */
struct PAXGAME_API FPaxSurvivalCatalogPresentation
{
    static FString Modifier(EPaxSurvivalStat Stat,int32 Value);
    static FString ItemEffects(int32 Id);
    static FString WeaponBasics(int32 Id);
};
