#pragma once

#include "CoreMinimal.h"
#include "UObject/SoftObjectPath.h"

/** Stable presentation paths from Assets/Survival/catalog.json. Simulation IDs remain independent. */
namespace PaxSectorSurvivalAssets
{
    struct FWeaponPresentation
    {
        const TCHAR* Key;
        const TCHAR* Family;
        FLinearColor Color;
    };

    inline const FWeaponPresentation Weapons[] = {
        {TEXT("coil_lance"), TEXT("Ballistic"), {1.f, .56f, .21f}},
        {TEXT("fusillade"), TEXT("Ballistic"), {1.f, .30f, .12f}},
        {TEXT("ion_fan"), TEXT("Electric"), {.26f, .86f, 1.f}},
        {TEXT("prism_beam"), TEXT("Crystal"), {.83f, .52f, 1.f}},
        {TEXT("arc_relay"), TEXT("Electric"), {.32f, .63f, 1.f}},
        {TEXT("grav_torpedo"), TEXT("Heavy"), {.84f, .26f, .18f}},
        {TEXT("proxy_mine"), TEXT("Heavy"), {1.f, .46f, .21f}},
        {TEXT("drone_ring"), TEXT("Electric"), {.29f, 1.f, .78f}},
        {TEXT("plasma_bloom"), TEXT("Heavy"), {.72f, 1.f, .29f}},
        {TEXT("cryo_pulse"), TEXT("Crystal"), {.48f, .90f, 1.f}},
        {TEXT("shard_accelerator"), TEXT("Crystal"), {.91f, .72f, 1.f}},
        {TEXT("gravity_well"), TEXT("Heavy"), {.65f, .32f, .97f}},
        {TEXT("sunburst"), TEXT("Heavy"), {1.f, .70f, .20f}},
        {TEXT("disruptor_needle"), TEXT("Electric"), {.90f, .36f, .78f}},
        {TEXT("aegis_nova"), TEXT("Crystal"), {.66f, 1.f, .90f}},
    };
    inline constexpr const TCHAR* Enemies[] = {TEXT("scrapper"), TEXT("rift_runner"), TEXT("corsair"),
        TEXT("spore_bastion"), TEXT("siege_brute"), TEXT("prism_sentinel"), TEXT("relay_warden")};
    inline constexpr const TCHAR* Props[] = {TEXT("cargo_vault"), TEXT("power_relay"), TEXT("broken_bulkhead"),
        TEXT("crystal_spire"), TEXT("mycelium_vent"), TEXT("repair_anchor")};

    inline FSoftObjectPath Path(const TCHAR* Folder, const FString& Name)
    {
        return FSoftObjectPath(FString::Printf(TEXT("/Game/Pax/Survival/%s/%s.%s"), Folder, *Name, *Name));
    }

    inline const TCHAR* PlayerRace(int32 CharacterId)
    {
        static constexpr const TCHAR* Races[] = {TEXT("Terran"), TEXT("Organic"), TEXT("Crystal")};
        return CharacterId > 0 && CharacterId <= 30 ? Races[(CharacterId - 1) / 10] : nullptr;
    }

    inline const FWeaponPresentation* Weapon(int32 WeaponId)
    { return WeaponId > 0 && WeaponId <= UE_ARRAY_COUNT(Weapons) ? &Weapons[WeaponId - 1] : nullptr; }

    inline FSoftObjectPath PlayerAsset(int32 CharacterId, const TCHAR* Prefix, const TCHAR* Suffix = TEXT(""))
    {
        if (const TCHAR* Race = PlayerRace(CharacterId))
        { return Path(TEXT("Models/Players"), FString(Prefix) + Race + Suffix); }
        return {};
    }

    inline FSoftObjectPath PlayerMesh(int32 Id) { return PlayerAsset(Id, TEXT("SK_Survival_")); }
    inline FSoftObjectPath PlayerStaticFallback(int32 Id) { return PlayerAsset(Id, TEXT("SM_Survival_")); }
    inline FSoftObjectPath PlayerIdle(int32 Id) { return PlayerAsset(Id, TEXT("AN_Survival_"), TEXT("_Idle")); }
    inline FSoftObjectPath PlayerMove(int32 Id) { return PlayerAsset(Id, TEXT("AN_Survival_"), TEXT("_Move")); }

    inline FSoftObjectPath EnemyMesh(int32 Id)
    {
        return Id > 0 && Id <= UE_ARRAY_COUNT(Enemies)
            ? Path(TEXT("Models/Enemies"), FString(TEXT("SM_Survival_Enemy_")) + Enemies[Id - 1]) : FSoftObjectPath{};
    }

