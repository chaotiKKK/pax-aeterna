#include "FPaxCampaignInternal.h"
#include <cstring>
#include <map>
#include <set>
#include <type_traits>
using namespace PaxCampaignInternal;

namespace
{
constexpr size_t MaxBytes=FPaxCampaign::MaxSerializedBytes;
template<class A> void Fields(A& Ar,FPaxCampaignStock& V) { Ar(V.Energy,V.Alloys,V.Influence,V.Research); }
template<class A> void Fields(A& Ar,FPaxCampaignRace& V) { Ar(V.PresetId,V.Name,V.TraitIds); }
template<class A> void Fields(A& Ar,FPaxCampaignSetup& V) { Ar(V.Seed,V.SystemCount,V.PlayerRace);if(Ar.Version>=3)Ar(V.bExpandedCatalog,V.VisualStyle);
    if(Ar.Version>=4)Ar(V.PhysicalWorldVersion,V.AstronomicalDaysPerSimSecondMillionths);if(Ar.Version>=5)Ar(V.CombatFeedbackVersion);
    if(Ar.Version>=6)Ar(V.ResearchPacingVersion);if(Ar.Version>=7)Ar(V.SalvageVersion);
    if(Ar.Version>=8)Ar(V.FleetRoutingVersion);if(Ar.Version>=9)Ar(V.FreeTravelVersion);
    if(Ar.Version>=10)Ar(V.RangeTacticsVersion);if(Ar.Version>=11)Ar(V.EscortVersion,V.AstronomicalEpochOffsetMillionths);
    if(Ar.Version>=12)Ar(V.CombatBalanceVersion);if(Ar.Version>=13)Ar(V.FrontierSectorVersion);if(Ar.Version>=14)Ar(V.FreePortVersion);
    if(Ar.Version>=15)Ar(V.GalaxyFogOfWarVersion); if(Ar.Version>=17)Ar(V.ResearchGoalVersion);
    if(Ar.Version>=19)Ar(V.CampaignGoal,V.AiDifficulty); if(Ar.Version>=21)Ar(V.DecisionEventsVersion); if(Ar.Version>=22)Ar(V.ColonyManagementVersion); if(Ar.Version>=23)Ar(V.DiscoveryVersion); if(Ar.Version>=24)Ar(V.StandingOrdersVersion); }
template<class A> void Fields(A& Ar,FPaxCampaignEmpire::FProject& V) { Ar(V.TechId,V.Work); }
template<class A> void Fields(A& Ar,FPaxCampaignEmpire& V) { Ar(V.Id,V.bAI,V.Race,V.Stock,V.CompletedTechIds,V.ResearchTechId,V.ResearchProgress);
    if(Ar.Version>=3)Ar(V.bResearchPaused,V.ResearchProjects,V.AbilityReadyTick,V.EnergyWork,V.AlloyWork,V.InfluenceWork,V.VisualStyle);
    if(Ar.Version>=6)Ar(V.OpeningMilestones); if(Ar.Version>=17)Ar(V.ResearchGoalTechId); if(Ar.Version>=18)Ar(V.ResearchGoalQueue); }
template<class A> void Fields(A& Ar,FPaxPhysicalStar& V) {Ar(V.MassSolarMillionths,V.RadiusSolarMillionths,V.LuminositySolarMillionths,V.TemperatureKelvin,V.HzInnerAuMillionths,V.HzOuterAuMillionths,V.NavigationUnitsPerAuMillionths);}
template<class A> void Fields(A& Ar,FPaxPhysicalOrbit& V) {Ar(V.SemiMajorAxisAuMillionths,V.PeriodMilliDays,V.EccentricityMillionths,V.MeanAnomalyMicroRadians,V.ArgumentPeriapsisMicroRadians,V.InclinationMilliDegrees,V.AscendingNodeMicroRadians);}
template<class A> void Fields(A& Ar,FPaxPhysicalPlanet& V) {Ar(V.RadiusKm,V.MassEarthMillionths,V.DefenseOrbitKm,V.SpinPeriodSeconds,V.BulkDensityKgPerCubicMeter,V.SpinPhaseMicroRadians,V.AxialTiltMilliDegrees,V.Orbit);}
template<class A> void Fields(A& Ar,FPaxCampaignSystem& V) { Ar(V.Id,V.Name,V.X,V.Y);if(Ar.Version>=3)Ar(V.NebulaDensity);if(Ar.Version>=4)Ar(V.Physical);if(Ar.Version>=15)Ar(V.DiscoveredEmpiresMask); }
template<class A> void Fields(A& Ar,FPaxCampaignBuilding& V) { Ar(V.TypeId,V.Level); }
template<class A> void Fields(A& Ar,FPaxCampaignPlanet& V) { Ar(V.Id,V.SystemId,V.OrbitIndex,V.TypeId,V.OwnerEmpireId,V.Population,V.Buildings);
    if(Ar.Version>=3)Ar(V.bDestroyed,V.Climate,V.Defense,V.Occupation,V.GrowthWork,V.FoodStore,V.WaterStore,V.Ecology,V.Unrest,V.AnalysisMask,V.OreReserve,V.MaxDefense);if(Ar.Version>=4)Ar(V.Physical);if(Ar.Version>=22)Ar(V.bAutoBuild);if(Ar.Version>=25)Ar(V.AutoBuildFocus); }
template<class A> void Fields(A& Ar,FPaxCampaignDesign& V) { Ar(V.Id,V.Revision,V.OwnerEmpireId,V.Name,V.HullId,V.CoreId,V.ModuleIds);if(Ar.Version>=3)Ar(V.bCaptured); }
template<class A> void Fields(A& Ar,FPaxCampaignJob& V) { Ar(V.Id,V.OwnerEmpireId,V.PlanetId,V.Kind,V.DefinitionId,V.DesignId,V.DesignRevision,V.ShipId,V.RemainingTicks,V.TotalTicks);if(Ar.Version>=3)Ar(V.ProgressRemainder);if(Ar.Version>=22)Ar(V.PaidCost); }
template<class A> void Fields(A& Ar,FPaxCampaignShip& V)
{ Ar(V.Id,V.OwnerEmpireId,V.SystemId,V.DesignId,V.DesignRevision,V.Hull,V.MaxHull,V.Shield,V.MaxShield,V.DestinationSystemId,V.TransitTicks,V.TransitTotalTicks,
    V.BattleId,V.TargetShipId,V.CooldownTicks,V.Tactic,V.bRetreating,V.bManualBattleMove,V.RetreatTicks,V.BattleX,V.BattleY,V.MoveTargetX,V.MoveTargetY);
    if(Ar.Version>=2) Ar(V.LocalX,V.LocalY,V.NavigationTargetX,V.NavigationTargetY,V.NavigationPlanetId,V.AttackTargetShipId,V.OrderKind,V.bNavigationArrived);
    if(Ar.Version>=3)Ar(V.DisabledUntilTick,V.ShieldOfflineUntilTick,V.DotUntilTick,V.LastCombatRound,V.DotDamage,V.ShieldImmunityHitsUsed,V.DefensePlanetId,V.FormationOffsetX,V.FormationOffsetY,V.Crew,V.Morale,V.Ammo,V.Fuel,V.MaxFuel,V.bCloaked,V.SupplyFuelWork,V.SupplyAmmoWork,V.ShieldAdaptationPercent);
    if(Ar.Version>=6)Ar(V.bSiegeOrder);
    if(Ar.Version>=9)Ar(V.PlanetFireReadyTick,V.PlanetLandingCompleteTick);
    if(Ar.Version>=11)Ar(V.EscortTargetShipId); if(Ar.Version>=24)Ar(V.bAutoExplore,V.AutoExploreTargetSystemId); }
template<class A> void Fields(A& Ar,FPaxCampaignBattle& V) { Ar(V.Id,V.SystemId,V.bActive,V.WinnerEmpireId,V.StartedTick,V.ShipIds); }
template<class A> void Fields(A& Ar,FPaxCampaignShotRecord& V) { Ar(V.Sequence,V.FireTick,V.BattleId,V.SourceShipId,V.SourceEmpireId,V.TargetShipId,V.TargetEmpireId,V.WeaponModuleId,V.SlotIndex,V.SalvoIndex,V.SourceX,V.SourceY,V.TargetX,V.TargetY,V.bHit,V.bIntercepted,V.bCritical,V.ShieldDamage,V.HullDamage); }
template<class A> void Fields(A& Ar,FPaxCampaignBattleParticipantReport& V) { Ar(V.ShipId,V.OwnerEmpireId,V.DesignId,V.DesignRevision,V.HullId,V.HullAtStart,V.ShieldAtStart,V.HullAtEnd,V.ShieldAtEnd,V.bDestroyed,V.bRetreated,V.bCaptured);
    if(Ar.Version>=12)Ar(V.Shots,V.Hits,V.Misses,V.Intercepted,V.CriticalHits,V.ShieldDamageDealt,V.HullDamageDealt,V.DamageTaken,V.Kills);
    if(Ar.Version>=FPaxCampaign::CombatTelemetryFormatVersion)Ar(V.MoraleAtStart,V.CrewAtStart,V.AmmoAtStart,V.ShieldAdaptationAtStart,
        V.MoraleAtEnd,V.CrewAtEnd,V.AmmoAtEnd,V.ShieldAdaptationAtEnd,V.ShieldOfflineEvents,V.DotDamageTaken); }
template<class A> void Fields(A& Ar,FPaxCampaignBattleSideReport& V) { Ar(V.EmpireId,V.JoinedShips,V.SurvivingShips,V.DestroyedShips,V.RetreatedShips,V.CapturedShips,V.Shots,V.Hits,V.Misses,V.Intercepted,V.CriticalHits,V.ShieldDamage,V.HullDamage,V.UnattributedDamageTaken); }
template<class A> void Fields(A& Ar,FPaxCampaignBattleReport& V) { Ar(V.BattleId,V.SystemId,V.WinnerEmpireId,V.StartedTick,V.EndedTick,V.EndReason,V.Participants,V.Sides,V.bParticipantsTruncated,V.bStatisticsTruncated); }
template<class A> void Fields(A& Ar,FPaxCampaignEvent& V) { Ar(V.Sequence,V.Tick,V.Kind,V.EmpireId,V.EntityId,V.SystemId);if(Ar.Version>=5)Ar(V.PlanetId,V.JobId); }
template<class A> void Fields(A& Ar,FPaxFleetRouteWaypoint& V) { Ar(V.SystemId); }
template<class A> void Fields(A& Ar,FPaxFleetRoute& V)
{ Ar(V.Waypoints,V.NextWaypointIndex,V.LastRallySystemId,V.bLegInProgress,V.StopReason); }
template<class A> void Fields(A& Ar,FPaxCampaignFleet& V)
{ Ar(V.Number,V.OwnerEmpireId,V.ShipIds,V.Tactic,V.DefensePlanetId); if(Ar.Version>=8)Ar(V.Route); }
template<class A> void Fields(A& Ar,FPaxCampaignRelation& V) { Ar(V.EmpireA,V.EmpireB,V.Level,V.PendingFromEmpireId,V.PendingLevel,V.OfferExpiresTick); if(Ar.Version>=20)Ar(V.Value,V.LastDelta,V.LastReason,V.LastChangeTick); }
template<class A> void Fields(A& Ar,FPaxCampaignSalvageSite& V) { Ar(V.SystemId,V.ClaimedByEmpireId,V.Choice,V.ClaimedTick,V.DiscoveredEmpiresMask); }
template<class A> void Fields(A& Ar,FPaxCampaignDiscoverySite& V) { Ar(V.SystemId,V.ResolvedByEmpireId,V.Choice,V.ResolvedTick,V.DiscoveredEmpiresMask); }
template<class A> void Fields(A& Ar,FPaxFrontierSector& V) { Ar(V.SystemId,V.ColonyPlanetId,V.HomeSystemId,V.State,V.Choice,V.OpenedTick,V.DeadlineTick,V.ResolvedTick,V.CivilianPopulation,V.ConvoyShipId,V.RaiderShipId,V.ResultStars,V.bSuccess); }
template<class A> void Fields(A& Ar,FPaxCampaignFreePort& V) { Ar(V.SystemId,V.PortPlanetId,V.HomeSystemId,V.State,V.ContactTick,V.OfferExpiresTick,V.ContractEndsTick,V.NextDeliveryTick,V.NextVolumeTick,V.NextRaidTick,V.RaidDeadlineTick,V.ContractLevel,V.TradeVolume,V.Reputation,V.EscortShipId,V.RaiderShipId,V.Deliveries,V.RaidsRepelled); }
template<class A> void Fields(A& Ar,FPaxCampaignDecisionEvent& V) { Ar(V.EventId,V.AppearedTick,V.ChosenOption,V.ChosenTick); }
template<class A> void Fields(A& Ar,FPaxCampaignState& V)
{ Ar(V.bActive,V.Setup,V.PlayerEmpireId,V.Tick,V.NextEventSequence,V.NextDesignId,V.NextJobId,V.NextShipId,V.NextBattleId,
    V.Systems,V.Empires,V.Planets,V.Designs,V.Jobs,V.Ships,V.Battles,V.Events);if(Ar.Version>=3)Ar(V.Fleets,V.Relations,V.CatalogHash);if(Ar.Version>=4)Ar(V.PhysicalWorldHash);
    if(Ar.Version>=5)Ar(V.NextCombatShotSequence,V.CombatShotWriteIndex,V.CombatShotJournal,V.BattleReports,V.ActiveBattleReports);
    if(Ar.Version>=7)Ar(V.SalvageSites);if(Ar.Version>=23)Ar(V.DiscoverySites);if(Ar.Version>=13)Ar(V.FrontierSectors);if(Ar.Version>=14)Ar(V.FreePorts);
    if(Ar.Version>=19)Ar(V.GoalWarningLevel); if(Ar.Version>=21)Ar(V.DecisionEvents,V.NextDecisionEventTick); }
template<class T> constexpr uint32_t MaxEntries()
{
    if constexpr(std::is_same_v<T,FPaxCampaignSystem>) return 32;
    else if constexpr(std::is_same_v<T,FPaxCampaignEmpire>) return 2;
    else if constexpr(std::is_same_v<T,FPaxCampaignPlanet>) return 256;
    else if constexpr(std::is_same_v<T,FPaxCampaignDesign>) return 1024;
    else if constexpr(std::is_same_v<T,FPaxCampaignJob> || std::is_same_v<T,FPaxCampaignBattle>) return 512;
    else if constexpr(std::is_same_v<T,FPaxCampaignEvent>) return 256;
    else if constexpr(std::is_same_v<T,FPaxCampaignBuilding>) return 1024;
    else if constexpr(std::is_same_v<T,FPaxCampaignEmpire::FProject>) return 1024;
    else if constexpr(std::is_same_v<T,FPaxCampaignFleet>) return 18;
    else if constexpr(std::is_same_v<T,FPaxFleetRouteWaypoint>) return FPaxCampaign::MaxFleetRouteWaypoints;
    else if constexpr(std::is_same_v<T,FPaxCampaignRelation>) return 1;
    else if constexpr(std::is_same_v<T,FPaxCampaignShotRecord>) return FPaxCampaign::MaxCombatShotRecords;
    else if constexpr(std::is_same_v<T,FPaxCampaignBattleReport>) return 512;
    else if constexpr(std::is_same_v<T,FPaxCampaignBattleParticipantReport>) return FPaxCampaign::MaxBattleReportParticipants;
    else if constexpr(std::is_same_v<T,FPaxCampaignBattleSideReport>) return 2;
    else if constexpr(std::is_same_v<T,FPaxCampaignSalvageSite>) return FPaxCampaign::MaxSalvageSites;
    else if constexpr(std::is_same_v<T,FPaxCampaignDiscoverySite>) return FPaxCampaign::MaxDiscoverySites;
    else if constexpr(std::is_same_v<T,FPaxFrontierSector>) return FPaxCampaign::MaxFrontierSectors;
    else if constexpr(std::is_same_v<T,FPaxCampaignFreePort>) return FPaxCampaign::MaxFreePorts;
    else if constexpr(std::is_same_v<T,FPaxCampaignDecisionEvent>) return FPaxCampaign::MaxDecisionEvents;
    else return 4096;
}
struct Writer
{
    std::vector<uint8_t> Bytes;
    int32_t Version=FPaxCampaign::FormatVersion;
    template<class... T> void operator()(T&... Values) { (Process(Values),...); }
    template<class T> void Process(T& V)
    {
        if constexpr(std::is_same_v<T,bool>) Bytes.push_back(V?1:0);
        else if constexpr(std::is_enum_v<T>) { auto Number=static_cast<int32_t>(V); Process(Number); }
        else if constexpr(std::is_integral_v<T>)
        { using U=std::make_unsigned_t<T>; U Number=static_cast<U>(V); for(size_t I=0;I<sizeof(T);++I) Bytes.push_back(static_cast<uint8_t>(Number>>(I*8))); }
        else if constexpr(std::is_same_v<T,float>) { uint32_t Bits; std::memcpy(&Bits,&V,4); Process(Bits); }
        else Fields(*this,V);
    }
    void Process(std::string& V) { uint32_t Size=static_cast<uint32_t>(V.size()); Process(Size); Bytes.insert(Bytes.end(),V.begin(),V.end()); }
    template<class T> void Process(std::vector<T>& V) { uint32_t Size=static_cast<uint32_t>(V.size()); Process(Size); for(auto& Element:V) Process(Element); }
};
struct Reader
{
    const std::vector<uint8_t>& Bytes; size_t Position=0,End=0; bool Good=true;
    int32_t Version=FPaxCampaign::FormatVersion;
    template<class... T> void operator()(T&... Values) { (Process(Values),...); }
    template<class T> void Process(T& V)
    {
        if(!Good) return;
        if constexpr(std::is_same_v<T,bool>)
        { if(Position>=End || Bytes[Position]>1) {Good=false;return;} V=Bytes[Position++]!=0; }
        else if constexpr(std::is_enum_v<T>) { int32_t Number=0; Process(Number); V=static_cast<T>(Number); }
        else if constexpr(std::is_integral_v<T>)
        {
            if(End-Position<sizeof(T)) {Good=false;return;}
            using U=std::make_unsigned_t<T>; U Number=0;
            for(size_t I=0;I<sizeof(T);++I) Number|=static_cast<U>(Bytes[Position++])<<(I*8);
            V=static_cast<T>(Number);
        }
        else if constexpr(std::is_same_v<T,float>) { uint32_t Bits=0; Process(Bits); std::memcpy(&V,&Bits,4); }
        else Fields(*this,V);
    }
    void Process(std::string& V)
    {
        uint32_t Size=0; Process(Size);
        if(!Good || Size>64 || Size>End-Position) {Good=false;return;}
        V.assign(reinterpret_cast<const char*>(Bytes.data()+Position),Size); Position+=Size;
    }
    template<class T> void Process(std::vector<T>& V)
    {
        uint32_t Size=0; Process(Size);
        if(!Good || Size>MaxEntries<T>() || Size>End-Position) {Good=false;return;}
        V.resize(Size); for(auto& Element:V) { Process(Element); if(!Good) break; }
    }
};
uint64_t Hash(const uint8_t* Data,size_t Size)
{ uint64_t Value=14695981039346656037ull; for(size_t I=0;I<Size;++I) {Value^=Data[I];Value*=1099511628211ull;} return Value; }
bool Text(const std::string& V)
{ return !V.empty() && V.size()<=64 && V.find_first_not_of(" \t\r\n")!=std::string::npos && std::none_of(V.begin(),V.end(),[](unsigned char C){return C<32 || C==127;}); }
bool StockValid(const FPaxCampaignStock& S)
{ return S.Energy>=0 && S.Energy<=MaxStock && S.Alloys>=0 && S.Alloys<=MaxStock && S.Influence>=0 && S.Influence<=MaxStock && S.Research>=0 && S.Research<=MaxStock; }
template<class T> bool UniqueIds(const std::vector<T>& Values,int32_t Next)
{ std::set<int32_t> Seen; for(const auto& V:Values) if(V.Id<=0 || V.Id>=Next || !Seen.insert(V.Id).second) return false; return Next>0 && Next<=1000000000; }
FPaxCampaignResult Corrupt(const char* Detail) {return Fail(EPaxCampaignError::CorruptData,Detail);}
}

