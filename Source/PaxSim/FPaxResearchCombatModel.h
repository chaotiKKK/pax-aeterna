#pragma once
#include <cstdint>

#ifndef PAXSIM_API
#define PAXSIM_API
#endif

/** Integer combat arithmetic shared by the campaign and portable reference tests. */
namespace PaxResearchCombat
{
enum class Family : int32_t { Laser, Maser, Kinetic, Torpedo, Plasma, Ion, Graviton, Fighter, Bomber, Bombardment };
struct Attack
{
    Family WeaponFamily = Family::Laser;
    int32_t Damage = 0; // catalog damage per hit; caller resolves each catalog salvo separately
    int32_t DamageBonusPercent = 0, HitBonusPercent = 0, IgnoreEvasionPercent = 0;
    int32_t ShieldPenetrationPercent = 0, ArmourPenetrationPercent = 0;
    int32_t CriticalPercent = 0, InstantKillPercent = 0;
    int32_t SystemFailurePercent = 0, ShieldOfflineRounds = 0, PlasmaDot = 0;
};
struct Defence
{
    int32_t Hull = 0, Shield = 0, Armour = 0, ArmourConstant = 1000;
    int32_t EvasionPercent = 0, PointDefencePercent = 0, LaserResistancePercent = 0;
    int32_t AbsorptionPercent = 0, HullDefencePercent = 0;
    bool Ablative = false, ShieldImmune = false;
};
struct HitResult
{
    bool Hit = false, Intercepted = false, Critical = false, Destroyed = false;
    int32_t ShieldDamage = 0, HullDamage = 0, DotPerRound = 0;
    int32_t DisableRounds = 0, ShieldOfflineRounds = 0;
};
// Each roll is an explicit integer in [0,99], supplied by the deterministic campaign.
PAXSIM_API HitResult ResolveHit(const Attack& Shot, const Defence& Target,
    int32_t HitRoll, int32_t CriticalRoll, int32_t EffectRoll, int32_t BaseHitPercent = 75);
PAXSIM_API int32_t Regenerate(int32_t Current, int32_t Maximum, int32_t Percent, int32_t Flat = 0);
}
