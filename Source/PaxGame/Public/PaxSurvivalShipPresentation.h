#pragma once
#include "CoreMinimal.h"
#include "PaxShipVisualCatalog.h"
#include "PaxSharedCombatPresentation.h"

/** Arena presentation is an adapter over the canonical campaign ship catalogue. */
class PAXGAME_API FPaxSurvivalShipPresentation
{
public:
    static int32 PlayerHullId(int32 ArchetypeId);
    static int32 EnemyHullId(int32 EnemyDefinitionId);
    static int32 CoreId();
    static int32 WeaponModuleId(int32 WeaponId);
    static EPaxSharedCombatKind WeaponKind(int32 WeaponId);
    static bool ResolvePlayer(int32 ArchetypeId,const TArray<int32>& WeaponIds,FPaxResolvedShipVisual& Recipe,FString& Error);
    static bool ResolveWeapon(int32 WeaponId,int32 ArchetypeId,FPaxModuleVisualRecipe& Recipe);
};
