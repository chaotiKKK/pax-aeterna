#include "PaxSurvivalShipPresentation.h"
#include "FPaxCampaign.h"
#include "FPaxSectorSurvival.h"

namespace
{
const TCHAR* WeaponFamily(int32 WeaponId)
{
    // Existing arena weapons retain their rules and IDs; only their visual family is shared.
    static constexpr const TCHAR* Families[]={TEXT("kinetik"),TEXT("kinetik"),TEXT("ion"),TEXT("laser"),TEXT("ion"),
        TEXT("torpedo"),TEXT("graviton"),TEXT("jaeger"),TEXT("plasma"),TEXT("maser"),TEXT("laser"),TEXT("graviton"),TEXT("torpedo"),TEXT("maser"),TEXT("ion")};
    return WeaponId>=1&&WeaponId<=UE_ARRAY_COUNT(Families)?Families[WeaponId-1]:nullptr;
}
}
int32 FPaxSurvivalShipPresentation::PlayerHullId(int32 ArchetypeId)
{
    if(!FPaxSurvivalCatalog::Archetype(ArchetypeId))return 0;
    // All three public hulls have room for the complete six-weapon arena loadout.
    return ArchetypeId<=10?3009:ArchetypeId<=20?3051:3034;
}
int32 FPaxSurvivalShipPresentation::EnemyHullId(int32 Id)
{
    static constexpr int32 Hulls[]={3006,3033,3004,3044,3000,3032,3018};
    return Id>=1&&Id<=UE_ARRAY_COUNT(Hulls)?Hulls[Id-1]:0;
}
int32 FPaxSurvivalShipPresentation::CoreId()
{for(const auto& Core:FPaxCampaignCatalog::Cores())if(Core.Id>=10000)return Core.Id;return 6;}
int32 FPaxSurvivalShipPresentation::WeaponModuleId(int32 Id)
{
    const TCHAR* Family=WeaponFamily(Id);if(!Family)return 0;
    for(const auto& Module:FPaxCampaignCatalog::Modules())
        if(Module.Id>=20000&&Module.Kind==EPaxCampaignModuleKind::Weapon&&UTF8_TO_TCHAR(Module.Family.c_str())==FString(Family))return Module.Id;
    return 0;
}
EPaxSharedCombatKind FPaxSurvivalShipPresentation::WeaponKind(int32 Id)
{const TCHAR* Family=WeaponFamily(Id);return FPaxSharedCombatPresentation::WeaponFamily(Family?FString(Family):FString());}
bool FPaxSurvivalShipPresentation::ResolvePlayer(int32 Archetype,const TArray<int32>& WeaponIds,FPaxResolvedShipVisual& Recipe,FString& Error)
{
    TArray<int32> Modules;
    for(int32 Id:WeaponIds){const int32 Module=WeaponModuleId(Id);if(!Module){Error=TEXT("Weapon has no shared campaign presentation");return false;}Modules.Add(Module);}
    return FPaxShipVisualCatalog::Resolve(PlayerHullId(Archetype),CoreId(),Modules,Recipe,Error);
}
bool FPaxSurvivalShipPresentation::ResolveWeapon(int32 Id,int32 Archetype,FPaxModuleVisualRecipe& Recipe)
{return FPaxShipVisualCatalog::GetModule(WeaponModuleId(Id),Recipe,Archetype<=10?0:Archetype<=20?1:2);}
