#include "FPaxResearchCombatModel.h"
#include <algorithm>
#include <limits>

namespace PaxResearchCombat
{
namespace
{
int32_t Percent(int32_t Value) { return std::clamp(Value,0,100); }
int32_t Bounded(int64_t Value) { return static_cast<int32_t>(std::clamp<int64_t>(Value,0,std::numeric_limits<int32_t>::max())); }
}
HitResult ResolveHit(const Attack& Shot, const Defence& Target, int32_t HitRoll,
    int32_t CriticalRoll, int32_t EffectRoll, int32_t BaseHitPercent)
{
    HitResult Result;
    if(Target.Hull<=0 || Shot.Damage<=0 || HitRoll<0 || HitRoll>99 || CriticalRoll<0
        || CriticalRoll>99 || EffectRoll<0 || EffectRoll>99) return Result;
    const int32_t Evasion=Percent(Target.EvasionPercent)*(100-Percent(Shot.IgnoreEvasionPercent))/100;
    const int64_t Chance=std::clamp<int64_t>(static_cast<int64_t>(Percent(BaseHitPercent))+Shot.HitBonusPercent-Evasion,0,100);
    if(HitRoll>=Chance) return Result;
    if((Shot.WeaponFamily==Family::Torpedo || Shot.WeaponFamily==Family::Fighter || Shot.WeaponFamily==Family::Bomber)
        && EffectRoll<Percent(Target.PointDefencePercent))
    { Result.Intercepted=true; return Result; }
    Result.Hit=true;
    if(Target.ShieldImmune) return Result;
    if(EffectRoll<Percent(Shot.InstantKillPercent))
    { Result.HullDamage=Target.Hull; Result.Destroyed=true; return Result; }

    int64_t Damage=static_cast<int64_t>(Shot.Damage)*(100+std::clamp(Shot.DamageBonusPercent,-100,10000))/100;
    Result.Critical=CriticalRoll<Percent(Shot.CriticalPercent);
    if(Result.Critical) Damage+=Damage/2;
    if(Shot.WeaponFamily==Family::Laser) Damage=Damage*(100-Percent(Target.LaserResistancePercent))/100;
    Damage=Damage*(100-Percent(Target.AbsorptionPercent))/100;
    const int64_t Bypass=Damage*Percent(Shot.ShieldPenetrationPercent)/100;
    const int64_t AtShield=std::min<int64_t>(std::max(0,Target.Shield),Damage-Bypass);
    Result.ShieldDamage=Bounded(AtShield);
    const int64_t Remaining=Damage-AtShield;
    const int64_t Armour=Shot.WeaponFamily==Family::Graviton ? 0:
        static_cast<int64_t>(std::max(0,Target.Armour))*(100-Percent(Shot.ArmourPenetrationPercent))/100;
    const int64_t Constant=std::max(1,Target.ArmourConstant);
    const int64_t Divisor=Armour+Constant;
    // Split before multiplying: even adversarial int32 profiles cannot overflow int64.
    int64_t HullDamage=(Remaining/Divisor)*Constant+(Remaining%Divisor)*Constant/Divisor;
    HullDamage=HullDamage*(100-Percent(Target.HullDefencePercent))/100;
    Result.HullDamage=Bounded(std::min<int64_t>(Target.Hull,HullDamage));
    Result.Destroyed=Result.HullDamage>=Target.Hull;
    if(!Result.Destroyed)
    {
        if(Shot.WeaponFamily==Family::Plasma)
            Result.DotPerRound=std::max(0,Shot.PlasmaDot)/(Target.Ablative ? 4:1);
        if(EffectRoll<Percent(Shot.SystemFailurePercent)) Result.DisableRounds=1;
        if(Shot.WeaponFamily==Family::Ion) Result.ShieldOfflineRounds=std::clamp(Shot.ShieldOfflineRounds,0,60);
    }
    return Result;
}
int32_t Regenerate(int32_t Current, int32_t Maximum, int32_t RecoveryPercent, int32_t Flat)
{
    if(Current<=0 || Maximum<=0) return std::max(0,Current);
    const int64_t Recovery=static_cast<int64_t>(Maximum)*Percent(RecoveryPercent)/100+std::max(0,Flat);
    return Bounded(std::min<int64_t>(Maximum,static_cast<int64_t>(Current)+Recovery));
}
}
