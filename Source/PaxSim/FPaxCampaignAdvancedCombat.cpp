#include "FPaxCampaign.h"
#include "FPaxCombatBalance.h"
#include "FPaxTacticBalance.h"
#include "FPaxResearchCombatModel.h"
#include "FPaxCampaignInternal.h"
#include <map>
#include <set>
using namespace PaxCampaignInternal;

namespace
{
using namespace PaxResearchCombat;
int64_t Stat(const std::vector<FPaxResearchStatValue>& Values,const std::string& Key)
{
    const auto* Definition=FPaxResearchCatalog::StatByKey(Key);if(!Definition)return 0;
    for(const auto& Value:Values)if(Value.StatId==Definition->Id)return Value.Value;
    return 0;
}
int64_t Installed(const FPaxCampaign& Campaign,const FPaxCampaignDesign& Design,const std::string& Key)
{
    int64_t Value=0;
    for(int32_t Id:Design.ModuleIds)if(const auto* Module=Campaign.GetModuleDefinition(Id))Value+=Stat(Module->Stats,Key);
    return Value;
}
struct BattleRules
{
    int32_t BaseHitPercent, ArmourConstant, ShieldRegenerationPercent, DotRounds;
};
BattleRules ResolveBattleRules(bool UseGeneratedBalance)
{
    if(UseGeneratedBalance)
    {
        const auto& Budget=FPaxCombatBalance::Budget();
        return {Budget.BaseHitPercent,Budget.ArmourConstant,Budget.ShieldRegenerationPercent,Budget.DotRounds};
    }
    const auto& Budget=FPaxResearchCatalog::CombatBudget();
    return {Budget.BaseHitPercent,Budget.ArmourConstant,Budget.ShieldRegenerationPercent,Budget.DotRounds};
}
int32_t Bounded(int64_t V) {return static_cast<int32_t>(std::clamp<int64_t>(V,0,100000000));}
// Stance identity: Hold trades mobility for a steady firing solution and a
// braced hull; Breakthrough trades protection for closing speed and damage.
// The four doctrines keep distinct identities, but the identity budget is
// deliberately bounded: in the race matrix no single stance may turn a duel
// into a near-certain win. These values are the measured 33-67% band controls.
// Hold's braced hull pays for its fixed firing point, Breakthrough's closing
// speed already carries part of its damage edge, and Shield's counter shot
// against a stationary Hold line keeps that duel honest.
//
// Single source of truth for stance and counter numbers: the battle resolver
// below applies them; the player-facing tactic texts
// (PaxGame/Private/PaxCombatFeedbackScreen.cpp), the balance report and
// Tools/balance/generate_balance_report.py read them through
// FPaxTacticBalance() / FPaxTacticCounter* or parse this block. Keep code,
// UI texts, balance report and generator in sync whenever a value changes.
constexpr int32_t HoldHitBonusPercent=2;
constexpr int32_t HoldHullDefencePercent=3;
constexpr int32_t HoldFiringPointPercent=90;
constexpr int32_t BreakthroughDamageBonusPercent=14;
constexpr int32_t BreakthroughEvasionPenaltyPercent=0;
constexpr int32_t BreakthroughSpeedPercent=104;
constexpr int32_t BreakthroughClosingRangePercent=50;
constexpr int32_t ShieldAbsorptionBonusPercent=0;
constexpr int32_t ShieldDamagePenaltyPercent=0;
constexpr int32_t ShieldHullDefencePercent=3;
constexpr int32_t ShieldShieldRegenBonusPercent=2;
constexpr int32_t ShieldSpeedPercent=90;
constexpr int32_t OrganicCocoonShieldDamageBonusPercent=1;
constexpr int32_t KeepRangeEvasionBonusPercent=3;
constexpr int32_t KeepRangeDamagePenaltyPercent=0;
constexpr int32_t KeepRangeStandoffInnerPercent=72;
constexpr int32_t KeepRangeStandoffOuterPercent=90;
constexpr int32_t StandardSpeedPercent=100;
// Kinetic damage moves in whole points; a small accuracy trim avoids a full
// point of damage swinging the starter matchup disproportionately.
constexpr int32_t KineticHitAdjustmentPercent=-2;
// A shield formation deliberately closes its outer plates against plasma
// wash: the initial hit is already covered by absorption, while the lingering
// burn is scattered before it reaches the hull. Without this, organic plasma
// turns the shield mirror into a near-certain loss instead of a counter.
constexpr int32_t ShieldPlasmaDotResistancePercent=25;

// The four stances form a deliberate counter cycle. Generic accuracy, damage,
// evasion and armour already differentiate them; these small target-picture
// modifiers correct the remaining edges so the measured matrix stays inside
// the corridor without letting one stance dominate another.
int32_t TacticCounterHitPercent(EPaxCampaignTactic Attacker, EPaxCampaignTactic Defender)
{
    if (Attacker == EPaxCampaignTactic::Hold && Defender == EPaxCampaignTactic::Shield) return 1;
    if (Attacker == EPaxCampaignTactic::Shield && Defender == EPaxCampaignTactic::Hold) return 1;
    if (Attacker == EPaxCampaignTactic::Breakthrough && Defender == EPaxCampaignTactic::Hold) return 1;
    if (Attacker == EPaxCampaignTactic::Breakthrough && Defender == EPaxCampaignTactic::Shield) return 1;
    if (Attacker == EPaxCampaignTactic::KeepRange && Defender == EPaxCampaignTactic::Shield) return 0;
    if (Attacker == EPaxCampaignTactic::KeepRange && Defender == EPaxCampaignTactic::Breakthrough) return 1;
    if (Attacker == EPaxCampaignTactic::Breakthrough && Defender == EPaxCampaignTactic::KeepRange) return 1;
    if (Attacker == EPaxCampaignTactic::Shield && Defender == EPaxCampaignTactic::Breakthrough) return 5;
    if (Attacker == EPaxCampaignTactic::Shield && Defender == EPaxCampaignTactic::KeepRange) return 0;
    if (Attacker == EPaxCampaignTactic::KeepRange && Defender == EPaxCampaignTactic::Hold) return 2;
    if (Attacker == EPaxCampaignTactic::Hold && Defender == EPaxCampaignTactic::KeepRange) return 0;
    return 0;
}

int32_t TacticCounterDamagePercent(EPaxCampaignTactic Attacker, EPaxCampaignTactic Defender)
{
    if (Attacker == EPaxCampaignTactic::KeepRange && Defender == EPaxCampaignTactic::Hold) return 6;
    if (Attacker == EPaxCampaignTactic::KeepRange && Defender == EPaxCampaignTactic::Shield) return 3;
    if (Attacker == EPaxCampaignTactic::KeepRange && Defender == EPaxCampaignTactic::Breakthrough) return 7;
    if (Attacker == EPaxCampaignTactic::Breakthrough && Defender == EPaxCampaignTactic::Hold) return 3;
    if (Attacker == EPaxCampaignTactic::Breakthrough && Defender == EPaxCampaignTactic::Shield) return 0;
    if (Attacker == EPaxCampaignTactic::Breakthrough && Defender == EPaxCampaignTactic::KeepRange) return 2;
    if (Attacker == EPaxCampaignTactic::Hold && Defender == EPaxCampaignTactic::Shield) return 4;
    if (Attacker == EPaxCampaignTactic::Shield && Defender == EPaxCampaignTactic::Hold) return 5;
    if (Attacker == EPaxCampaignTactic::Hold && Defender == EPaxCampaignTactic::KeepRange) return 0;
    if (Attacker == EPaxCampaignTactic::Shield && Defender == EPaxCampaignTactic::Breakthrough) return 2;
    return 0;
}
Family WeaponFamily(const std::string& Key)
{
    if(Key=="maser")return Family::Maser;if(Key=="kinetik")return Family::Kinetic;
    if(Key=="torpedo")return Family::Torpedo;if(Key=="plasma")return Family::Plasma;
    if(Key=="ion")return Family::Ion;if(Key=="graviton")return Family::Graviton;
    if(Key=="jaeger")return Family::Fighter;if(Key=="bomber")return Family::Bomber;
    if(Key=="bombardement")return Family::Bombardment;return Family::Laser;
}
bool UsesAmmo(Family Weapon)
{
    return Weapon==Family::Torpedo || Weapon==Family::Fighter || Weapon==Family::Bomber;
}
int32_t EffectiveWeaponRange(const FPaxCampaignModuleDefinition& Module, Family Weapon, bool AutonomousDrones, bool SensorBoost)
{
    int32_t Range=Module.Range;
    if(Weapon==Family::Graviton)Range=100000;
    if(Weapon==Family::Fighter || Weapon==Family::Bomber)Range=AutonomousDrones?100000:std::max(Range,7500);
    return SensorBoost?Range*125/100:Range;
}
uint32_t Roll(uint64_t Seed,uint64_t Tick,int32_t Source,int32_t Target,int32_t Slot,int32_t Salvo,uint32_t Salt)
{
    // The battle seed is part of the roll. Without it every campaign seed used
    // the same hit sequence, so the balance matrix's "seeds" only varied the
    // opening geometry and its confidence intervals overstated the evidence.
    uint64_t Value=Seed^Tick^static_cast<uint64_t>(Source)*0x9e3779b97f4a7c15ULL^
        static_cast<uint64_t>(Target)*0xbf58476d1ce4e5b9ULL^static_cast<uint64_t>(Slot+1)*0x94d049bb133111ebULL^
        static_cast<uint64_t>(Salvo+1)*0xd6e8feb86659fd93ULL^Salt;
    Value^=Value>>30;Value*=0xbf58476d1ce4e5b9ULL;Value^=Value>>27;return static_cast<uint32_t>((Value^(Value>>31))%100);
}
int64_t DistanceSq(const FPaxCampaignShip& A,const FPaxCampaignShip& B)
{const int64_t X=static_cast<int64_t>(A.BattleX)-B.BattleX,Y=static_cast<int64_t>(A.BattleY)-B.BattleY;return X*X+Y*Y;}
void Move(FPaxCampaignShip& S,int32_t X,int32_t Y,int32_t Speed)
{
    const double DX=static_cast<double>(X)-S.BattleX,DY=static_cast<double>(Y)-S.BattleY,Length=std::hypot(DX,DY);
    if(Length<=Speed){S.BattleX=X;S.BattleY=Y;}
    else if(Length>0){S.BattleX+=static_cast<int32_t>(std::llround(DX*Speed/Length));S.BattleY+=static_cast<int32_t>(std::llround(DY*Speed/Length));}
    S.BattleX=std::clamp(S.BattleX,-12000,12000);S.BattleY=std::clamp(S.BattleY,-12000,12000);
}
void FollowEscortTarget(FPaxCampaignShip& Ship,const FPaxCampaignShip& Target,int32_t Speed)
{
    const double Remaining=std::sqrt(static_cast<double>(DistanceSq(Ship,Target)))-FPaxCampaign::EscortFollowDistance;
    const int32_t Step=std::min(Speed,static_cast<int32_t>(Remaining));
    if(Step>0) Move(Ship,Target.BattleX,Target.BattleY,Step);
}

void MoveIntoStandoffBand(FPaxCampaignShip& Ship, const FPaxCampaignShip& Target, int32_t Range, int32_t Speed)
{
    if (Range<=0) return;
    const int64_t Inner=std::max(1,Range*KeepRangeStandoffInnerPercent/100);
    const int64_t Outer=std::max<int64_t>(Inner,Range*KeepRangeStandoffOuterPercent/100);
    const int64_t Gap=DistanceSq(Ship,Target);
    if (Gap>=Inner*Inner && Gap<=Outer*Outer) return;

    const double X=static_cast<double>(Ship.BattleX)-Target.BattleX;
    const double Y=static_cast<double>(Ship.BattleY)-Target.BattleY;
    const double Length=std::hypot(X,Y);
    const double Mid=(Inner+Outer)*0.5;
    const double DirectionX=Length>0?X/Length:(Ship.OwnerEmpireId==0?-1.0:1.0);
    const double DirectionY=Length>0?Y/Length:0.0;
    Move(Ship,Target.BattleX+static_cast<int32_t>(std::llround(Mid*DirectionX)),
        Target.BattleY+static_cast<int32_t>(std::llround(Mid*DirectionY)),Speed);
}
}