    inline FSoftObjectPath EnemySkeletalMesh(int32 Id)
    {
        return Id > 0 && Id <= UE_ARRAY_COUNT(Enemies)
            ? Path(TEXT("Models/Enemies"), FString(TEXT("SK_Survival_Enemy_")) + Enemies[Id - 1]) : FSoftObjectPath{};
    }

    inline FSoftObjectPath EnemyClip(int32 Id, const TCHAR* Motion)
    {
        return Id > 0 && Id <= UE_ARRAY_COUNT(Enemies)
            ? Path(TEXT("Models/Enemies"), FString::Printf(TEXT("AN_Survival_Enemy_%s_%s"), Enemies[Id - 1], Motion)) : FSoftObjectPath{};
    }

    inline FSoftObjectPath PropMesh(int32 Id)
    {
        return Id > 0 && Id <= UE_ARRAY_COUNT(Props)
            ? Path(TEXT("Models/Props"), FString(TEXT("SM_Survival_Prop_")) + Props[Id - 1]) : FSoftObjectPath{};
    }

    inline FSoftObjectPath WeaponAsset(int32 Id, const TCHAR* Folder, const TCHAR* Prefix, const TCHAR* Suffix = TEXT(""))
    {
        if (const auto* Spec = Weapon(Id)) { return Path(Folder, FString(Prefix) + Spec->Key + Suffix); }
        return {};
    }

    inline FSoftObjectPath WeaponMesh(int32 Id) { return WeaponAsset(Id, TEXT("Models/Weapons"), TEXT("SM_Survival_Weapon_")); }
    inline FSoftObjectPath FireSound(int32 Id) { return WeaponAsset(Id, TEXT("Audio"), TEXT("S_Survival_"), TEXT("_Fire")); }
    inline FSoftObjectPath HitSound(int32 Id) { return WeaponAsset(Id, TEXT("Audio"), TEXT("S_Survival_"), TEXT("_Hit")); }

    inline FSoftObjectPath FireEffect(int32 Id)
    {
        if (const auto* Spec = Weapon(Id)) { return Path(TEXT("VFX"), FString(TEXT("NS_Survival_Muzzle_")) + Spec->Family); }
        return {};
    }

    inline FSoftObjectPath HitEffect(int32 Id)
    {
        if (const auto* Spec = Weapon(Id)) { return Path(TEXT("VFX"), FString(TEXT("NS_Survival_Impact_")) + Spec->Family); }
        return {};
    }

    inline FSoftObjectPath MuzzleDetailEffect(int32 Id)
    { if (const auto* Spec = Weapon(Id)) { return Path(TEXT("VFX"), FString(TEXT("NS_Survival_MuzzleDetail_")) + Spec->Family); } return {}; }

    inline FSoftObjectPath ImpactDetailEffect(int32 Id)
    { if (const auto* Spec = Weapon(Id)) { return Path(TEXT("VFX"), FString(TEXT("NS_Survival_ImpactDetail_")) + Spec->Family); } return {}; }

    inline FSoftObjectPath DeathEffect(int32 Id)
    { if (const auto* Spec = Weapon(Id)) { return Path(TEXT("VFX"), FString(TEXT("NS_Survival_Death_")) + Spec->Family); } return {}; }

    inline FSoftObjectPath TrailEffect(int32 Id)
    { if (const auto* Spec = Weapon(Id)) { return Path(TEXT("VFX"), FString(TEXT("NS_Survival_Trail_")) + Spec->Family); } return {}; }

    inline FSoftObjectPath AmbientDustEffect() { return Path(TEXT("VFX"), TEXT("NS_Survival_Ambient_Dust")); }

    inline FSoftObjectPath ShieldEffect() { return Path(TEXT("VFX"), TEXT("NS_Survival_Shield")); }
    inline FSoftObjectPath TracerEffect() { return Path(TEXT("VFX"), TEXT("NS_Survival_Tracer")); }
    inline FLinearColor Accent(int32 Id) { const auto* Spec = Weapon(Id); return Spec ? Spec->Color : FLinearColor::White; }

    inline float PitchForEvent(int32 EventId)
    {
        const uint32 Mixed = (static_cast<uint32>(EventId) ^ 0x85ebca6bu) * 0x9e3779b1u;
        return .96f + .08f * (float((Mixed >> 13u) & 255u) / 255.f);
    }
}