std::vector<uint8_t> FPaxCampaign::Serialize() const
{
    if(State.Setup.PhysicalWorldVersion!=0&&State.Setup.PhysicalWorldVersion!=1)return {};
    if(State.Setup.CombatFeedbackVersion<0||State.Setup.CombatFeedbackVersion>1)return {};
    if(State.Setup.ResearchPacingVersion<0||State.Setup.ResearchPacingVersion>1)return {};
    if(State.Setup.SalvageVersion<0||State.Setup.SalvageVersion>1)return {};
    if(State.Setup.FleetRoutingVersion<0||State.Setup.FleetRoutingVersion>1||
        (State.Setup.FleetRoutingVersion==1&&State.Setup.SalvageVersion!=1))return {};
    if(State.Setup.FreeTravelVersion<0||State.Setup.FreeTravelVersion>1||
        (State.Setup.FreeTravelVersion==1&&(!State.bActive||State.Setup.FleetRoutingVersion!=0)))return {};
    if (State.Setup.RangeTacticsVersion < 0 || State.Setup.RangeTacticsVersion > 1 ||
        (State.Setup.RangeTacticsVersion == 1 && (!State.bActive || State.Setup.FreeTravelVersion != 1 || !State.Setup.bExpandedCatalog))) return {};
    if(State.Setup.EscortVersion<0 || State.Setup.EscortVersion>1 || (State.Setup.EscortVersion==1 && State.Setup.RangeTacticsVersion!=1))return {};
    if(State.Setup.CombatBalanceVersion<0 || State.Setup.CombatBalanceVersion>1
        || (State.Setup.CombatBalanceVersion==1 && State.Setup.EscortVersion!=1))return {};
    if(State.Setup.AstronomicalEpochOffsetMillionths!=0 && State.Setup.EscortVersion!=1)return {};
    if(State.Setup.FrontierSectorVersion<0 || State.Setup.FrontierSectorVersion>1
        || (State.Setup.FrontierSectorVersion==1 && (!State.bActive || !State.Setup.bExpandedCatalog)))return {};
    if(State.Setup.FreePortVersion<0 || State.Setup.FreePortVersion>1
        || (State.Setup.FreePortVersion==1 && (!State.bActive || !State.Setup.bExpandedCatalog)))return {};
    if(State.Setup.DecisionEventsVersion<0 || State.Setup.DecisionEventsVersion>1
        || (State.Setup.DecisionEventsVersion==1 && (!State.bActive || !State.Setup.bExpandedCatalog)))return {}; if(State.Setup.ColonyManagementVersion<0 || State.Setup.ColonyManagementVersion>1 || (State.Setup.ColonyManagementVersion==1 && (!State.bActive || !State.Setup.bExpandedCatalog)))return {};
    if(State.Setup.DiscoveryVersion<0 || State.Setup.DiscoveryVersion>1
        || (State.Setup.DiscoveryVersion==1 && (!State.bActive || !State.Setup.bExpandedCatalog)))return {};
    if(State.Setup.StandingOrdersVersion<0 || State.Setup.StandingOrdersVersion>1
        || (State.Setup.StandingOrdersVersion==1 && (!State.bActive || !State.Setup.bExpandedCatalog)))return {};
    if(State.Setup.GalaxyFogOfWarVersion<0 || State.Setup.GalaxyFogOfWarVersion>1)return {};
    if(State.Setup.ResearchGoalVersion<0 || State.Setup.ResearchGoalVersion>2
        || (State.Setup.ResearchGoalVersion>=1 && (!State.bActive || !State.Setup.bExpandedCatalog)))return {};
    if(State.Setup.CampaignGoal<0 || State.Setup.CampaignGoal>3 || State.Setup.AiDifficulty<0 || State.Setup.AiDifficulty>2
        || ((State.Setup.CampaignGoal!=0 || State.Setup.AiDifficulty!=1) && (!State.bActive || !State.Setup.bExpandedCatalog)))return {};
    if(State.GoalWarningLevel<0 || State.GoalWarningLevel>2
        || (State.GoalWarningLevel>0 && (!State.bActive || State.Setup.CampaignGoal==0)))return {};
    const bool bCampaignRules=State.Setup.CampaignGoal!=0 || State.Setup.AiDifficulty!=1 || State.GoalWarningLevel!=0;
    bool bDiplomacy=false;
    for(const auto& R:State.Relations) if(R.Value!=DiplomacyStartValue||R.LastDelta!=0||R.LastReason!=EPaxCampaignDiplomacyReason::None||R.LastChangeTick!=0)bDiplomacy=true;
    bool bAutoBuildFocus=false;
    for(const auto& P:State.Planets) if(P.AutoBuildFocus!=0) bAutoBuildFocus=true;
    const int32_t Version=bAutoBuildFocus?AutoBuildFocusFormatVersion:State.Setup.StandingOrdersVersion==1?StandingOrdersFormatVersion:State.Setup.DiscoveryVersion==1?DiscoveryFormatVersion:State.Setup.ColonyManagementVersion==1?ColonyManagementFormatVersion:State.Setup.DecisionEventsVersion==1?DecisionEventsFormatVersion:
        bDiplomacy?DiplomacyFormatVersion:bCampaignRules?CampaignGoalFormatVersion:State.Setup.ResearchGoalVersion==2?ResearchQueueFormatVersion:State.Setup.ResearchGoalVersion==1?ResearchGoalFormatVersion:
        State.Setup.GalaxyFogOfWarVersion==1||State.Setup.CombatFeedbackVersion==1?CombatTelemetryFormatVersion:
        State.Setup.FreePortVersion==1?FreePortFormatVersion:State.Setup.FrontierSectorVersion==1?FrontierSectorFormatVersion:State.Setup.CombatBalanceVersion==1?CombatBalanceFormatVersion:State.Setup.EscortVersion==1?EscortFormatVersion:State.Setup.RangeTacticsVersion==1?RangeTacticsFormatVersion:
        State.Setup.FreeTravelVersion==1?FreeTravelFormatVersion:
        State.Setup.FleetRoutingVersion==1?FleetRoutingFormatVersion:
        State.Setup.SalvageVersion==1?SalvageFormatVersion:
        State.Setup.ResearchPacingVersion==1?ResearchPacingFormatVersion:State.Setup.PhysicalWorldVersion==1?PhysicalFormatVersion:FormatVersion;
    auto Copy=State; Writer Payload;Payload.Version=Version;Payload(Copy);
    if(Payload.Bytes.size()>MaxBytes-28) return {};
    Writer Out; const char Magic[8]={'P','A','X','C','A','M','0','1'};
    Out.Bytes.insert(Out.Bytes.end(),Magic,Magic+8);
    int32_t StoredVersion=Version,Rules=State.SimulationRulesVersion; uint32_t Size=static_cast<uint32_t>(Payload.Bytes.size());
    Out(StoredVersion,Rules,Size); Out.Bytes.insert(Out.Bytes.end(),Payload.Bytes.begin(),Payload.Bytes.end());
    uint64_t Checksum=Hash(Out.Bytes.data(),Out.Bytes.size()); Out(Checksum); return Out.Bytes;
}
FPaxCampaignResult FPaxCampaign::Deserialize(const std::vector<uint8_t>& Bytes,FPaxCampaign& Out)
{
    if(Bytes.size()<28 || Bytes.size()>MaxBytes || std::memcmp(Bytes.data(),"PAXCAM01",8)!=0) return Corrupt("Ungueltiger oder zu grosser Kampagnenspielstand.");
    Reader Header{Bytes,8,Bytes.size(),true}; int32_t Version=0,Rules=0; uint32_t Size=0; Header(Version,Rules,Size);
    if(!(((Version==1||Version==2||Version==FormatVersion)&&Rules==RulesVersion)
        ||(Version==PhysicalFormatVersion&&Rules==PhysicalRulesVersion)
        ||(Version==CombatFeedbackFormatVersion&&(Rules==RulesVersion||Rules==PhysicalRulesVersion))
        ||((Version==ResearchPacingFormatVersion||Version==SalvageFormatVersion||Version==FleetRoutingFormatVersion)
            &&Rules==PhysicalRulesVersion)
        ||((Version==FreeTravelFormatVersion||Version==RangeTacticsFormatVersion||Version==EscortFormatVersion)&&(Rules==RulesVersion||Rules==PhysicalRulesVersion))
        ||(Version==CombatBalanceFormatVersion&&(Rules==RulesVersion||Rules==PhysicalRulesVersion))
        ||(Version==FrontierSectorFormatVersion&&(Rules==RulesVersion||Rules==PhysicalRulesVersion))
        ||(Version==FreePortFormatVersion&&(Rules==RulesVersion||Rules==PhysicalRulesVersion))
        ||((Version==IntelligenceFormatVersion||Version==CombatTelemetryFormatVersion||Version==ResearchGoalFormatVersion||Version==ResearchQueueFormatVersion)
            &&(Rules==RulesVersion||Rules==PhysicalRulesVersion))
        ||(Version==CampaignGoalFormatVersion&&(Rules==RulesVersion||Rules==PhysicalRulesVersion))
        ||(Version==DiplomacyFormatVersion&&(Rules==RulesVersion||Rules==PhysicalRulesVersion))
        ||(Version==DecisionEventsFormatVersion&&(Rules==RulesVersion||Rules==PhysicalRulesVersion))
        ||(Version==ColonyManagementFormatVersion&&(Rules==RulesVersion||Rules==PhysicalRulesVersion))
        ||(Version==DiscoveryFormatVersion&&(Rules==RulesVersion||Rules==PhysicalRulesVersion))
        ||(Version==StandingOrdersFormatVersion&&(Rules==RulesVersion||Rules==PhysicalRulesVersion))
        ||(Version==AutoBuildFocusFormatVersion&&(Rules==RulesVersion||Rules==PhysicalRulesVersion))))
        return Fail(EPaxCampaignError::UnsupportedVersion,"Unbekannte Spielstand- oder Regelversion.");
    if(!Header.Good || Size!=Bytes.size()-28) return Corrupt("Spielstandlaenge ist ungueltig.");
    Reader Tail{Bytes,20+Size,Bytes.size(),true}; uint64_t Expected=0; Tail(Expected);
    if(!Tail.Good || Expected!=Hash(Bytes.data(),20+Size)) return Corrupt("Die Spielstand-Pruefsumme stimmt nicht.");
    FPaxCampaign Candidate; Reader Payload{Bytes,20,20+Size,true,Version}; Payload(Candidate.State);
    if(!Payload.Good || Payload.Position!=Payload.End) return Corrupt("Beschaedigte oder uebergrosse Kampagnendaten.");
    Candidate.State.SimulationRulesVersion=Rules;
    if(Version<IntelligenceFormatVersion)
    {
        // Older saves intentionally keep their original all-known map semantics.
        Candidate.State.Setup.GalaxyFogOfWarVersion=0;
        for(auto& System:Candidate.State.Systems)System.DiscoveredEmpiresMask=0;
    }
    if(Version==IntelligenceFormatVersion&&Candidate.State.Setup.GalaxyFogOfWarVersion!=1)return Corrupt("Format15 benoetigt Fog of War 1.");
    if(Version==ResearchGoalFormatVersion&&Candidate.State.Setup.ResearchGoalVersion!=1)return Corrupt("Format17 benoetigt das Forschungszielprofil.");
    if(Version==ResearchQueueFormatVersion&&Candidate.State.Setup.ResearchGoalVersion!=2)return Corrupt("Format18 benoetigt das Forschungsziel-Warteschlangenprofil.");
    if(Version==DecisionEventsFormatVersion&&Candidate.State.Setup.DecisionEventsVersion!=1)return Corrupt("Format21 benoetigt das Entscheidungsereignis-Profil."); if(Version==ColonyManagementFormatVersion&&Candidate.State.Setup.ColonyManagementVersion!=1)return Corrupt("Format22 benoetigt das Kolonieverwaltungsprofil."); if(Version==DiscoveryFormatVersion&&Candidate.State.Setup.DiscoveryVersion!=1)return Corrupt("Format23 benoetigt das Entdeckungsprofil."); if(Version==StandingOrdersFormatVersion&&Candidate.State.Setup.StandingOrdersVersion!=1)return Corrupt("Format24 benoetigt das Profil fuer stehende Befehle."); if(Version==AutoBuildFocusFormatVersion){bool bFocus=false;for(const auto& Planet:Candidate.State.Planets)if(Planet.AutoBuildFocus!=0)bFocus=true;if(!bFocus)return Corrupt("Format25 benoetigt einen Autobau-Schwerpunkt.");} if(Version<ColonyManagementFormatVersion)Candidate.State.Setup.ColonyManagementVersion=0; if(Version<DiscoveryFormatVersion)Candidate.State.Setup.DiscoveryVersion=0; if(Version<StandingOrdersFormatVersion){Candidate.State.Setup.StandingOrdersVersion=0;for(auto& Ship:Candidate.State.Ships){Ship.bAutoExplore=false;Ship.AutoExploreTargetSystemId=0;}} if(Version<AutoBuildFocusFormatVersion)for(auto& Planet:Candidate.State.Planets)Planet.AutoBuildFocus=0;
    if(Version<DecisionEventsFormatVersion)Candidate.State.Setup.DecisionEventsVersion=0;
    if(Version<ResearchQueueFormatVersion)
        for(auto& Empire:Candidate.State.Empires)
            if(Empire.ResearchGoalQueue.empty() && Empire.ResearchGoalTechId)Empire.ResearchGoalQueue.push_back(Empire.ResearchGoalTechId);
    if(Version<IntelligenceFormatVersion)
    {
        if(Version==PhysicalFormatVersion&&Candidate.State.Setup.PhysicalWorldVersion!=1)return Corrupt("Format4 benoetigt PhysicalWorld1.");
        if(Version==CombatFeedbackFormatVersion&&Candidate.State.Setup.CombatFeedbackVersion!=1)return Corrupt("Format5 benoetigt Gefechtsrueckmeldung1.");
        if(Version>=ResearchPacingFormatVersion&&Version<=FleetRoutingFormatVersion&&Candidate.State.Setup.ResearchPacingVersion!=1)return Corrupt("Format6-8 benoetigt das neue Forschungstempo.");
        if(Version>=SalvageFormatVersion&&Version<=FleetRoutingFormatVersion&&Candidate.State.Setup.SalvageVersion!=1)return Corrupt("Format7-8 benoetigt das Bergungsprofil.");
        if(Version==FleetRoutingFormatVersion&&Candidate.State.Setup.FleetRoutingVersion!=1)return Corrupt("Format8 benoetigt das Flottenroutenprofil.");
        if(Version>=FreeTravelFormatVersion&&Candidate.State.Setup.FreeTravelVersion!=1)return Corrupt("Format9+ benoetigt das Profil fuer direkte Reisen.");
        if(Version>=RangeTacticsFormatVersion&&Candidate.State.Setup.RangeTacticsVersion!=1)return Corrupt("Format10+ benoetigt das Profil fuer Gefechtsdistanzen.");
        if(Version>=EscortFormatVersion&&Candidate.State.Setup.EscortVersion!=1)return Corrupt("Format11+ benoetigt das Geleitschutzprofil.");
        if(Version>=CombatBalanceFormatVersion&&Candidate.State.Setup.CombatBalanceVersion!=1 && Version<FrontierSectorFormatVersion)return Corrupt("Format12 benoetigt die neue Kampfbalance.");
        if(Version>=FrontierSectorFormatVersion&&Version<FreePortFormatVersion&&Candidate.State.Setup.FrontierSectorVersion!=1)return Corrupt("Format13 benoetigt das Grenzsektorprofil.");
        if(Version>=FreePortFormatVersion&&Candidate.State.Setup.FreePortVersion!=1)return Corrupt("Format14 benoetigt das Freihafenprofil.");
    }
    if(Version==1) for(auto& Ship:Candidate.State.Ships)
    {
        InitializeLocalPosition(Ship);
        if(Ship.BattleId) {Ship.LocalX=Ship.BattleX;Ship.LocalY=Ship.BattleY;}
    }
    auto Valid=Candidate.ValidateState(); if(!Valid) return Valid;
    Out=std::move(Candidate); return {};
}
uint64_t FPaxCampaign::StateHash() const
{ const auto Bytes=Serialize(); return Hash(Bytes.data(),Bytes.size()); }
FPaxCampaignResult FPaxCampaign::ValidateState() const
{
    if(State.Setup.GalaxyFogOfWarVersion<0||State.Setup.GalaxyFogOfWarVersion>1)return Corrupt("Ungueltiges Aufklaerungsprofil.");
    if(State.Setup.ResearchGoalVersion<0||State.Setup.ResearchGoalVersion>2
        ||(State.Setup.ResearchGoalVersion>=1&&(!State.bActive||!State.Setup.bExpandedCatalog)))return Corrupt("Ungueltiges Forschungszielprofil.");
    if(State.Setup.CampaignGoal<0||State.Setup.CampaignGoal>3||State.Setup.AiDifficulty<0||State.Setup.AiDifficulty>2
        ||((State.Setup.CampaignGoal!=0||State.Setup.AiDifficulty!=1)&&(!State.bActive||!State.Setup.bExpandedCatalog)))
        return Corrupt("Ungueltiges Partieziel- oder Schwierigkeitsprofil.");
    if(State.GoalWarningLevel<0||State.GoalWarningLevel>2
        ||(State.GoalWarningLevel>0&&(!State.bActive||State.Setup.CampaignGoal==0)))
        return Corrupt("Ungueltige Partieziel-Warnstufe.");
    if(State.Setup.EscortVersion<0 || State.Setup.EscortVersion>1 || (State.Setup.EscortVersion==1 && State.Setup.RangeTacticsVersion!=1))return Corrupt("Ungueltiges Geleitschutzprofil.");
    if(State.Setup.CombatBalanceVersion<0 || State.Setup.CombatBalanceVersion>1
        || (State.Setup.CombatBalanceVersion==1 && State.Setup.EscortVersion!=1))return Corrupt("Ungueltige Kampfbalance.");
    auto Physics=ValidatePhysicalWorld();if(!Physics)return Physics;
    if(State.Setup.CombatFeedbackVersion<0||State.Setup.CombatFeedbackVersion>1)return Corrupt("Unbekannte Gefechtsrueckmeldung.");
    if(State.Setup.ResearchPacingVersion<0 || State.Setup.ResearchPacingVersion>1
        || (State.Setup.ResearchPacingVersion==1 && (!State.bActive || !State.Setup.bExpandedCatalog || State.Setup.PhysicalWorldVersion!=1 || State.Setup.CombatFeedbackVersion!=1)))
        return Corrupt("Unbekanntes oder inkompatibles Forschungstempo.");
    if(State.Setup.FrontierSectorVersion<0 || State.Setup.FrontierSectorVersion>1
        || (State.Setup.FrontierSectorVersion==1 && (!State.bActive || !State.Setup.bExpandedCatalog)))
        return Corrupt("Unbekanntes oder inkompatibles Grenzsektorprofil.");
    if(State.Setup.FreePortVersion<0 || State.Setup.FreePortVersion>1
        || (State.Setup.FreePortVersion==1 && (!State.bActive || !State.Setup.bExpandedCatalog)))
        return Corrupt("Unbekanntes oder inkompatibles Freihafenprofil.");
    if(State.Setup.DecisionEventsVersion<0 || State.Setup.DecisionEventsVersion>1
        || (State.Setup.DecisionEventsVersion==1 && (!State.bActive || !State.Setup.bExpandedCatalog)))
        return Corrupt("Unbekanntes oder inkompatibles Entscheidungsereignis-Profil.");
    if(State.Setup.ColonyManagementVersion<0 || State.Setup.ColonyManagementVersion>1
        || (State.Setup.ColonyManagementVersion==1 && (!State.bActive || !State.Setup.bExpandedCatalog)))
        return Corrupt("Unbekanntes oder inkompatibles Kolonieverwaltungsprofil.");
    if(State.Setup.DiscoveryVersion<0 || State.Setup.DiscoveryVersion>1
        || (State.Setup.DiscoveryVersion==1 && (!State.bActive || !State.Setup.bExpandedCatalog)))
        return Corrupt("Unbekanntes oder inkompatibles Entdeckungsprofil.");
    if(State.Setup.StandingOrdersVersion<0 || State.Setup.StandingOrdersVersion>1
        || (State.Setup.StandingOrdersVersion==1 && (!State.bActive || !State.Setup.bExpandedCatalog)))
        return Corrupt("Unbekanntes oder inkompatibles Profil fuer stehende Befehle.");
    auto Salvage=ValidateSalvage();if(!Salvage)return Salvage;
    auto Discovery=ValidateDiscoverySites();if(!Discovery)return Discovery;
    auto Frontier=ValidateFrontierSectors();if(!Frontier)return Frontier;
    auto FreePort=ValidateFreePorts();if(!FreePort)return FreePort;
    auto DecisionEvents=ValidateDecisionEvents();if(!DecisionEvents)return DecisionEvents;
    if(State.Setup.FleetRoutingVersion<0||State.Setup.FleetRoutingVersion>1||
        (State.Setup.FleetRoutingVersion==1&&State.Setup.SalvageVersion!=1))return Corrupt("Ungueltiges Flottenroutenprofil.");
    if(State.Setup.FreeTravelVersion<0||State.Setup.FreeTravelVersion>1||
        (State.Setup.FreeTravelVersion==1&&(!State.bActive||State.Setup.FleetRoutingVersion!=0)))
        return Corrupt("Ungueltiges Profil fuer direkte Reisen.");
    if (State.Setup.RangeTacticsVersion < 0 || State.Setup.RangeTacticsVersion > 1 ||
        (State.Setup.RangeTacticsVersion == 1 && (!State.bActive || State.Setup.FreeTravelVersion != 1 || !State.Setup.bExpandedCatalog)))
        return Corrupt("Ungueltiges Profil fuer Gefechtsdistanzen.");
    for(const auto& Empire:State.Empires)
        if(Empire.OpeningMilestones>(State.Setup.ResearchPacingVersion==1?7:0))return Corrupt("Ungueltige Startziele.");
    if(State.Setup.bExpandedCatalog && State.CatalogHash!=FPaxResearchCatalog::CatalogHash())return Fail(EPaxCampaignError::UnsupportedVersion,"Der Forschungskatalog passt nicht zu diesem Spielstand.");
    if(!State.Setup.bExpandedCatalog && !State.CatalogHash.empty())return Corrupt("Katalogkennung im alten Regelprofil.");
    if(!State.bActive)
    {
        if(State.Tick || !State.Systems.empty() || !State.Empires.empty() || !State.Planets.empty() || !State.Designs.empty()
            || !State.Jobs.empty() || !State.Ships.empty() || !State.Battles.empty() || !State.Events.empty() || !State.Fleets.empty() || !State.Relations.empty() || !State.FrontierSectors.empty() || !State.FreePorts.empty() || !State.DiscoverySites.empty() || !State.DecisionEvents.empty() || State.NextDecisionEventTick) return Corrupt("Inaktive Kampagne enthaelt Spielzustand.");
        return ValidateCombatFeedback();
    }
    if((State.Setup.SystemCount!=8 && State.Setup.SystemCount!=16 && State.Setup.SystemCount!=32) || State.PlayerEmpireId!=0
        || State.Setup.VisualStyle<0 || State.Setup.VisualStyle>2 || State.Tick>1000000000000ull || State.NextEventSequence==0 || State.NextEventSequence>1000000000000000ull) return Corrupt("Ungueltiger Kampagnenkopf.");
    if(!FPaxCampaignCatalog::ValidateRace(State.Setup.PlayerRace) || !Text(State.Setup.PlayerRace.Name)) return Corrupt("Ungueltige Spielerspezies.");
    if(State.Setup.PlayerRace.PresetId>=2&&(!State.Setup.bExpandedCatalog||State.Setup.VisualStyle!=State.Setup.PlayerRace.PresetId-2))
        return Corrupt("Vorgabespezies und Basisrasse unterscheiden sich.");
    const bool Physical=State.Setup.PhysicalWorldVersion==1;
    if(State.Systems.size()!=static_cast<size_t>(State.Setup.SystemCount) || State.Empires.size()!=2
        ||(!Physical&&State.Planets.size()!=State.Systems.size()*3)||(Physical&&(State.Planets.size()<State.Systems.size()*4||State.Planets.size()>State.Systems.size()*8))
        || State.Designs.size()>1024 || State.Jobs.size()>512 || State.Ships.size()>4096 || State.Battles.size()>512 || State.Events.size()>256 || State.Fleets.size()>18 || State.Relations.size()>1 || State.FrontierSectors.size()>MaxFrontierSectors || State.FreePorts.size()>MaxFreePorts || State.DecisionEvents.size()>MaxDecisionEvents) return Corrupt("Ungueltige Listenlaengen.");
    size_t HistoricalParticipants=0,QueuedShips=0;
    for(const auto& B:State.Battles) HistoricalParticipants+=B.ShipIds.size();
    for(const auto& J:State.Jobs) if(J.Kind==EPaxCampaignJobKind::Ship) ++QueuedShips;
    if(HistoricalParticipants>MaxHistoricalParticipants || State.Ships.size()+QueuedShips>4096
        || static_cast<uint64_t>(State.NextShipId)+QueuedShips>MaxId) return Corrupt("Reservierte Flotten- oder Historiengrenze ueberschritten.");
    std::set<int32_t> SystemIds,EmpireIds,PlanetIds;
    for(const auto& S:State.Systems) if(S.Id<1 || S.Id>State.Setup.SystemCount || !SystemIds.insert(S.Id).second || !Text(S.Name)
        || !std::isfinite(S.X) || !std::isfinite(S.Y) || std::abs(S.X)>2 || std::abs(S.Y)>2 || S.NebulaDensity<0 || S.NebulaDensity>100
        ||(State.Setup.GalaxyFogOfWarVersion==1&&(S.DiscoveredEmpiresMask&0xfcu))) return Corrupt("Ungueltiges Sternsystem.");
    for(const auto& E:State.Empires)
    {
        if(E.Id<0 || E.Id>1 || E.VisualStyle<0 || E.VisualStyle>2 || !EmpireIds.insert(E.Id).second || !StockValid(E.Stock) || !Text(E.Race.Name) || !FPaxCampaignCatalog::ValidateRace(E.Race)) return Corrupt("Ungueltiges Reich.");
        if(E.Race.PresetId>=0)
        {const auto* Preset=FPaxCampaignCatalog::RacePreset(E.Race.PresetId); if(!Preset||E.Race.Name!=Preset->Name || E.Race.TraitIds!=Preset->TraitIds) return Corrupt("Vorgabespezies wurde veraendert.");}
        if(E.Race.PresetId>=2&&(!State.Setup.bExpandedCatalog||E.VisualStyle!=E.Race.PresetId-2))
            return Corrupt("Reichsspezies und Basisrasse unterscheiden sich.");
        std::set<int32_t> TechIds;
        for(int32_t Id:E.CompletedTechIds) if((State.Setup.bExpandedCatalog ? Id<1000:Id>=1000) || !FPaxCampaignCatalog::Tech(Id) || !TechIds.insert(Id).second) return Corrupt("Ungueltige Forschungsliste.");
        for(int32_t Id:E.CompletedTechIds)if(const auto* Tech=FPaxResearchCatalog::Tech(Id))if(!Tech->RaceKey.empty()&&Tech->RaceKey!=GetEmpireRaceKey(E.Id))return Corrupt("Forschung einer fremden Bauweise.");
        for(int32_t Id:E.CompletedTechIds) for(int32_t Prerequisite:FPaxCampaignCatalog::Tech(Id)->Prerequisites)
            if(!Contains(E.CompletedTechIds,Prerequisite)) return Corrupt("Forschungsvoraussetzung fehlt.");
        if(E.ResearchTechId)
        {
            const auto* Tech=FPaxCampaignCatalog::Tech(E.ResearchTechId);
            if(!Tech || (State.Setup.bExpandedCatalog ? Tech->Id<1000:Tech->Id>=1000) || HasTech(E.Id,Tech->Id) || E.ResearchProgress<0 || E.ResearchProgress>=Tech->ResearchCost) return Corrupt("Ungueltiges Forschungsprojekt.");
            for(int32_t Required:Tech->Prerequisites) if(!HasTech(E.Id,Required)) return Corrupt("Forschungsprojekt ist gesperrt.");
        }
        else if(E.ResearchProgress) return Corrupt("Forschungsfortschritt ohne Projekt.");
        if(!State.Setup.bExpandedCatalog && (E.bResearchPaused || !E.ResearchProjects.empty()))return Corrupt("Erweiterte Forschung im alten Regelprofil.");
        if(E.ResearchProjects.size()>FPaxResearchCatalog::Technologies().size())return Corrupt("Zu viele gespeicherte Forschungsprojekte.");
        std::set<int32_t> Projects;
        for(const auto& P:E.ResearchProjects) {
            const auto* T=FPaxResearchCatalog::Tech(P.TechId);
            if(!T || !Projects.insert(P.TechId).second || HasTech(E.Id,P.TechId) || P.Work<0 || P.Work>=static_cast<int64_t>(T->CostFP)*24000)return Corrupt("Ungueltiger gespeicherter Forschungsfortschritt.");
            for(int Id:T->Prerequisites)if(!HasTech(E.Id,Id))return Corrupt("Gespeichertes Forschungsprojekt ist gesperrt.");
        }
        if(E.ResearchGoalQueue.size()>static_cast<size_t>(FPaxCampaign::MaxResearchGoalQueue))return Corrupt("Zu viele Forschungsziele in der Warteschlange.");
        if(State.Setup.ResearchGoalVersion==0 && (E.ResearchGoalTechId || !E.ResearchGoalQueue.empty()))return Corrupt("Forschungsziel im alten Regelprofil.");
        if(State.Setup.ResearchGoalVersion==1 && E.ResearchGoalQueue.size()>1)return Corrupt("Ungueltiges Forschungszielprofil.");
        std::set<int32_t> QueuedGoals;
        for(int32_t GoalId:E.ResearchGoalQueue)
        {
            const auto* Goal=FPaxResearchCatalog::Tech(GoalId);
            if(!State.Setup.bExpandedCatalog||State.Setup.ResearchGoalVersion<1||!Goal||HasTech(E.Id,GoalId)
                ||(!Goal->RaceKey.empty()&&Goal->RaceKey!=GetEmpireRaceKey(E.Id))||!QueuedGoals.insert(GoalId).second)return Corrupt("Ungueltiges Forschungsziel.");
        }
        if(E.ResearchGoalQueue.empty())
        {
            if(E.ResearchGoalTechId)return Corrupt("Ungueltiges Forschungsziel.");
        }
        else if(E.ResearchGoalTechId!=E.ResearchGoalQueue.front())return Corrupt("Forschungsziel und Warteschlange unterscheiden sich.");
        if(State.Setup.bExpandedCatalog && E.ResearchTechId && E.ResearchProgress!=GetResearchWork(E.Id,E.ResearchTechId)/24000)return Corrupt("Forschungsanzeige und Bruchteile unterscheiden sich.");
        if((E.bResearchPaused&&!E.ResearchTechId)||E.AbilityReadyTick>State.Tick+10000000ull||E.EnergyWork<=-60000||E.EnergyWork>=60000||E.AlloyWork<=-60000||E.AlloyWork>=60000||E.InfluenceWork<=-60000||E.InfluenceWork>=60000)return Corrupt("Ungueltige Forschungs-/Wirtschaftsreste.");

    }
    const auto& Player=FindEmpire(0)->Race;
    if(State.Setup.bExpandedCatalog&&FindEmpire(0)->VisualStyle!=State.Setup.VisualStyle)return Corrupt("Spielerreich und Basisrasse unterscheiden sich.");
    if(Player.PresetId!=State.Setup.PlayerRace.PresetId || Player.Name!=State.Setup.PlayerRace.Name || Player.TraitIds!=State.Setup.PlayerRace.TraitIds) return Corrupt("Spielerspezies und Setup unterscheiden sich.");
    for(const auto& P:State.Planets)
    {
        if(!SystemIds.count(P.SystemId) || P.OrbitIndex<0 || P.OrbitIndex>(Physical?7:2) || P.Id!=P.SystemId*10+P.OrbitIndex+1 || !PlanetIds.insert(P.Id).second
            || P.TypeId<0 || P.TypeId>2 || P.OwnerEmpireId<-1 || P.OwnerEmpireId>1 || P.Population<0 || P.Population>1000000 || P.Buildings.size()>(State.Setup.bExpandedCatalog?FPaxResearchCatalog::Buildings().size():6u)) return Corrupt("Ungueltiger Planet.");
        if(P.Climate<0||P.Climate>10||P.Defense<0||P.Defense>100000000||P.MaxDefense<0||P.MaxDefense>100000000||P.Occupation<0||P.Occupation>100||P.GrowthWork<0||P.GrowthWork>=600000||P.FoodStore<0||P.FoodStore>1000000||P.WaterStore<0||P.WaterStore>1000000||P.Ecology<0||P.Ecology>100||P.Unrest<0||P.Unrest>100||P.AnalysisMask>3||P.OreReserve<0||P.OreReserve>100000000||(P.bDestroyed&&(P.OwnerEmpireId!=-1||P.Population||!P.Buildings.empty())))return Corrupt("Ungueltiger Planetenzustand.");
        if((P.OwnerEmpireId==-1 && (P.Population || !P.Buildings.empty())) || (P.OwnerEmpireId>=0 && P.Population==0)) return Corrupt("Ungueltige Kolonie."); if(P.bAutoBuild && (State.Setup.ColonyManagementVersion!=1 || P.OwnerEmpireId<0 || P.bDestroyed)) return Corrupt("Ungueltige Autobau-Einstellung."); if(P.AutoBuildFocus<0||P.AutoBuildFocus>4||(P.AutoBuildFocus!=0&&(State.Setup.ColonyManagementVersion!=1||!State.Setup.bExpandedCatalog||P.OwnerEmpireId<0||P.bDestroyed))) return Corrupt("Ungueltiger Autobau-Schwerpunkt.");
        std::set<int32_t> Buildings;
        for(const auto& B:P.Buildings)
        {const auto* D=FPaxCampaignCatalog::Building(B.TypeId); if(!D || (State.Setup.bExpandedCatalog ? B.TypeId<2000:B.TypeId>=2000) || B.Level<1 || B.Level>D->MaxLevel || !Buildings.insert(B.TypeId).second || !HasTech(P.OwnerEmpireId,D->RequiredTechId)||(!D->RaceKey.empty()&&D->RaceKey!=GetEmpireRaceKey(P.OwnerEmpireId))) return Corrupt("Ungueltiges Gebaeude.");}
    }
    std::map<int32_t,std::set<int32_t>> Revisions; std::map<int32_t,int32_t> Owners;
    if(State.NextDesignId<1 || State.NextDesignId>1000000000) return Corrupt("Ungueltiger Designzaehler.");
    for(const auto& D:State.Designs)
    {
        const auto* Hull=FPaxCampaignCatalog::Hull(D.HullId); const auto* Core=FPaxCampaignCatalog::Core(D.CoreId);
        if(D.Id<1 || D.Id>=State.NextDesignId || D.Revision<1 || D.Revision>1024 || !FindEmpire(D.OwnerEmpireId) || !Text(D.Name)
            || !Hull || !Core || (State.Setup.bExpandedCatalog ? (D.HullId<3000||D.CoreId<10000):(D.HullId>=3000||D.CoreId>=10000)) || D.ModuleIds.size()>64 || GetDesignUsedSlots(D)>GetDesignModuleSlots(D) || (!D.bCaptured&&!HasTech(D.OwnerEmpireId,Hull->RequiredTechId))
            || (!D.bCaptured&&!HasTech(D.OwnerEmpireId,Core->RequiredTechId)) || !Revisions[D.Id].insert(D.Revision).second) return Corrupt("Ungueltiger Schiffsentwurf.");
        if(!D.bCaptured&&(!Hull->RaceKey.empty()&&Hull->RaceKey!=GetEmpireRaceKey(D.OwnerEmpireId)))return Corrupt("Rumpf einer fremden Bauweise ohne Kaperstatus.");
        if(!D.bCaptured&&D.HullId>=3000&&GetDesignMass(D)>Hull->Mass)return Corrupt("Ueberladener Rumpf.");
        if(Owners.count(D.Id) && Owners[D.Id]!=D.OwnerEmpireId) return Corrupt("Entwurfsbesitzer wechselt."); Owners[D.Id]=D.OwnerEmpireId;
        std::set<int32_t> Unique;
        for(int32_t Id:D.ModuleIds)
        {
            const auto* M=FPaxCampaignCatalog::Module(Id);
            if(!M || (State.Setup.bExpandedCatalog ? Id<20000:Id>=20000) || (!D.bCaptured&&!HasTech(D.OwnerEmpireId,M->RequiredTechId)) || (M->Kind==EPaxCampaignModuleKind::Command && D.HullId!=5 && !(D.HullId>=3000 && (Hull->Role=="Kapital" || Hull->Key=="sh_kommandoschiff")))) return Corrupt("Ungueltiges Schiffsmodul.");
            if((M->Kind==EPaxCampaignModuleKind::Command || M->Kind==EPaxCampaignModuleKind::Sensor || M->Kind==EPaxCampaignModuleKind::Engine) && !Unique.insert(Id).second) return Corrupt("Doppeltes Hilfsmodul.");
        }
        if(!D.bCaptured&&DesignPowerDraw(D)>GetDesignPowerOutput(D)) return Corrupt("Ueberlasteter Reaktor.");
    }
    for(const auto& Entry:Revisions) if(*Entry.second.rbegin()!=static_cast<int32_t>(Entry.second.size())) return Corrupt("Entwurfsrevision fehlt.");
    if(!UniqueIds(State.Ships,State.NextShipId) || !UniqueIds(State.Jobs,State.NextJobId) || !UniqueIds(State.Battles,State.NextBattleId)) return Corrupt("Doppelte IDs oder ungueltiger Zaehler.");
    std::map<int32_t,const FPaxCampaignShip*> ShipLookup;
    for(const auto& S:State.Ships) ShipLookup[S.Id]=&S;
    for(const auto& S:State.Ships)
    {
        if(S.EscortTargetShipId)
        {
            const auto* Target=FindShip(S.EscortTargetShipId);
            if(!Target || S.bManualBattleMove || S.OrderKind!=EPaxCampaignOrderKind::None || !IsEscortAssignmentValid(S,*Target))return Corrupt("Ungueltiger Geleitschutzauftrag.");
        }
        const auto* D=FindDesign(S.DesignId,S.DesignRevision); const auto* E=FindEmpire(S.OwnerEmpireId);
        if(!D || !E || D->OwnerEmpireId!=S.OwnerEmpireId || !SystemIds.count(S.SystemId)) return Corrupt("Ungueltiger Schiffsverweis.");
        const int32_t ExpectedHull=GetDesignHull(*D);
        if(S.MaxHull!=ExpectedHull || S.Hull<0 || S.Hull>S.MaxHull || S.MaxShield!=GetDesignShield(*D) || S.Shield<0 || S.Shield>S.MaxShield
            || S.TransitTicks<0 || S.TransitTotalTicks<S.TransitTicks || S.TransitTotalTicks>10000 || S.CooldownTicks<0 || S.CooldownTicks>1000
            || S.Tactic<EPaxCampaignTactic::Hold
            || S.Tactic>(State.Setup.RangeTacticsVersion==1?EPaxCampaignTactic::KeepRange:EPaxCampaignTactic::Shield)
            || std::abs(static_cast<int64_t>(S.BattleX))>12000 || std::abs(static_cast<int64_t>(S.BattleY))>12000
            || std::abs(static_cast<int64_t>(S.MoveTargetX))>12000 || std::abs(static_cast<int64_t>(S.MoveTargetY))>12000) return Corrupt("Ungueltige Schiffswerte.");
        if(S.DisabledUntilTick>State.Tick+10000000ull||S.ShieldOfflineUntilTick>State.Tick+10000000ull||S.DotUntilTick>State.Tick+10000000ull||S.LastCombatRound>State.Tick||S.DotDamage<0||S.DotDamage>100000000||S.ShieldImmunityHitsUsed<0||S.ShieldImmunityHitsUsed>1000||std::abs(static_cast<int64_t>(S.FormationOffsetX))>8000||std::abs(static_cast<int64_t>(S.FormationOffsetY))>8000||S.Crew<0||S.Crew>100||S.Morale<0||S.Morale>100||S.Ammo<0||S.Ammo>100||S.SupplyFuelWork<0||S.SupplyFuelWork>=24000||S.SupplyAmmoWork<0||S.SupplyAmmoWork>=24000||S.ShieldAdaptationPercent<0||S.ShieldAdaptationPercent>100||S.MaxFuel<1||S.MaxFuel>1000000||S.Fuel<0||S.Fuel>S.MaxFuel||(S.DefensePlanetId&&!FindPlanet(S.DefensePlanetId)))return Corrupt("Ungueltige erweiterte Schiffswerte.");
        if((S.TransitTicks>0 && (!SystemIds.count(S.DestinationSystemId) || S.DestinationSystemId==S.SystemId || S.BattleId))
            || (S.TransitTicks==0 && (S.DestinationSystemId || S.TransitTotalTicks))) return Corrupt("Ungueltige Schiffsreise.");
        if((S.bRetreating && (!S.BattleId || S.RetreatTicks<1 || S.RetreatTicks>12)) || (!S.bRetreating && S.RetreatTicks)) return Corrupt("Ungueltiger Rueckzug.");
        if(S.BattleId)
        {const auto* B=FindBattle(S.BattleId); if(!B || !B->bActive || B->SystemId!=S.SystemId || S.Hull<=0 || !Contains(B->ShipIds,S.Id)) return Corrupt("Ungueltiger Gefechtsverweis.");}
        if(S.TargetShipId && (!FindShip(S.TargetShipId) || FindShip(S.TargetShipId)->OwnerEmpireId==S.OwnerEmpireId)) return Corrupt("Ungueltiges Angriffsziel.");
        if(std::abs(static_cast<int64_t>(S.LocalX))>12000 || std::abs(static_cast<int64_t>(S.LocalY))>12000
            || std::abs(static_cast<int64_t>(S.NavigationTargetX))>12000 || std::abs(static_cast<int64_t>(S.NavigationTargetY))>12000
            || S.OrderKind<EPaxCampaignOrderKind::None || S.OrderKind>EPaxCampaignOrderKind::Attack) return Corrupt("Ungueltige Systemnavigation.");
        if(S.OrderKind==EPaxCampaignOrderKind::None && (S.NavigationPlanetId || S.AttackTargetShipId || S.NavigationTargetX || S.NavigationTargetY || S.bNavigationArrived))
            return Corrupt("Ungueltiger leerer Navigationsauftrag.");
        if(S.OrderKind==EPaxCampaignOrderKind::Navigate)
        {
            const auto* Planet=FindPlanet(S.NavigationPlanetId);
            if(S.AttackTargetShipId || (S.NavigationPlanetId && (!Planet || Planet->SystemId!=(S.TransitTicks ? S.DestinationSystemId:S.SystemId)))
                || (S.bNavigationArrived && (!S.NavigationPlanetId || S.TransitTicks))) return Corrupt("Ungueltiger Planetenkurs.");
        }
        if(S.OrderKind==EPaxCampaignOrderKind::Attack)
        {
            const auto It=ShipLookup.find(S.AttackTargetShipId);
            if(S.NavigationPlanetId || S.bNavigationArrived || It==ShipLookup.end() || It->second->OwnerEmpireId==S.OwnerEmpireId)
                return Corrupt("Ungueltiger Angriffsauftrag.");
        }
        if(S.Hull==0 && S.OrderKind!=EPaxCampaignOrderKind::None) return Corrupt("Zerstoertes Schiff hat Navigationsauftrag.");
        if(S.bSiegeOrder && (State.Setup.ResearchPacingVersion!=1 || S.OrderKind!=EPaxCampaignOrderKind::Navigate || !S.NavigationPlanetId || S.DefensePlanetId))
            return Corrupt("Belagerung ohne zugehoerigen Planetenkurs.");
        if((S.bAutoExplore && (State.Setup.StandingOrdersVersion!=1 || S.Hull<=0 || !FindEmpire(S.OwnerEmpireId)))
            || (!S.bAutoExplore && S.AutoExploreTargetSystemId)
            || (S.AutoExploreTargetSystemId && (!S.bAutoExplore || !FindSystem(S.AutoExploreTargetSystemId))))
            return Corrupt("Ungueltiger stehender Erkundungsbefehl.");
        if(S.PlanetFireReadyTick > State.Tick+PlanetBombardmentCooldown ||
            (S.PlanetLandingCompleteTick && (S.PlanetLandingCompleteTick <= State.Tick || S.PlanetLandingCompleteTick > State.Tick+PlanetLandingTicks
                || !S.bNavigationArrived || !S.NavigationPlanetId || S.BattleId || S.Hull<=0))
            || ((S.PlanetFireReadyTick || S.PlanetLandingCompleteTick) &&
                (State.Setup.FreeTravelVersion!=1 || State.Setup.ResearchPacingVersion!=1)))
            return Corrupt("Ungueltige Phase des Planetenangriffs.");
    }
    std::set<int32_t> BusyPlanets,RefittingShips;std::map<int32_t,int32_t> ShipJobCounts,BuildingJobCounts;std::set<std::pair<int32_t,int32_t>> QueuedBuildings;
    for(const auto& J:State.Jobs)
    {
        const auto* P=FindPlanet(J.PlanetId);
        if(!P || P->OwnerEmpireId!=J.OwnerEmpireId || (!State.Setup.bExpandedCatalog&&!BusyPlanets.insert(J.PlanetId).second) || J.RemainingTicks<1 || J.RemainingTicks>J.TotalTicks || J.ProgressRemainder<0 || J.ProgressRemainder>=100
            || J.TotalTicks>(State.Setup.bExpandedCatalog?1000000:1000) || J.Kind<EPaxCampaignJobKind::Building || J.Kind>EPaxCampaignJobKind::Refit) return Corrupt("Ungueltiger Auftrag.");
        if(State.Setup.bExpandedCatalog) {
            if(J.Kind==EPaxCampaignJobKind::Building) {
                if(State.Setup.ColonyManagementVersion==1) {
                    if(++BuildingJobCounts[J.PlanetId]>MaxBuildingQueue)return Corrupt("Zu viele Bauauftraege in der Warteschlange.");
                    if(!QueuedBuildings.insert({J.PlanetId,J.DefinitionId}).second)return Corrupt("Doppelter Bauauftrag in der Warteschlange.");
                } else if(!BusyPlanets.insert(J.PlanetId).second)return Corrupt("Doppelter planetarer Bauauftrag.");
            }
            if(J.Kind!=EPaxCampaignJobKind::Building && ++ShipJobCounts[J.PlanetId]>32)return Corrupt("Zu viele parallele Werftauftraege.");
            if(State.Setup.ColonyManagementVersion==1&&!StockValid(J.PaidCost))return Corrupt("Ungueltige Auftragskosten.");
        }
        if(J.Kind==EPaxCampaignJobKind::Building)
        {const auto* B=FPaxCampaignCatalog::Building(J.DefinitionId); if(!B || !HasTech(J.OwnerEmpireId,B->RequiredTechId) || Level(*P,J.DefinitionId)>=B->MaxLevel) return Corrupt("Ungueltiger Bauauftrag.");}
        else
        {
            const auto* D=FindDesign(J.DesignId,J.DesignRevision);
            if(!D || D->OwnerEmpireId!=J.OwnerEmpireId || (!State.Setup.bExpandedCatalog&&!HasShipyard(J.OwnerEmpireId,P->Id))) return Corrupt("Ungueltiger Werftauftrag.");
            if(J.Kind==EPaxCampaignJobKind::Refit)
            {const auto* S=FindShip(J.ShipId); if(!S || S->OwnerEmpireId!=J.OwnerEmpireId || S->SystemId!=P->SystemId || S->TransitTicks || S->OrderKind!=EPaxCampaignOrderKind::None
                || !RefittingShips.insert(S->Id).second || FindDesign(S->DesignId,S->DesignRevision)->HullId!=D->HullId) return Corrupt("Ungueltiger Umbauauftrag.");}
        }
    }
    for(const auto& B:State.Battles)
    {
        if(!SystemIds.count(B.SystemId) || B.StartedTick>State.Tick || B.WinnerEmpireId<-1 || B.WinnerEmpireId>1 || B.ShipIds.empty() || B.ShipIds.size()>4096) return Corrupt("Ungueltiges Gefecht.");
        std::set<int32_t> Ids,Sides;
        for(int32_t Id:B.ShipIds)
        {const auto It=ShipLookup.find(Id); if(It==ShipLookup.end() || !Ids.insert(Id).second) return Corrupt("Ungueltige Gefechtsteilnehmer."); const auto* S=It->second; if(S->Hull>0 && S->BattleId==B.Id) Sides.insert(S->OwnerEmpireId);}
        if(B.bActive && (Sides.size()<2 || B.WinnerEmpireId!=-1)) return Corrupt("Ungueltiger aktiver Gefechtszustand.");
    }
    std::set<std::pair<int32_t,int32_t>> FleetSlots;std::set<int32_t> FleetMembers;
    for(const auto& F:State.Fleets) {
        if(!FindEmpire(F.OwnerEmpireId)||F.Number<1||F.Number>9||F.ShipIds.empty()||F.ShipIds.size()>64||!FleetSlots.insert({F.OwnerEmpireId,F.Number}).second||F.Tactic<EPaxCampaignTactic::Hold||F.Tactic>EPaxCampaignTactic::Shield)return Corrupt("Ungueltige Flotte.");
        if(F.DefensePlanetId&&(!FindPlanet(F.DefensePlanetId)||FindPlanet(F.DefensePlanetId)->OwnerEmpireId!=F.OwnerEmpireId))return Corrupt("Ungueltiger Verteidigungsorbit.");
        for(int Id:F.ShipIds){const auto* Ship=FindShip(Id);if(!Ship||Ship->Hull<=0||Ship->OwnerEmpireId!=F.OwnerEmpireId||!FleetMembers.insert(Id).second)return Corrupt("Ungueltige Flottenmitglieder.");}
        const auto Route = ValidateFleetRoute(F);
        if (!Route) return Route;
    }
    for(const auto& R:State.Relations)if(R.EmpireA!=0||R.EmpireB!=1||R.Level<EPaxCampaignRelation::War||R.Level>EPaxCampaignRelation::Federation||R.PendingFromEmpireId<-1||R.PendingFromEmpireId>1||R.PendingLevel<0||R.PendingLevel>4||R.OfferExpiresTick>State.Tick+10000000ull
        ||R.Value<0||R.Value>DiplomacyMaxValue||R.LastDelta<-DiplomacyMaxValue||R.LastDelta>DiplomacyMaxValue
        ||R.LastReason<EPaxCampaignDiplomacyReason::None||R.LastReason>EPaxCampaignDiplomacyReason::OfferAccepted
        ||R.LastChangeTick>State.Tick)return Corrupt("Ungueltige diplomatische Beziehung.");
    uint64_t Sequence=State.NextEventSequence-State.Events.size(),LastTick=0;
    if(State.NextEventSequence<=State.Events.size()) return Corrupt("Ungueltige Ereigniszaehler.");
    for(const auto& E:State.Events)
    {
        if(E.Sequence!=Sequence++ || E.Tick>State.Tick || E.Tick<LastTick || E.EmpireId<-1 || E.EmpireId>1 || E.EntityId<=0
            || E.Kind<EPaxCampaignEventKind::ResearchCompleted || E.Kind>EPaxCampaignEventKind::DiscoveryResolved || (E.SystemId && !SystemIds.count(E.SystemId))) return Corrupt("Ungueltige Ereignishistorie.");
        LastTick=E.Tick;
    }
    return ValidateCombatFeedback();
}