const FPaxTacticBalanceValues& FPaxTacticBalance()
{
    static const FPaxTacticBalanceValues Values=[]
    {
        FPaxTacticBalanceValues V;
        V.HoldHitBonusPercent=HoldHitBonusPercent;
        V.HoldHullDefencePercent=HoldHullDefencePercent;
        V.HoldFiringPointPercent=HoldFiringPointPercent;
        V.BreakthroughDamageBonusPercent=BreakthroughDamageBonusPercent;
        V.BreakthroughEvasionPenaltyPercent=BreakthroughEvasionPenaltyPercent;
        V.BreakthroughSpeedPercent=BreakthroughSpeedPercent;
        V.BreakthroughClosingRangePercent=BreakthroughClosingRangePercent;
        V.ShieldAbsorptionBonusPercent=ShieldAbsorptionBonusPercent;
        V.ShieldDamagePenaltyPercent=ShieldDamagePenaltyPercent;
        V.ShieldHullDefencePercent=ShieldHullDefencePercent;
        V.ShieldShieldRegenBonusPercent=ShieldShieldRegenBonusPercent;
        V.ShieldSpeedPercent=ShieldSpeedPercent;
        V.ShieldPlasmaDotResistancePercent=ShieldPlasmaDotResistancePercent;
        V.KeepRangeEvasionBonusPercent=KeepRangeEvasionBonusPercent;
        V.KeepRangeDamagePenaltyPercent=KeepRangeDamagePenaltyPercent;
        V.KeepRangeStandoffInnerPercent=KeepRangeStandoffInnerPercent;
        V.KeepRangeStandoffOuterPercent=KeepRangeStandoffOuterPercent;
        V.StandardSpeedPercent=StandardSpeedPercent;
        return V;
    }();
    return Values;
}
int32_t FPaxTacticCounterHitPercent(EPaxCampaignTactic Attacker,EPaxCampaignTactic Defender)
{
    return TacticCounterHitPercent(Attacker,Defender);
}
int32_t FPaxTacticCounterDamagePercent(EPaxCampaignTactic Attacker,EPaxCampaignTactic Defender)
{
    return TacticCounterDamagePercent(Attacker,Defender);
}

namespace
{
int64_t IntegerSqrt(int64_t Value)
{
    int64_t Result=0,Bit=int64_t{1}<<62;
    while(Bit>Value)Bit>>=2;
    while(Bit)
    {
        if(Value>=Result+Bit){Value-=Result+Bit;Result=(Result>>1)+Bit;}
        else Result>>=1;
        Bit>>=2;
    }
    return Result;
}
// 0.7.0 readability targeting: the most dangerous contact wins, not merely
// the closest one. Wounded contacts gain a finish bonus so a battle does not
// leave crippled capitals alive behind a screen of fresh escorts. The score
// is pure integer math and deterministic for replays and lockstep.
int64_t ThreatScore(const FPaxCampaign& Campaign,const FPaxCampaignShip& Observer,const FPaxCampaignShip& Candidate)
{
    const auto* Design=Campaign.FindDesign(Candidate.DesignId,Candidate.DesignRevision);
    if(!Design)return 0;
    int64_t Offense=0;
    for(int32_t Id:Design->ModuleIds)
        if(const auto* Module=Campaign.GetModuleDefinition(Id))
            if(Module->Kind==EPaxCampaignModuleKind::Weapon && Module->Damage>0 && Module->CooldownTicks>0)
                Offense+=static_cast<int64_t>(Module->Damage)*std::clamp(Module->Salvos,1,16)*100/Module->CooldownTicks;
    if(Offense<=0)return 0;
    const int64_t Distance=IntegerSqrt(DistanceSq(Observer,Candidate));
    const int64_t MaxHealth=std::max<int64_t>(1,Candidate.MaxHull+Candidate.MaxShield);
    const int64_t Health=std::max<int64_t>(0,Candidate.Hull+Candidate.Shield);
    const int64_t Finish=1000+1000*(MaxHealth-Health)/MaxHealth;
    return Offense*Finish/(1000+Distance/25);
}
int32_t SensorRadius(const FPaxCampaign& Campaign,const FPaxCampaignShip& Observer,const FPaxCampaignShip* Target)
{
    if(Observer.Hull<=0||Observer.TransitTicks)return 0;
    if(Target&&(Target->Hull<=0||Target->SystemId!=Observer.SystemId))return 0;
    const auto& State=Campaign.GetState();
    auto Value=[&](int32_t Owner,const char* Key)
    {
        int32_t LocalPlanet=-1;
        for(const auto& P:State.Planets)if(P.OwnerEmpireId==Owner&&P.SystemId==Observer.SystemId&&!P.bDestroyed){LocalPlanet=P.Id;break;}
        return Campaign.GetEffectiveStat(Owner,Key,LocalPlanet);
    };
    const auto* Design=Campaign.FindDesign(Observer.DesignId,Observer.DesignRevision);
    int64_t Range=1500+Value(Observer.OwnerEmpireId,"sichtweite")*600+Value(Observer.OwnerEmpireId,"aufklaerung")*10+(Design?Installed(Campaign,*Design,"sichtweite")*300:0);
    if(Target)
    {
        Range=Range*std::max<int64_t>(10,100+Value(Target->OwnerEmpireId,"signatur"))/100;
        Range=Range*100/std::max<int64_t>(100,100+Value(Target->OwnerEmpireId,"tarnung"));
    }
    if(const auto* System=Find(State.Systems,Observer.SystemId))if(!Value(Observer.OwnerEmpireId,"nebelSicht"))Range=Range*(100-System->NebulaDensity)/100;
    return static_cast<int32_t>(std::clamp<int64_t>(Range,400,24000));
}
}
int32_t FPaxCampaign::GetShipSensorRange(int32_t ShipId,int32_t TargetShipId) const
{
    const auto* Observer=FindShip(ShipId);
    const auto* Target=TargetShipId?FindShip(TargetShipId):nullptr;
    if(!Observer||(TargetShipId&&!Target))return 0;
    return SensorRadius(*this,*Observer,Target);
}
bool FPaxCampaign::CanDetectGalaxyShip(int32_t EmpireId,const FPaxCampaignShip& Target) const
{
    if(!State.bActive||Target.Hull<=0)return false;
    if(State.Setup.GalaxyFogOfWarVersion!=1)return true;
    if(Target.OwnerEmpireId==EmpireId)return true;
    if(Target.TransitTicks>0)return false;
    if(State.Setup.DiscoveryVersion==1)
        for(const auto& Site:State.DiscoverySites)
            if(Site.ResolvedByEmpireId==EmpireId && Site.Choice==EPaxDiscoveryChoice::SensorData && Site.SystemId==Target.SystemId)return true;
    if(!IsSystemDiscovered(EmpireId,Target.SystemId))return false;
    const FPaxCampaignShip* StoredTarget=FindShip(Target.Id);
    const FPaxCampaignPoint TargetPosition=StoredTarget?GetShipLocalPosition(Target.Id):FPaxCampaignPoint{double(Target.LocalX),double(Target.LocalY)};
    for(const auto& Observer:State.Ships)
    {
        if(Observer.OwnerEmpireId!=EmpireId||Observer.Hull<=0||Observer.TransitTicks>0||Observer.SystemId!=Target.SystemId)continue;
        if(Observer.BattleId>0&&Observer.BattleId==Target.BattleId)return true;
        const int32_t Range=GetShipSensorRange(Observer.Id,StoredTarget?Target.Id:0);
        if(Range<=0)continue;
        const FPaxCampaignPoint ObserverPosition=GetShipLocalPosition(Observer.Id);
        const double X=ObserverPosition.X-TargetPosition.X,Y=ObserverPosition.Y-TargetPosition.Y;
        if(X*X+Y*Y<=double(Range)*Range)return true;
    }
    return false;
}

int32_t FPaxCampaign::CombatStatsPlanetId(int32_t EmpireId,int32_t SystemId) const
{
    for(const auto& Planet:State.Planets)
        if(Planet.OwnerEmpireId==EmpireId && Planet.SystemId==SystemId && !Planet.bDestroyed) return Planet.Id;
    return -1;
}

bool FPaxCampaign::CanDetectBattleShip(const FPaxCampaignShip& Observer, const FPaxCampaignShip& Target) const
{
    if (!Target.bCloaked) return true;
    const int32_t PlanetId = CombatStatsPlanetId(Observer.OwnerEmpireId, Observer.SystemId);
    if (GetEffectiveStat(Observer.OwnerEmpireId, "tarnungAufdecken", PlanetId)
        || GetEffectiveStat(Observer.OwnerEmpireId, "tarnungIgnorieren", PlanetId)) return true;
    const int64_t Range = SensorRadius(*this, Observer, &Target);
    return DistanceSq(Observer, Target) <= Range * Range;
}

int32_t FPaxCampaign::GetStandoffWeaponRange(const FPaxCampaignShip& Ship) const
{
    return GetBattleWeaponRange(Ship,true);
}

int32_t FPaxCampaign::GetBattleWeaponReach(const FPaxCampaignShip& Ship) const
{
    return GetBattleWeaponRange(Ship,false);
}

int32_t FPaxCampaign::GetBattleWeaponRange(const FPaxCampaignShip& Ship, bool bFiniteOnly) const
{
    const auto* Design=FindDesign(Ship.DesignId,Ship.DesignRevision);
    if(!Design)return 0;
    const int32_t LocalPlanet=CombatStatsPlanetId(Ship.OwnerEmpireId,Ship.SystemId);
    const bool AmmoAvailable=Ship.Ammo>0 || GetEffectiveStat(Ship.OwnerEmpireId,"munitionslos",LocalPlanet)
        || GetEffectiveStat(Ship.OwnerEmpireId,"munitionNachschub",LocalPlanet);
    const bool AutonomousDrones=GetEffectiveStat(Ship.OwnerEmpireId,"drohnenAutonom",LocalPlanet)>0;
    const bool SensorBoost=Installed(*this,*Design,"sichtweite")>0;
    constexpr int32_t ArenaDiagonal=33942; // Ceil of sqrt(24000^2 + 24000^2).
    int32_t Best=0;
    for(const int32_t Id:Design->ModuleIds)
    {
        const auto* Module=GetModuleDefinition(Id);
        if(!Module || Module->Kind!=EPaxCampaignModuleKind::Weapon || Module->Damage<=0 || Module->Family=="bombardement")continue;
        const auto Weapon=WeaponFamily(Module->Family);
        if(UsesAmmo(Weapon) && !AmmoAvailable)continue;
        const int32_t Range=EffectiveWeaponRange(*Module,Weapon,AutonomousDrones,SensorBoost);
        if(!bFiniteOnly || Range<ArenaDiagonal)Best=std::max(Best,Range);
    }
    return Best;
}

int32_t FPaxCampaign::GetEscortPointDefencePercent(const FPaxCampaignShip& Ship) const
{
    const auto* Design=FindDesign(Ship.DesignId,Ship.DesignRevision);
    return Design ? static_cast<int32_t>(std::clamp<int64_t>(Installed(*this,*Design,"punktverteidigung"),0,100)) : 0;
}

int32_t FPaxCampaign::GetEscortProtectionPercent(const FPaxCampaignShip& Escort,const FPaxCampaignShip& Target) const
{
    if(State.Setup.EscortVersion!=1 || Escort.EscortTargetShipId!=Target.Id || !IsLiveEscortPair(Escort,Target)
        || Escort.DisabledUntilTick>State.Tick || DistanceSq(Escort,Target)>int64_t{EscortCoverageDistance}*EscortCoverageDistance)
        return 0;
    const auto* Battle=FindBattle(Escort.BattleId);
    if(!Battle || !Battle->bActive || (Escort.Crew<=0
        && !GetEffectiveStat(Escort.OwnerEmpireId,"autonomeSchiffe",CombatStatsPlanetId(Escort.OwnerEmpireId,Battle->SystemId))))
        return 0;
    return std::min(25,GetEscortPointDefencePercent(Escort)/2);
}

void FPaxCampaign::AdvanceExpandedBattles()
{
    using namespace PaxResearchCombat;
    const bool UseGeneratedBalance=State.Setup.CombatBalanceVersion==1;
    const bool bTacticalFireControl=State.Setup.RangeTacticsVersion==1;
    const auto Budget=ResolveBattleRules(UseGeneratedBalance);
    constexpr uint64_t RoundTicks=8;
    int32_t CurrentSystem=0;
    auto Value=[&](int32_t Owner,const char* Key)
    {
        return GetEffectiveStat(Owner,Key,CombatStatsPlanetId(Owner,CurrentSystem));
    };
    auto CommandInRange=[&](const FPaxCampaignShip& Ship)
    {
        const int64_t Range=std::max<int64_t>(1,Value(Ship.OwnerEmpireId,"kommunikationsReichweite"))*3000;
        for(const auto& Friend:State.Ships)if(Friend.OwnerEmpireId==Ship.OwnerEmpireId&&Friend.Hull>0&&Friend.BattleId==Ship.BattleId&&!Friend.bRetreating&&DistanceSq(Ship,Friend)<=Range*Range)
        {
            const auto* D=FindDesign(Friend.DesignId,Friend.DesignRevision);const auto* H=D?GetHullDefinition(D->HullId):nullptr;
            if(H&&(H->Tier>=7||H->Role=="Flaggschiff"||H->Key=="sh_kommandoschiff"))
                for(int Id:D->ModuleIds)if(GetModuleDefinition(Id)->Kind==EPaxCampaignModuleKind::Command)return 10;
        }
        return 0;
    };
    auto Destroy=[&](FPaxCampaignShip& S,int32_t System)
    {
        RecordCombatDeparture(S,EPaxCampaignBattleEndReason::Destruction);
        S.Hull=0;S.BattleId=S.TargetShipId=0;S.bRetreating=false;S.RetreatTicks=0;S.DefensePlanetId=0;ClearNavigation(S);
        Emit(EPaxCampaignEventKind::ShipDestroyed,S.OwnerEmpireId,S.Id,System);
        const auto* D=FindDesign(S.DesignId,S.DesignRevision);const auto* H=D ? GetHullDefinition(D->HullId):nullptr;
        if(D && (D->HullId==5 || (H && (H->Role=="Flaggschiff" || H->Tier>=7 || H->Key=="sh_kommandoschiff"))))Emit(EPaxCampaignEventKind::FlagshipLost,S.OwnerEmpireId,S.Id,System);
    };
    for(auto& Battle:State.Battles)
    {
        if(!Battle.bActive)continue;
        CurrentSystem=Battle.SystemId;
        for(int32_t Id:Battle.ShipIds)
        {
            auto* S=Find(State.Ships,Id);if(!S || S->Hull<=0 || S->BattleId!=Battle.Id)continue;
            const auto* Design=FindDesign(S->DesignId,S->DesignRevision);if(!Design)continue;
            if(S->CooldownTicks>0)--S->CooldownTicks;
            if(S->ShieldOfflineUntilTick>State.Tick)S->Shield=0;
            if(S->LastCombatRound!=State.Tick/RoundTicks){S->LastCombatRound=State.Tick/RoundTicks;S->ShieldImmunityHitsUsed=0;}
            if(State.Tick%RoundTicks==0)
            {
                int64_t EnemyMorale=0;for(int OtherId:Battle.ShipIds)if(const auto* Other=FindShip(OtherId))if(Other->Hull>0&&Other->BattleId==Battle.Id&&IsHostile(S->OwnerEmpireId,Other->OwnerEmpireId))EnemyMorale=std::min(EnemyMorale,Value(Other->OwnerEmpireId,"feindMoral"));
                S->Morale=static_cast<int32_t>(std::clamp<int64_t>(S->Morale+EnemyMorale/5,0,100));
                if(S->DotDamage>0 && S->DotUntilTick>=State.Tick)
                {
                    const int32_t Dot=std::min(S->Hull,S->DotDamage);
                    RecordUnattributedCombatDamage(*S,Dot);RecordCombatDotDamage(*S,Dot);
                    S->Hull=std::max(0,S->Hull-S->DotDamage);
                }
                if(S->DotUntilTick<=State.Tick)S->DotDamage=0;
                if(S->Hull==0){Destroy(*S,Battle.SystemId);continue;}
                S->Hull=Regenerate(S->Hull,S->MaxHull,static_cast<int32_t>(Value(S->OwnerEmpireId,"huelleRegeneration")),Bounded(Value(S->OwnerEmpireId,"reparatur")));
                if(S->ShieldOfflineUntilTick<=State.Tick && S->MaxShield>0)
                {
                    const int32_t Regen=std::clamp<int32_t>((Budget.ShieldRegenerationPercent+static_cast<int32_t>(Value(S->OwnerEmpireId,"schildRegeneration"))+(S->Tactic==EPaxCampaignTactic::Shield ? ShieldShieldRegenBonusPercent:0))*static_cast<int32_t>(std::max<int64_t>(1,Value(S->OwnerEmpireId,"schildSchichten"))),0,100);
                    // Shield regeneration is allowed from zero; hull regeneration never resurrects.
                    S->Shield=std::min(S->MaxShield,S->Shield+std::max(1,Bounded(static_cast<int64_t>(S->MaxShield)*Regen/100)));
                }
            }
            if(S->DisabledUntilTick>State.Tick || (S->Crew<=0&&!Value(S->OwnerEmpireId,"autonomeSchiffe")))continue;
            if(S->bRetreating)
            {
                Move(*S,S->OwnerEmpireId==0 ? -12000:12000,S->BattleY,400);
                if(--S->RetreatTicks<=0)
                {
                    int32_t Destination=0;
                    for(int32_t Neighbor:GetNeighborSystemIds(Battle.SystemId))
                    {
                        bool Unsafe=false;for(const auto& Other:State.Ships)if(Other.Hull>0 && !Other.TransitTicks && Other.SystemId==Neighbor && IsHostile(S->OwnerEmpireId,Other.OwnerEmpireId))Unsafe=true;
                        if(!Unsafe){Destination=Neighbor;break;}
                    }
                    if(!Destination)
                    {
                        // A retreating ship must not hold an active battle open forever
                        // when every neighbouring system is contested. Escape through
                        // the first available lane; the transit itself ends its battle
                        // participation and can be intercepted in the destination.
                        const auto Neighbors=GetNeighborSystemIds(Battle.SystemId);
                        if(!Neighbors.empty())Destination=Neighbors.front();
                    }
                    if(!Destination)
                    {
                        // Truly isolated systems have no lane. Remove the ship from
                        // the battle rather than leaving an unresolvable active battle.
                        S->BattleId=S->TargetShipId=0;S->bRetreating=false;S->RetreatTicks=0;
                        S->DefensePlanetId=0;ClearNavigation(*S);continue;
                    }
                    RecordCombatDeparture(*S,EPaxCampaignBattleEndReason::Retreat);
                    S->BattleId=S->TargetShipId=0;S->bRetreating=false;S->RetreatTicks=0;S->DefensePlanetId=0;ClearNavigation(*S);
                    S->LocalX=S->BattleX;S->LocalY=S->BattleY;S->DestinationSystemId=Destination;S->TransitTicks=S->TransitTotalTicks=8;
                }
                continue;
            }
            const auto CanTrack=[&](const FPaxCampaignShip* Contact)
            {
                return Contact && Contact->Hull>0 && Contact->BattleId==Battle.Id
                    && IsHostile(S->OwnerEmpireId,Contact->OwnerEmpireId) && CanDetectBattleShip(*S,*Contact);
            };
            auto* Target=Find(State.Ships,S->TargetShipId);
            // An opportunity target during sensor loss does not replace the
            // player's explicit attack when that contact can be tracked again.
            auto* ExplicitTarget=State.Setup.FreeTravelVersion==1 && State.Setup.RangeTacticsVersion==1
                && S->OrderKind==EPaxCampaignOrderKind::Attack && S->AttackTargetShipId!=S->TargetShipId
                ? Find(State.Ships,S->AttackTargetShipId) : nullptr;
            if(CanTrack(ExplicitTarget))
            {
                Target=ExplicitTarget;
                S->TargetShipId=ExplicitTarget->Id;
            }
            else if(!CanTrack(Target))
            {
                Target=nullptr;int64_t BestScore=-1,BestDistance=std::numeric_limits<int64_t>::max();
                for(int32_t OtherId:Battle.ShipIds)
                {
                    auto* Other=Find(State.Ships,OtherId);
                    if(!CanTrack(Other))continue;
                    const int64_t Score=UseGeneratedBalance?ThreatScore(*this,*S,*Other):0;
                    const int64_t Distance=DistanceSq(*S,*Other);
                    if(Score>BestScore||(Score==BestScore&&Distance<BestDistance))
                    {Target=Other;BestScore=Score;BestDistance=Distance;}
                }
                S->TargetShipId=Target ? Target->Id:0;
            }
            // A tactical contact may be scanned while still cloaked. Closing the contact
            // supplies a deterministic way to reveal it instead of freezing both fleets.
            const bool KeepRange=State.Setup.RangeTacticsVersion==1 && S->Tactic==EPaxCampaignTactic::KeepRange;
            auto* MovementTarget=Target;
            // KeepRange aims to preserve a firing envelope, not to freeze in place
            // after the last tracked contact is lost. Without a track, every stance
            // closes on the nearest hostile until sensors can acquire it again.
            if(!MovementTarget){int64_t Best=std::numeric_limits<int64_t>::max();for(int OtherId:Battle.ShipIds)if(auto* Other=Find(State.Ships,OtherId))if(Other->Hull>0&&Other->BattleId==Battle.Id&&IsHostile(S->OwnerEmpireId,Other->OwnerEmpireId)&&DistanceSq(*S,*Other)<Best){Best=DistanceSq(*S,*Other);MovementTarget=Other;}}
            int32_t Speed=S->Tactic==EPaxCampaignTactic::Breakthrough ? 230:S->Tactic==EPaxCampaignTactic::Shield ? 180:S->Tactic==EPaxCampaignTactic::KeepRange ? 220:190;
            if(UseGeneratedBalance)
            {
                const auto* HullDef=GetHullDefinition(Design->HullId);
                Speed=HullDef&&HullDef->BattleSpeed>0?HullDef->BattleSpeed:190;
                // Doctrine is a firing/defence choice first; only a modest speed
                // trim keeps the formation readable without turning movement into a
                // hard counter that the statistical band cannot absorb.
                if(S->Tactic==EPaxCampaignTactic::Breakthrough)Speed=Speed*BreakthroughSpeedPercent/100;
                else if(S->Tactic==EPaxCampaignTactic::Shield)Speed=Speed*ShieldSpeedPercent/100;
            }
            const int64_t Mobility=Installed(*this,*Design,"geschwindigkeit")+Value(S->OwnerEmpireId,"bewegung")+Value(S->OwnerEmpireId,"wendigkeit");
            const int64_t Initiative=Value(S->OwnerEmpireId,"initiative")+(Value(S->OwnerEmpireId,"traegheitslos") ? 15:0);
            Speed=std::clamp<int32_t>(Bounded(static_cast<int64_t>(Speed)*(100+Modifier(FindEmpire(S->OwnerEmpireId)->Race,&FPaxCampaignTraitDefinition::SpeedPercent)+Mobility*5+Initiative/5)/100),30,1000);
            const auto* Protected=State.Setup.EscortVersion==1 && S->EscortTargetShipId ? FindShip(S->EscortTargetShipId):nullptr;
            if(S->bManualBattleMove)
            {
                // Hold keeps its ordered firing point while any tracked enemy is
                // in range. Once that point has been reached and all remaining
                // contacts are out of range, establish a new firing point. Without
                // this, two survivors can wait forever just beyond weapon range.
                // A manual destination is always reached before this adjustment.
                const int64_t ToOrderX=static_cast<int64_t>(S->BattleX)-S->MoveTargetX;
                const int64_t ToOrderY=static_cast<int64_t>(S->BattleY)-S->MoveTargetY;
                if(bTacticalFireControl && S->Tactic==EPaxCampaignTactic::Hold && Target
                    && ToOrderX*ToOrderX+ToOrderY*ToOrderY<=1)
                {
                    const int32_t Reach=GetBattleWeaponReach(*S);
                    bool InRange=false;
                    if(Reach>0)
                        for(const int32_t ContactId:Battle.ShipIds)
                            if(const auto* Contact=FindShip(ContactId))
                                if(CanTrack(Contact) && DistanceSq(*S,*Contact)<=static_cast<int64_t>(Reach)*Reach)
                                {InRange=true;break;}
                    if(Reach>0 && !InRange)
                    {
                        const double DX=static_cast<double>(Target->BattleX)-S->BattleX;
                        const double DY=static_cast<double>(Target->BattleY)-S->BattleY;
                        const double Distance=std::hypot(DX,DY);
                        if(Distance>Reach)
                        {
                            const double Advance=1.-Reach*(FPaxTacticBalance().HoldFiringPointPercent/100.0)/Distance;
                            S->MoveTargetX=S->BattleX+static_cast<int32_t>(std::llround(DX*Advance));
                            S->MoveTargetY=S->BattleY+static_cast<int32_t>(std::llround(DY*Advance));
                        }
                    }
                }
                const int32_t HoldRange=bTacticalFireControl?0:GetStandoffWeaponRange(*S);
                if(HoldRange>0 && Target && DistanceSq(*S,*Target)>static_cast<int64_t>(HoldRange)*HoldRange)
                    Move(*S,Target->BattleX,Target->BattleY,Speed);
                else Move(*S,S->MoveTargetX,S->MoveTargetY,Speed);
            }
            else if(Protected && IsLiveEscortPair(*S,*Protected))FollowEscortTarget(*S,*Protected,Speed);
            else if(KeepRange)
            {
                if(Target)MoveIntoStandoffBand(*S,*Target,GetStandoffWeaponRange(*S),Speed);
                else if(MovementTarget)Move(*S,MovementTarget->BattleX,MovementTarget->BattleY,Speed);
            }
            else if(MovementTarget)
            {
                int32_t Range=0;for(int32_t ModuleId:Design->ModuleIds)if(const auto* Module=GetModuleDefinition(ModuleId))if(Module->Family!="bombardement")Range=std::max(Range,Module->Range);
                const int32_t Desired=S->Tactic==EPaxCampaignTactic::Breakthrough ? Range*BreakthroughClosingRangePercent/100 : Range*8/10;
                if(MovementTarget!=Target || (Range>0 && DistanceSq(*S,*MovementTarget)>static_cast<int64_t>(Desired)*Desired))Move(*S,MovementTarget->BattleX,MovementTarget->BattleY,Speed);
            }
            S->bCloaked=Installed(*this,*Design,"tarnung")>0 && (Value(S->OwnerEmpireId,"angriffAusTarnung") || !S->CooldownTicks);
            if(S->bCloaked&&Installed(*this,*Design,"schildOffline"))S->Shield=0;
        }

        // Each attacker reads the same living participants. Target copies accumulate hits,
        // so salvo interception and depleted shields are explicit without first-shooter kills.
        std::map<int32_t,FPaxCampaignShip> Pending;
        for(int32_t Id:Battle.ShipIds)if(const auto* S=FindShip(Id))if(S->Hull>0 && S->BattleId==Battle.Id)Pending.emplace(Id,*S);
        std::map<int32_t,int32_t> EscortCoverage;
        if(State.Setup.EscortVersion==1)
            for(const auto& [Id,Escort]:Pending)
            {
                if(!Escort.EscortTargetShipId) continue;
                const auto Protected=Pending.find(Escort.EscortTargetShipId);
                if(Protected==Pending.end()) continue;
                const int32_t Bonus=GetEscortProtectionPercent(Escort,Protected->second);
                if(Bonus>0)
                {
                    auto& Coverage=EscortCoverage[Protected->first];
                    Coverage=std::max(Coverage,Bonus);
                }
            }
        for(int32_t Id:Battle.ShipIds)
        {
            auto* S=Find(State.Ships,Id);if(!S || S->Hull<=0 || S->BattleId!=Battle.Id || S->bRetreating || S->CooldownTicks || S->DisabledUntilTick>State.Tick || (S->Crew<=0&&!Value(S->OwnerEmpireId,"autonomeSchiffe")))continue;
            const auto* Preferred=FindShip(S->TargetShipId);
            const auto CanEngage=[&](const FPaxCampaignShip* Contact)
            {
                return Contact && Contact->Hull>0 && Contact->BattleId==Battle.Id
                    && IsHostile(S->OwnerEmpireId,Contact->OwnerEmpireId) && CanDetectBattleShip(*S,*Contact);
            };
            const bool bPreferredTracked=CanEngage(Preferred);
            if(!bPreferredTracked&&!bTacticalFireControl)continue;
            const auto* D=FindDesign(S->DesignId,S->DesignRevision);if(!D)continue;
            const auto* FiringHull=GetHullDefinition(D->HullId);
            const auto PreferredDistance=bPreferredTracked?DistanceSq(*S,*Preferred):std::numeric_limits<int64_t>::max();
            const FPaxCampaignShip* Opportunity=nullptr;
            int64_t OpportunityDistance=std::numeric_limits<int64_t>::max();
            bool bSearchedOpportunity=false;
            bool Fired=false;int32_t Cooldown=0;
            for(size_t Slot=0;Slot<D->ModuleIds.size();++Slot)
            {
                const auto* M=GetModuleDefinition(D->ModuleIds[Slot]);if(!M || M->Kind!=EPaxCampaignModuleKind::Weapon || M->Damage<=0 || M->Family=="bombardement")continue;
                const Family FamilyId=WeaponFamily(M->Family);
                const bool AutonomousDrones=(FamilyId==Family::Fighter || FamilyId==Family::Bomber) && Value(S->OwnerEmpireId,"drohnenAutonom");
                const int32_t Range=EffectiveWeaponRange(*M,FamilyId,AutonomousDrones,Installed(*this,*D,"sichtweite")>0);
                const bool ConsumesAmmo=UsesAmmo(FamilyId);
                if(ConsumesAmmo && S->Ammo<=0 && !Value(S->OwnerEmpireId,"munitionslos") && !Value(S->OwnerEmpireId,"munitionNachschub"))continue;
                const int64_t RangeSq=static_cast<int64_t>(Range)*Range;
                const auto* Target=PreferredDistance<=RangeSq?Preferred:nullptr;
                if(!Target&&bTacticalFireControl)
                {
                    // The nearest trackable alternative is the same for every mount.
                    // Search once, then let each weapon apply its own range.
                    if(!bSearchedOpportunity)
                    {
                        bSearchedOpportunity=true;
                        for(const int32_t ContactId:Battle.ShipIds)
                        {
                            const auto* Contact=FindShip(ContactId);
                            if(!Contact || Contact==Preferred)continue;
                            const auto Distance=DistanceSq(*S,*Contact);
                            if(Distance>OpportunityDistance
                                || (Distance==OpportunityDistance && Opportunity && ContactId>=Opportunity->Id)
                                || !CanEngage(Contact))continue;
                            OpportunityDistance=Distance;Opportunity=Contact;
                        }
                    }
                    if(OpportunityDistance<=RangeSq)Target=Opportunity;
                }
                if(!Target)continue;
                Attack A;A.WeaponFamily=FamilyId;A.Damage=M->Damage;
                A.DamageBonusPercent=static_cast<int32_t>(Value(S->OwnerEmpireId,"waffenSchaden"))+Modifier(FindEmpire(S->OwnerEmpireId)->Race,&FPaxCampaignTraitDefinition::AttackPercent)+CommandInRange(*S);
                                    A.DamageBonusPercent+=S->Tactic==EPaxCampaignTactic::Breakthrough ? BreakthroughDamageBonusPercent
                        :S->Tactic==EPaxCampaignTactic::Shield ? -ShieldDamagePenaltyPercent
                        :S->Tactic==EPaxCampaignTactic::KeepRange ? -KeepRangeDamagePenaltyPercent:0;
                if(!bTacticalFireControl)A.DamageBonusPercent+=TacticCounterDamagePercent(S->Tactic,Target->Tactic);
                if(S->Tactic==EPaxCampaignTactic::Shield && FiringHull && FiringHull->Key=="sh_org_kokon")
                    A.DamageBonusPercent+=OrganicCocoonShieldDamageBonusPercent;
                A.DamageBonusPercent+=static_cast<int32_t>(Value(S->OwnerEmpireId,"notenergie"))*(S->MaxHull-S->Hull)/std::max(1,S->MaxHull);
                if(S->bCloaked && Value(S->OwnerEmpireId,"angriffAusTarnung"))A.DamageBonusPercent+=20;
                A.HitBonusPercent=static_cast<int32_t>(Value(S->OwnerEmpireId,"trefferchance")+Value(S->OwnerEmpireId,"koordination")+(Value(S->OwnerEmpireId,"vorhersage")?10:0));
                if(UseGeneratedBalance && FamilyId==Family::Kinetic)A.HitBonusPercent+=KineticHitAdjustmentPercent;
                if(S->Tactic==EPaxCampaignTactic::Hold)A.HitBonusPercent+=HoldHitBonusPercent;
                if(FamilyId==Family::Fighter||FamilyId==Family::Bomber){
                    const int64_t Squadron=std::max<int64_t>(12,Stat(M->Stats,"jaegerStaffel"));A.Damage=Bounded(static_cast<int64_t>(A.Damage)*Squadron/12);
                    if(Value(S->OwnerEmpireId,"jaegerKoordination"))A.HitBonusPercent+=10;
                }
                A.IgnoreEvasionPercent=static_cast<int32_t>(Value(S->OwnerEmpireId,"ausweichenIgnorieren"));
                A.ShieldPenetrationPercent=static_cast<int32_t>(Value(S->OwnerEmpireId,"schildDurchdringung"));
                A.ArmourPenetrationPercent=static_cast<int32_t>(Value(S->OwnerEmpireId,"panzerDurchdringung"));
                if(const auto* Balance=UseGeneratedBalance?FPaxCombatBalance::Module(M->Key):nullptr)
                {
                    A.HitBonusPercent+=Balance->HitBonusPercent;
                    A.ShieldPenetrationPercent+=Balance->ShieldPenetrationPercent;
                    A.ArmourPenetrationPercent+=Balance->ArmourPenetrationPercent;
                }
                A.CriticalPercent=static_cast<int32_t>(Value(S->OwnerEmpireId,"kritChance"));A.InstantKillPercent=static_cast<int32_t>(Stat(M->Stats,"sofortToetung"));
                A.SystemFailurePercent=static_cast<int32_t>(Stat(M->Stats,"systemausfall"));A.ShieldOfflineRounds=static_cast<int32_t>(Stat(M->Stats,"schildAbschaltung"));A.PlasmaDot=static_cast<int32_t>(Stat(M->Stats,"plasmaNachschaden"));
                const int32_t Salvos=std::clamp(M->Salvos+static_cast<int32_t>(Value(S->OwnerEmpireId,"angriffsrunden")),1,16);
                auto FireAt=[&](const FPaxCampaignShip& Victim)
                {
                    if(!CanDetectBattleShip(*S,Victim)||DistanceSq(*S,Victim)>static_cast<int64_t>(Range)*Range)return false;
                    auto It=Pending.find(Victim.Id);const auto* VD=FindDesign(Victim.DesignId,Victim.DesignRevision);if(It==Pending.end()||!VD)return false;
                    auto& Result=It->second;Attack Shot=A;
                    const auto* VictimHull=GetHullDefinition(VD->HullId);
                    if(bTacticalFireControl)Shot.DamageBonusPercent+=TacticCounterDamagePercent(S->Tactic,Victim.Tactic);
                    Shot.HitBonusPercent += TacticCounterHitPercent(S->Tactic, Victim.Tactic);
                    Shot.HitBonusPercent+=static_cast<int32_t>(Value(Victim.OwnerEmpireId,"signatur"))/5;
                    if(Value(Victim.OwnerEmpireId,"positionsfaelschung")&&!Value(S->OwnerEmpireId,"vorhersage"))Shot.HitBonusPercent-=15;
                    Defence B;B.ArmourConstant=Budget.ArmourConstant;B.Armour=Bounded((Installed(*this,*VD,"panzerung")+(VictimHull?VictimHull->Armour:0))*(100+Value(Victim.OwnerEmpireId,"panzerungBonus"))/100);
                    B.EvasionPercent=(VictimHull?VictimHull->EvasionPercent:0)+static_cast<int32_t>(Value(Victim.OwnerEmpireId,"ausweichen"))+(Value(Victim.OwnerEmpireId,"phantomziele")?15:0)+(Value(Victim.OwnerEmpireId,"vorhersage")?10:0);
                    if(Victim.bCloaked)B.EvasionPercent+=static_cast<int32_t>(Value(Victim.OwnerEmpireId,"tarnung"))/2;
                    if(Victim.Tactic==EPaxCampaignTactic::Breakthrough)B.EvasionPercent-=BreakthroughEvasionPenaltyPercent;
                    if(Victim.Tactic==EPaxCampaignTactic::KeepRange)B.EvasionPercent+=KeepRangeEvasionBonusPercent;
                    B.PointDefencePercent=static_cast<int32_t>(Installed(*this,*VD,"punktverteidigung"));
                    if(Value(Victim.OwnerEmpireId,"autonomeVerteidigung")){B.PointDefencePercent+=10;B.EvasionPercent+=5;}
                    if(ConsumesAmmo)
                        if(const auto Escort=EscortCoverage.find(Victim.Id);Escort!=EscortCoverage.end()) B.PointDefencePercent+=Escort->second;
                    if(FamilyId==Family::Fighter||FamilyId==Family::Bomber)B.PointDefencePercent=Bounded(static_cast<int64_t>(B.PointDefencePercent)*(100-std::clamp<int64_t>(Stat(M->Stats,"jaegerAusweichen"),0,100))/100);
                    if(ConsumesAmmo)B.EvasionPercent+=static_cast<int32_t>(Value(Victim.OwnerEmpireId,"ecm"))/4;
                    B.LaserResistancePercent=static_cast<int32_t>(Value(Victim.OwnerEmpireId,"resistenzLaser"));B.AbsorptionPercent=static_cast<int32_t>(Value(Victim.OwnerEmpireId,"schildAbsorption"))+(Victim.Tactic==EPaxCampaignTactic::Shield?ShieldAbsorptionBonusPercent:0);
                    if(Result.Shield>0)B.AbsorptionPercent+=std::min(Result.ShieldAdaptationPercent,static_cast<int32_t>(Installed(*this,*VD,"schildAdaption")));
                    B.HullDefencePercent=(Victim.Tactic==EPaxCampaignTactic::Shield?ShieldHullDefencePercent:0)
                        +(Victim.Tactic==EPaxCampaignTactic::Hold?HoldHullDefencePercent:0);
                    B.Ablative=Installed(*this,*VD,"ablation")>0;
                    int32_t Hits=0;
                    for(int32_t Salvo=0;Salvo<Salvos;++Salvo)
                    {
                        B.Hull=Result.Hull;B.Shield=Result.ShieldOfflineUntilTick>State.Tick?0:Result.Shield;
                        B.ShieldImmune=B.Shield>0&&Result.ShieldImmunityHitsUsed<Value(Victim.OwnerEmpireId,"schildImmunitaet");
                        const auto Hit=ResolveHit(Shot,B,static_cast<int32_t>(Roll(static_cast<uint32_t>(State.Setup.Seed),State.Tick,Id,Victim.Id,static_cast<int32_t>(Slot),Salvo,1)),static_cast<int32_t>(Roll(static_cast<uint32_t>(State.Setup.Seed),State.Tick,Id,Victim.Id,static_cast<int32_t>(Slot),Salvo,2)),static_cast<int32_t>(Roll(static_cast<uint32_t>(State.Setup.Seed),State.Tick,Id,Victim.Id,static_cast<int32_t>(Slot),Salvo,3)),Budget.BaseHitPercent);
                        FPaxCampaignShotRecord Record;Record.BattleId=Battle.Id;Record.SourceShipId=S->Id;Record.SourceEmpireId=S->OwnerEmpireId;
                        Record.TargetShipId=Victim.Id;Record.TargetEmpireId=Victim.OwnerEmpireId;Record.WeaponModuleId=M->Id;
                        Record.SlotIndex=static_cast<int32_t>(Slot);Record.SalvoIndex=Salvo;Record.SourceX=S->BattleX;Record.SourceY=S->BattleY;Record.TargetX=Victim.BattleX;Record.TargetY=Victim.BattleY;
                        Record.bHit=Hit.Hit;Record.bIntercepted=Hit.Intercepted;Record.bCritical=Hit.Critical;Record.ShieldDamage=Hit.ShieldDamage;Record.HullDamage=Hit.HullDamage;
                        RecordCombatShot(Record);
                        if(Hit.Hit&&B.ShieldImmune)++Result.ShieldImmunityHitsUsed;
                        if(Hit.Hit&&B.Shield>0)Result.ShieldAdaptationPercent=std::min(static_cast<int32_t>(Installed(*this,*VD,"schildAdaption")),Result.ShieldAdaptationPercent+5);
                        const int32_t HullBefore=Result.Hull;
                        Result.Hull=std::max(0,Result.Hull-Hit.HullDamage);Result.Shield=std::max(0,Result.Shield-Hit.ShieldDamage);
                        if(HullBefore>0 && Result.Hull==0)RecordCombatKill(Battle.Id,S->Id,Victim.Id);
                        if(Hit.DotPerRound>0)
                        {
                            int32_t Dot=Hit.DotPerRound;
                            if(Victim.Tactic==EPaxCampaignTactic::Shield)
                                Dot=std::max(1,(Dot*(100-ShieldPlasmaDotResistancePercent)+(UseGeneratedBalance?50:0))/100);
                            Result.DotDamage=std::min(1000000,Result.DotDamage+Dot);
                            Result.DotUntilTick=std::max(Result.DotUntilTick,State.Tick+static_cast<uint64_t>(Budget.DotRounds)*RoundTicks);
                        }
                        if(Hit.DisableRounds)Result.DisabledUntilTick=std::max(Result.DisabledUntilTick,State.Tick+static_cast<uint64_t>(Hit.DisableRounds)*RoundTicks);
                        if(Hit.ShieldOfflineRounds)
                        {
                            const bool bWasOnline=Result.ShieldOfflineUntilTick<=State.Tick;
                            Result.ShieldOfflineUntilTick=std::max(Result.ShieldOfflineUntilTick,State.Tick+static_cast<uint64_t>(Hit.ShieldOfflineRounds)*RoundTicks);
                            Result.Shield=0;
                            if(bWasOnline&&Victim.MaxShield>0)RecordCombatShieldOffline(Battle.Id,Victim.Id);
                        }
                        if(Hit.Hit&&!B.ShieldImmune){++Hits;Result.Crew=std::max(0,Result.Crew-static_cast<int32_t>(Stat(M->Stats,"besatzungSchaden")));Result.Morale=std::clamp<int32_t>(Result.Morale-static_cast<int32_t>(Stat(M->Stats,"moralSchaden")),0,100);}
                    }
                    const int64_t Slow=Stat(M->Stats,"verlangsamung");if(Slow>0&&Hits)Result.DisabledUntilTick=std::max(Result.DisabledUntilTick,State.Tick+static_cast<uint64_t>(std::min<int64_t>(8,Slow)));
                    return true;
                };
                if(!FireAt(*Target))continue;
                if(ConsumesAmmo&&!Value(S->OwnerEmpireId,"munitionslos")&&!Value(S->OwnerEmpireId,"munitionNachschub"))S->Ammo=std::max(0,S->Ammo-1);
                int32_t Remaining=std::clamp<int32_t>(static_cast<int32_t>(Stat(M->Stats,"ziele"))-1,0,3);
                for(const auto& Other:Pending)if(Remaining>0&&Other.first!=Target->Id&&Other.second.Hull>0&&IsHostile(S->OwnerEmpireId,Other.second.OwnerEmpireId))if(const auto* Victim=FindShip(Other.first))if(FireAt(*Victim))--Remaining;
                Fired=true;Cooldown=std::max(Cooldown,M->CooldownTicks);
            }
            if(Fired){S->CooldownTicks=std::max(2,Cooldown-static_cast<int32_t>(Value(S->OwnerEmpireId,"initiative"))/25-(FiringHull?FiringHull->Initiative:0)/12-(Value(S->OwnerEmpireId,"vorausschuss") ? 1:0)-(Value(S->OwnerEmpireId,"echtzeit") ? 1:0));if(!Value(S->OwnerEmpireId,"angriffAusTarnung"))S->bCloaked=false;}
        }
        for(const auto& Pair:Pending)
        {
            auto* S=Find(State.Ships,Pair.first);if(!S || S->Hull<=0)continue;
            const auto& Next=Pair.second;S->Hull=Next.Hull;S->Shield=Next.Shield;S->Crew=Next.Crew;S->Morale=Next.Morale;
            S->DisabledUntilTick=Next.DisabledUntilTick;S->ShieldOfflineUntilTick=Next.ShieldOfflineUntilTick;S->DotDamage=Next.DotDamage;S->DotUntilTick=Next.DotUntilTick;S->ShieldImmunityHitsUsed=Next.ShieldImmunityHitsUsed;S->ShieldAdaptationPercent=Next.ShieldAdaptationPercent;
            if(S->Hull<=0)Destroy(*S,Battle.SystemId);
            else if(S->Morale<=10 && !Value(S->OwnerEmpireId,"autonomeSchiffe")){S->bRetreating=true;S->RetreatTicks=12;}
        }
        std::set<int32_t> Sides;
        for(int32_t Id:Battle.ShipIds)if(auto* S=Find(State.Ships,Id))if(S->Hull>0 && S->BattleId==Battle.Id
            && (S->bRetreating || S->Crew>0 || Value(S->OwnerEmpireId,"autonomeSchiffe")))
        {
            // A retreating ship remains part of the battle until its departure
            // completes. A hulk with no crew cannot keep a battle active; counting
            // only combat-capable ships prevents an unkillable disabled survivor
            // from turning the last two hulls into a permanent stalemate.
            Sides.insert(S->OwnerEmpireId);S->LocalX=S->BattleX;S->LocalY=S->BattleY;
        }
        bool HostilePair=false;for(int32_t A:Sides)for(int32_t B:Sides)if(IsHostile(A,B))HostilePair=true;
        if(Sides.size()<=1 || !HostilePair)
        {
            Battle.bActive=false;Battle.WinnerEmpireId=Sides.size()==1 ? *Sides.begin():-1;
            FinishCombatFeedback(Battle,!HostilePair&&Sides.size()>1?EPaxCampaignBattleEndReason::Diplomacy:EPaxCampaignBattleEndReason::Unrecorded);
            for(int32_t Id:Battle.ShipIds)if(auto* S=Find(State.Ships,Id))if(S->BattleId==Battle.Id){S->BattleId=S->TargetShipId=0;S->bManualBattleMove=false;S->bRetreating=false;S->RetreatTicks=0;}
            Emit(EPaxCampaignEventKind::BattleEnded,Battle.WinnerEmpireId,Battle.Id,Battle.SystemId);
        }
        if(Battle.bActive && State.Tick>=Battle.StartedTick
            && State.Tick-Battle.StartedTick>=MaxBattleDurationTicks)
        { EndBattleByTimeout(Battle); }
    }
    PruneEscortOrders();
}

FPaxCampaignCombatEstimate FPaxCampaign::EstimateDesignCombat(const FPaxCampaignDesign& Attacker,const FPaxCampaignDesign& Target) const
{
    FPaxCampaignCombatEstimate Result;
    const auto* AttackerHull=GetHullDefinition(Attacker.HullId);
    const auto* TargetHull=GetHullDefinition(Target.HullId);
    if(!AttackerHull||!TargetHull)return Result;
    const bool UseGeneratedBalance=State.Setup.CombatBalanceVersion==1;
    const auto Budget=ResolveBattleRules(UseGeneratedBalance);
    int64_t Nominal=0;int32_t FamilyHit=0;
    for(int32_t Id:Attacker.ModuleIds)if(const auto* M=GetModuleDefinition(Id))
        if(M->Kind==EPaxCampaignModuleKind::Weapon&&M->Damage>0&&M->Family!="bombardement")
        {
            Nominal+=static_cast<int64_t>(M->Damage)*std::clamp(M->Salvos,1,16);
            if(const auto* Balance=UseGeneratedBalance?FPaxCombatBalance::Module(M->Key):nullptr)FamilyHit+=Balance->HitBonusPercent;
            if(UseGeneratedBalance && M->Family=="kinetik")FamilyHit+=KineticHitAdjustmentPercent;
        }
    if(Nominal<=0)return Result;
    const int32_t AttackerHit=static_cast<int32_t>(GetEffectiveStat(Attacker.OwnerEmpireId,"trefferchance")+GetEffectiveStat(Attacker.OwnerEmpireId,"koordination")+(GetEffectiveStat(Attacker.OwnerEmpireId,"vorhersage")?10:0));
    const int32_t TargetEvasion=TargetHull->EvasionPercent+static_cast<int32_t>(GetEffectiveStat(Target.OwnerEmpireId,"ausweichen")+(GetEffectiveStat(Target.OwnerEmpireId,"phantomziele")?15:0));
    const int32_t Hit=std::clamp(Budget.BaseHitPercent+FamilyHit+AttackerHit-TargetEvasion,0,100);
    const int64_t Shield=GetDesignShield(Target);
    const int64_t Hull=GetDesignHull(Target);
    const int64_t Armour=std::max<int64_t>(0,Installed(*this,Target,"panzerung")+TargetHull->Armour);
    const int64_t Constant=std::max(1,Budget.ArmourConstant);
    const int64_t ShieldPerRound=Nominal*Hit/100;
    const int64_t HullPerRound=ShieldPerRound*Constant/std::max<int64_t>(1,Armour+Constant);
    Result.HitChancePercent=Hit;
    Result.TargetShield=static_cast<int32_t>(std::clamp<int64_t>(Shield,0,MaxStock));
    Result.TargetHull=static_cast<int32_t>(std::clamp<int64_t>(Hull,0,MaxStock));
    Result.ShieldDamagePerRound=static_cast<int32_t>(std::clamp<int64_t>(ShieldPerRound,0,MaxStock));
    Result.HullDamagePerRound=static_cast<int32_t>(std::clamp<int64_t>(HullPerRound,0,MaxStock));
    if(ShieldPerRound<=0||HullPerRound<=0)return Result;
    const int64_t ShieldRounds=(Shield+ShieldPerRound-1)/ShieldPerRound;
    const int64_t HullRounds=(Hull+HullPerRound-1)/HullPerRound;
    Result.RoundsToKill=static_cast<int32_t>(std::clamp<int64_t>(ShieldRounds+HullRounds,1,999));
    return Result;
}
