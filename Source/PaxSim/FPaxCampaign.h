#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include "FPaxResearchCatalog.h"
#include "FPaxResearchGoalPlanner.h"
#include "FPaxPhysicalWorld.h"
#include "FPaxSimTypes.h"

#ifndef PAXSIM_API
#define PAXSIM_API
#endif

enum class EPaxCampaignError : int32_t
{
    None, Inactive, InvalidSetup, UnknownEmpire, UnknownDefinition, NotOwner,
    Locked, InsufficientResources, Busy, InvalidDesign, SlotLimit, PowerBudget,
    InvalidTarget, NoShipyard, InCombat, NoRoute, CorruptData, UnsupportedVersion, LimitExceeded,
    InsufficientLandingForces
};

struct FPaxCampaignResult
{
    EPaxCampaignError Error = EPaxCampaignError::None;
    std::string Message;
    int32_t EntityId = 0;
    int32_t Revision = 0;
    bool Ok() const { return Error == EPaxCampaignError::None; }
    explicit operator bool() const { return Ok(); }
};

struct FPaxCampaignStock
{
    int32_t Energy = 0, Alloys = 0, Influence = 0, Research = 0;
};
struct FPaxCampaignEconomyBreakdown
{
    int64_t EnergyPerMinute = 0;
    int64_t AlloysPerMinute = 0;
    int64_t CreditsIncomePerMinute = 0;
    int64_t CreditsMaintenancePerMinute = 0;
    int64_t CreditsShipUpkeepPerMinute = 0;
    int64_t CreditsResearchPerMinute = 0;
    int64_t CreditsNetPerMinute = 0;
    int64_t ResearchFPPerMinute = 0;
};

enum class EPaxCampaignModuleKind : int32_t { Weapon, Shield, Armour, Command, Sensor, Engine };
enum class EPaxCampaignJobKind : int32_t { Building, Ship, Refit };
enum class EPaxCampaignTactic : int32_t { Hold, Breakthrough, Shield, KeepRange };
enum class EPaxCampaignOutcome : int32_t { Ongoing, Victory, Defeat, Draw };
// Campaign goal stored in the setup. It is a real rule: it warns at 75 % and 90 % and ends the campaign when reached.
enum class EPaxCampaignGoal : int32_t { Free = 0, Supremacy = 1, Research = 2, Economy = 3 };
enum class EPaxCampaignOutcomeReason : int32_t { None = 0, Conquest = 1, Goal = 2 };
struct FPaxCampaignGoalProgress
{
    EPaxCampaignGoal Goal = EPaxCampaignGoal::Free;
    int32_t Current = 0;
    int32_t Target = 0;
    bool bReached = false;
    float Fraction() const
    {
        if (Target <= 0) { return 0.f; }
        const int32_t Clamped = Current < 0 ? 0 : Current > Target ? Target : Current;
        return static_cast<float>(Clamped) / static_cast<float>(Target);
    }
};
enum class EPaxCampaignEventKind : int32_t
{
    ResearchCompleted, BuildingCompleted, ShipCompleted, RefitCompleted,
    Colonized, Arrived, BattleStarted, BattleEnded, ShipDestroyed, FlagshipLost,
    AbilityExecuted, AbilityFailed, DiplomacyChanged, JumpDetected, FrontierCrisis, FrontierResolved,
    FreePortDelivery, FreePortRaid, CampaignGoalWarning, DecisionEventOpened, DecisionEventResolved,
    DiscoverySiteFound, DiscoveryResolved
};
enum EPaxOpeningMilestone : uint8_t { OpeningColony=1, OpeningResearch=2, OpeningShip=4 };

struct FPaxCampaignTechDefinition
{
    int32_t Id = 0;
    std::string Name, Description;
    int32_t ResearchCost = 0;
    std::vector<int32_t> Prerequisites;
};
struct FPaxCampaignBuildingDefinition
{
    int32_t Id = 0;
    std::string Name, Description;
    int32_t RequiredTechId = 0;
    FPaxCampaignStock Cost;
    int32_t BuildTicks = 0;
    FPaxCampaignStock Income;
    std::string Key;
    EPaxResearchBuildingScope Scope = EPaxResearchBuildingScope::Planet;
    int32_t Upkeep = 0, MaxLevel = 5;
    std::string RaceKey;
};
struct FPaxCampaignHullDefinition
{
    int32_t Id = 0;
    std::string Name, Description;
    int32_t RequiredTechId = 0, ModuleSlots = 0, Hull = 0, MoveTicks = 0;
    FPaxCampaignStock Cost;
    int32_t BuildTicks = 0;
    std::string Key, Role;
    int32_t Tier = 0;
    std::string RaceKey;
    int32_t Mass = 0;
    // 0.7.0 role-based combat overlay. Not part of the frozen research catalog.
    int32_t Shield = 0, Armour = 0, EvasionPercent = 0, BattleSpeed = 0, Initiative = 0;
};
struct FPaxCampaignCoreDefinition
{
    int32_t Id = 0;
    std::string Name, Description;
    int32_t RequiredTechId = 0, PowerOutput = 0;
    FPaxCampaignStock Cost;
    std::string Key;
    int32_t Mass = 0;
};
struct FPaxCampaignModuleDefinition
{
    int32_t Id = 0;
    std::string Name, Description;
    EPaxCampaignModuleKind Kind = EPaxCampaignModuleKind::Weapon;
    int32_t RequiredTechId = 0, PowerDraw = 0, Damage = 0, Range = 0, CooldownTicks = 0;
    FPaxCampaignStock Cost;
    std::string Key, Family;
    int32_t Salvos = 1;
    std::vector<FPaxResearchStatValue> Stats;
    int32_t Slots = 1, Mass = 0;
};
struct FPaxCampaignTraitDefinition
{
    int32_t Id = 0;
    std::string Name, Description;
    int32_t Points = 0;
    int32_t EconomyPercent = 0, ResearchPercent = 0, HullPercent = 0, AttackPercent = 0, SpeedPercent = 0;
};
struct FPaxCampaignRace
{
    int32_t PresetId = 0; // Legacy0/1; expanded2/3/4; -1 custom. Independent of empire ID.
    std::string Name = "Concordia";
    std::vector<int32_t> TraitIds;
};
struct FPaxCampaignSetup
{
    int32_t Seed = 42;
    int32_t SystemCount = 8; // 8, 16 or 32
    FPaxCampaignRace PlayerRace;
    bool bExpandedCatalog = false;
    int32_t VisualStyle = 0; // Persisted expanded basis race0/1/2; normalized for presets2/3/4.
    int32_t PhysicalWorldVersion = 0; // Legacy API default; normal new-game UI explicitly selects1.
    static constexpr int64_t LegacyAstronomicalDaysPerSimSecondMillionths = 10000;
    static constexpr int64_t CurrentAstronomicalDaysPerSimSecondMillionths = 100000;
    int64_t AstronomicalDaysPerSimSecondMillionths = LegacyAstronomicalDaysPerSimSecondMillionths;
    int64_t AstronomicalEpochOffsetMillionths = 0; // Format 11 preserves orbital phase when the rate changes.
    int32_t CombatFeedbackVersion = 0; // Opt-in1 for new feedback campaigns; legacy formats1..4 remain0.
    int32_t ResearchPacingVersion = 0; // New campaign pace is opt-in; existing saves keep their rate.
    int32_t SalvageVersion = 0; // Opening salvage is opt-in; formats 1-6 keep their original rules.
    int32_t FleetRoutingVersion = 0; // Serialized compatibility for old queued fleet-route states.
    int32_t FreeTravelVersion = 0; // Profile 1 disables legacy queued routes; all profiles use fuel-free direct flight.
    int32_t EscortVersion = 0; // Profile 1 enables individual combat escorts.
    int32_t RangeTacticsVersion = 0; // Profile 1 enables the individual keep-range maneuver.
    int32_t CombatBalanceVersion = 0; // Profile 1 uses the generated 0.7.0 combat balance layer.
    int32_t FrontierSectorVersion = 0; // Opt-in short frontier crisis; old saves keep their rules.
    int32_t FreePortVersion = 0; // Opt-in neutral harbor / trade corridor campaign; formats 1-13 keep their rules.
    int32_t GalaxyFogOfWarVersion = 1; // New games persist exploration and reveal contacts only inside ship sensor range.
    int32_t ResearchGoalVersion = 0; // 1 legacy single goal (format 17); 2 ordered goal queue (format 18).
    int32_t CampaignGoal = 0; // 0 free, 1 supremacy, 2 research, 3 economy (format 19, expanded profile only).
    int32_t AiDifficulty = 1; // Rival AI level: 0 recruit, 1 officer, 2 admiral (format 19, expanded profile only).
    int32_t DecisionEventsVersion = 0; // Opt-in deterministic decision events (format 21, expanded profile only).
    int32_t ColonyManagementVersion = 0; // Opt-in construction queue, order cancellation and colony auto-build (format 22, expanded profile only).
    int32_t DiscoveryVersion = 0; // Opt-in sensor-uncovered discovery sites with one-time decisions (format 23, expanded profile only).
    int32_t StandingOrdersVersion = 0; // Opt-in persistent standing orders with automatic exploration (format 24, expanded profile only).
    // Measurement only, never persisted and never set by gameplay: an AI-run player empire plays
    // tall for the research and economy goals during balance runs (see IsGoalMeasurementBot).
    bool bGoalMeasurementBot = false;
};

// Colony auto-build priority; Balanced keeps the original selection order.
enum class EPaxColonyAutoBuildFocus : int32_t { Balanced = 0, Energy = 1, Research = 2, Industry = 3, Housing = 4 };
enum class EPaxCampaignCommandKind : int32_t
{
    Research, Building, Design, Ship, Refit, Move, Colonize, Tactic, Target, BattleMove, Retreat, Navigate, Attack,
    ResearchControl, FleetAssign, FleetTactic, DefendOrbit, Ability, SiegePlanet, Salvage,
    FleetRouteSet, FleetRouteResume, FleetRouteCancel, CeasePlanetAssault, EscortShip, FrontierSector, FreePort,
    AutoResolve, DecisionEvent, CancelJob, ColonyAutoBuild, Discovery, AutoExplore, ColonyAutoBuildFocus
};
enum class EPaxCampaignOrderKind : int32_t { None, Navigate, Attack };
struct FPaxCampaignPoint { double X = 0.0, Y = 0.0; };
struct FPaxCampaignCommand
{
    EPaxCampaignCommandKind Kind = EPaxCampaignCommandKind::Research;
    int32_t EmpireId = 0;
    int32_t PlanetId = 0, DefinitionId = 0, DesignId = 0, Revision = 0, ShipId = 0;
    int32_t DestinationSystemId = 0, TargetShipId = 0, X = 0, Y = 0;
    int32_t BattleId = 0;
    std::string Name;
    int32_t HullId = 2, CoreId = 6;
    std::vector<int32_t> ModuleIds;
    std::vector<int32_t> ShipIds; // Optional atomic group, at most FPaxCampaign::MaxCommandShips.
    EPaxCampaignTactic Tactic = EPaxCampaignTactic::Hold;
    std::vector<int32_t> WaypointSystemIds; // Used by FleetRouteSet with the complete expected ShipIds roster.
};

enum class EPaxFleetRouteStopReason : int32_t { None, InsufficientFuel, EnemyContact, Interrupted, Blocked };
struct FPaxCampaignFleetRouteLegPreview
{
    int32_t SystemId = 0;
    int32_t FuelCost = 0;
    int32_t MinimumFuelAfter = 0;
    uint32_t TransitTicks = 0; // Slowest ship of the fleet on this leg.
    bool bDestinationHasSupply = false;
};
struct FPaxCampaignFleetRoutePreview
{
    FPaxCampaignResult Result;
    std::vector<FPaxCampaignFleetRouteLegPreview> Legs;
    int32_t TotalFuelCost = 0;
    uint32_t TotalTransitTicks = 0;
    int32_t StopAfterLeg = 0; // 1-based leg where the execution would pause; 0 when it completes.
    EPaxFleetRouteStopReason StopReason = EPaxFleetRouteStopReason::None;
};
enum class EPaxAiBorderPhase : int32_t { Holding, Expanding, Scouting, Massing, Attacking };
/** Read-only derived frontier posture of one AI empire. Never mutates the campaign. */
struct FPaxAiBorderReport
{
    int32_t EmpireId = 0;
    EPaxAiBorderPhase Phase = EPaxAiBorderPhase::Holding;
    int32_t HomeSystemId = 0, BorderSystemId = 0, TargetSystemId = 0;
    int32_t ScoutShipId = 0, EscortShipId = 0, ReserveShipId = 0;
    int32_t BorderFleetCount = 0, CommittedFleetCount = 0;
    int32_t OwnStrength = 0, TargetStrength = 0;
    int32_t ScoutDistance = 0; // Jump hops from the nearest AI warship to the target.
    bool bScouted = false, bStrengthReady = false, bAssaultInProgress = false, bHomeThreatened = false;
    bool bArkAvailable = false, bArkReplacementQueued = false, bColonyEscort = false;
};
struct FPaxCampaignShipTravelPreview
{
    int32_t ShipId = 0, OriginSystemId = 0, DestinationSystemId = 0;
    double Distance = 0.0; // Distance in the same galactic coordinates used for jumps.
    int32_t FuelBefore = 0, FuelCost = 0, FuelAfter = 0;
    int32_t TransitTicks = 0; // Includes any formation delay. Local travel takes no jump ticks.
    bool bSuppliedAtOrigin = false;
    bool bDestinationHasSupply = false; // Network available after dispatch, without advancing time.
};

struct FPaxCampaignTravelPreview
{
    FPaxCampaignResult Result;
    std::vector<FPaxCampaignShipTravelPreview> Ships;
    int32_t TotalFuelCost = 0, SlowestTransitTicks = 0;
    int32_t EnergyBefore = 0, TotalEnergyCost = 0;
};

/** Ordered missing projects for one queued research goal. Steps are unique across the queue. */
struct FPaxResearchGoalPlan
{
    int32_t GoalTechId = 0;
    std::vector<int32_t> Steps;
};

class PAXSIM_API FPaxCampaignCatalog
{
public:
    static constexpr int32_t CustomTraitBudget = 6;
    static const std::vector<FPaxCampaignTechDefinition>& Technologies();
    static const std::vector<FPaxCampaignBuildingDefinition>& Buildings();
    // Browsing without a campaign uses the current balance. Simulation passes its saved version.
    static const std::vector<FPaxCampaignHullDefinition>& Hulls(int32_t CombatBalanceVersion = 1);
    static const std::vector<FPaxCampaignCoreDefinition>& Cores();
    static const std::vector<FPaxCampaignModuleDefinition>& Modules(int32_t CombatBalanceVersion = 1);
    static const std::vector<FPaxCampaignTraitDefinition>& Traits();
    static const std::vector<FPaxCampaignRace>& Races();
    /** Actual expanded race profiles. Legacy Races() remains byte-compatible. */
    static const std::vector<FPaxCampaignRace>& ExpandedRaces();
    static const FPaxCampaignRace* RacePreset(int32_t PresetId);
    static const FPaxCampaignTechDefinition* Tech(int32_t Id);
    static const FPaxCampaignBuildingDefinition* Building(int32_t Id);
    static const FPaxCampaignHullDefinition* Hull(int32_t Id, int32_t CombatBalanceVersion = 1);
    static const FPaxCampaignCoreDefinition* Core(int32_t Id);
    static const FPaxCampaignModuleDefinition* Module(int32_t Id, int32_t CombatBalanceVersion = 1);
    static const FPaxCampaignTraitDefinition* Trait(int32_t Id);
    static FPaxCampaignResult ValidateRace(const FPaxCampaignRace& Race);
};

struct FPaxCampaignEmpire
{
    int32_t Id = 0;
    bool bAI = false;
    FPaxCampaignRace Race;
    FPaxCampaignStock Stock;
    std::vector<int32_t> CompletedTechIds;
    int32_t ResearchTechId = 0, ResearchProgress = 0, ResearchGoalTechId = 0;
    std::vector<int32_t> ResearchGoalQueue; // Ordered goals; ResearchGoalTechId mirrors the first entry.
    bool bResearchPaused = false;
    struct FProject { int32_t TechId = 0; int64_t Work = 0; };
    std::vector<FProject> ResearchProjects;
    uint64_t AbilityReadyTick = 0;
    int64_t EnergyWork = 0, AlloyWork = 0, InfluenceWork = 0;
    int32_t VisualStyle = 0;
    uint8_t OpeningMilestones = 0;
};
struct FPaxCampaignSystem
{
    int32_t Id = 0;
    std::string Name;
    float X = 0, Y = 0; // normalized galaxy positions, generator-compatible
    int32_t NebulaDensity = 0; // 0..100 sensor attenuation; source nebula-vision research bypasses it
    uint8_t DiscoveredEmpiresMask = 0;
    FPaxPhysicalStar Physical;
};
struct FPaxCampaignBuilding
{
    int32_t TypeId = 0, Level = 1;
};
struct FPaxCampaignPlanet
{
    int32_t Id = 0, SystemId = 0, OrbitIndex = 0, TypeId = 0;
    int32_t OwnerEmpireId = -1, Population = 0;
    std::vector<FPaxCampaignBuilding> Buildings;
    bool bDestroyed = false;
    int32_t Climate = 0, Defense = 0, Occupation = 0;
    int64_t GrowthWork = 0;
    int32_t FoodStore = 100, WaterStore = 100, Ecology = 0, Unrest = 0;
    uint32_t AnalysisMask = 0;
    int32_t OreReserve = 10000;
    int32_t MaxDefense = 0;
    FPaxPhysicalPlanet Physical;
    bool bAutoBuild = false; // Colony auto-build toggle of the colony management profile.
    int32_t AutoBuildFocus = 0; // EPaxColonyAutoBuildFocus of the colony management profile.
};
struct FPaxCampaignDesign
{
    int32_t Id = 0, Revision = 1, OwnerEmpireId = 0;
    std::string Name;
    int32_t HullId = 2, CoreId = 6;
    std::vector<int32_t> ModuleIds;
    bool bCaptured = false;
};
struct FPaxCampaignJob
{
    int32_t Id = 0, OwnerEmpireId = 0, PlanetId = 0;
    EPaxCampaignJobKind Kind = EPaxCampaignJobKind::Building;
    int32_t DefinitionId = 0, DesignId = 0, DesignRevision = 0, ShipId = 0;
    int32_t RemainingTicks = 0, TotalTicks = 0;
    int64_t ProgressRemainder = 0;
    FPaxCampaignStock PaidCost; // Cost paid when the order was queued; used for the prorated refund.
};
struct FPaxCampaignShip
{
    int32_t Id = 0, OwnerEmpireId = 0, SystemId = 0;
    int32_t DesignId = 0, DesignRevision = 0;
    int32_t Hull = 0, MaxHull = 0, Shield = 0, MaxShield = 0;
    int32_t DestinationSystemId = 0, TransitTicks = 0, TransitTotalTicks = 0;
    int32_t BattleId = 0, TargetShipId = 0, CooldownTicks = 0;
    int32_t EscortTargetShipId = 0;
    EPaxCampaignTactic Tactic = EPaxCampaignTactic::Hold;
    bool bRetreating = false;
    bool bManualBattleMove = false;
    int32_t RetreatTicks = 0;
    int32_t BattleX = 0, BattleY = 0, MoveTargetX = 0, MoveTargetY = 0;
    // System-local centimetres. Planet orders remain attached after arrival.
    int32_t LocalX = 0, LocalY = 0, NavigationTargetX = 0, NavigationTargetY = 0;
    int32_t NavigationPlanetId = 0, AttackTargetShipId = 0;
    EPaxCampaignOrderKind OrderKind = EPaxCampaignOrderKind::None;
    bool bNavigationArrived = false;
    bool bSiegeOrder = false;
    uint64_t PlanetFireReadyTick = 0;
    uint64_t PlanetLandingCompleteTick = 0;
    uint64_t DisabledUntilTick = 0, ShieldOfflineUntilTick = 0, DotUntilTick = 0, LastCombatRound = 0;
    int32_t DotDamage = 0, ShieldImmunityHitsUsed = 0, DefensePlanetId = 0, FormationOffsetX = 0, FormationOffsetY = 0;
    int32_t Crew = 100, Morale = 100, Ammo = 100, Fuel = 100, MaxFuel = 100;
    bool bCloaked = false;
    int64_t SupplyFuelWork = 0, SupplyAmmoWork = 0;
    int32_t ShieldAdaptationPercent = 0; // learned during current battle, bounded by installed shield research
    bool bAutoExplore = false; // Persistent standing order, executed deterministically in AdvanceOneTick.
    int32_t AutoExploreTargetSystemId = 0; // Reserved unexplored destination while travelling or waiting.
};
enum class EPaxCampaignRelation : int32_t { War, Contact, Trade, Alliance, Federation };
/** Last recorded relation change; stored in saves from format 20. */
enum class EPaxCampaignDiplomacyReason : int32_t
{
    None = 0, ContactAccepted, TradeAccepted, AllianceAccepted, FederationAccepted,
    ContactDeclined, TradeDeclined, AllianceDeclined, FederationDeclined,
    Gift, TradeDeal, TechShare, WarDeclared, OfferAccepted
};
struct FPaxCampaignRelation
{
    int32_t EmpireA = 0, EmpireB = 1;
    EPaxCampaignRelation Level = EPaxCampaignRelation::War;
    int32_t PendingFromEmpireId = -1, PendingLevel = 0;
    uint64_t OfferExpiresTick = 0;
    int32_t Value = 20; // Relation value 0..100, starts at DiplomacyStartValue.
    int32_t LastDelta = 0;
    EPaxCampaignDiplomacyReason LastReason = EPaxCampaignDiplomacyReason::None;
    uint64_t LastChangeTick = 0;
};
struct FPaxFleetRouteWaypoint { int32_t SystemId = 0; };
struct FPaxFleetRoute
{
    std::vector<FPaxFleetRouteWaypoint> Waypoints; // Empty means no route.
    int32_t NextWaypointIndex = 0;
    int32_t LastRallySystemId = 0;
    bool bLegInProgress = false;
    EPaxFleetRouteStopReason StopReason = EPaxFleetRouteStopReason::None;
};
struct FPaxCampaignFleet
{
    int32_t Number = 0, OwnerEmpireId = 0;
    std::vector<int32_t> ShipIds;
    EPaxCampaignTactic Tactic = EPaxCampaignTactic::Hold;
    int32_t DefensePlanetId = 0;
    FPaxFleetRoute Route;
};
struct FPaxCampaignBattle
{
    int32_t Id = 0, SystemId = 0;
    bool bActive = true;
    int32_t WinnerEmpireId = -1;
    uint64_t StartedTick = 0;
    std::vector<int32_t> ShipIds;
};
enum class EPaxCampaignBattleEndReason : int32_t
{
    Unrecorded = 0, Destruction, MutualDestruction, Retreat, Diplomacy, Capture, Timeout
};
struct FPaxCampaignShotRecord
{
    uint64_t Sequence = 0, FireTick = 0;
    int32_t BattleId = 0, SourceShipId = 0, SourceEmpireId = -1, TargetShipId = 0, TargetEmpireId = -1;
    int32_t WeaponModuleId = 0, SlotIndex = 0, SalvoIndex = 0;
    int32_t SourceX = 0, SourceY = 0, TargetX = 0, TargetY = 0; // Snapshot of actual battle coordinates.
    bool bHit = false, bIntercepted = false, bCritical = false;
    int32_t ShieldDamage = 0, HullDamage = 0; // Actual capped damage, never nominal output.
};
struct FPaxCampaignBattleParticipantReport
{
    int32_t ShipId = 0, OwnerEmpireId = -1, DesignId = 0, DesignRevision = 0, HullId = 0;
    int32_t HullAtStart = 0, ShieldAtStart = 0, HullAtEnd = 0, ShieldAtEnd = 0;
    bool bDestroyed = false, bRetreated = false, bCaptured = false;
    // Per-ship 0.7.0 readability record. Filled from the same authoritative
    // shots as the side totals, never from presentation estimates.
    uint64_t Shots = 0, Hits = 0, Misses = 0, Intercepted = 0, CriticalHits = 0;
    uint64_t ShieldDamageDealt = 0, HullDamageDealt = 0, DamageTaken = 0;
    int32_t Kills = 0;
    // Compact, presentation-only combat telemetry. These values are frozen
    // with the report and never feed hit, damage, morale or economy rules.
    int32_t MoraleAtStart = 0, CrewAtStart = 0, AmmoAtStart = 0, ShieldAdaptationAtStart = 0;
    int32_t MoraleAtEnd = 0, CrewAtEnd = 0, AmmoAtEnd = 0, ShieldAdaptationAtEnd = 0;
    uint64_t ShieldOfflineEvents = 0, DotDamageTaken = 0;
};
struct FPaxCampaignBattleSideReport
{
    int32_t EmpireId = -1, JoinedShips = 0, SurvivingShips = 0, DestroyedShips = 0, RetreatedShips = 0, CapturedShips = 0;
    // Hits, misses and interceptions are disjoint; retreat survivors remain in SurvivingShips.
    uint64_t Shots = 0, Hits = 0, Misses = 0, Intercepted = 0, CriticalHits = 0;
    uint64_t ShieldDamage = 0, HullDamage = 0, UnattributedDamageTaken = 0;
};
struct FPaxCampaignBattleReport
{
    int32_t BattleId = 0, SystemId = 0, WinnerEmpireId = -1;
    uint64_t StartedTick = 0, EndedTick = 0;
    EPaxCampaignBattleEndReason EndReason = EPaxCampaignBattleEndReason::Unrecorded;
    std::vector<FPaxCampaignBattleParticipantReport> Participants;
    std::vector<FPaxCampaignBattleSideReport> Sides;
    bool bParticipantsTruncated = false;
    bool bStatisticsTruncated = false; // Explicit overflow guard; ordinary ring eviction never truncates totals.
};
/** Read-only aggregate over one report, optionally restricted to one side. */
struct FPaxCampaignCombatTelemetry
{
    int32_t Ships = 0;
    int32_t MoraleAtStart = 0, MoraleAtEnd = 0;
    int32_t CrewAtStart = 0, CrewAtEnd = 0;
    int32_t AmmoAtStart = 0, AmmoAtEnd = 0;
    int32_t MaxShieldAdaptationPercent = 0;
    int32_t ShieldAdaptedShips = 0, ShieldOfflineShips = 0, DotShips = 0, EmptyAmmoShips = 0;
    uint64_t ShieldOfflineEvents = 0, DotDamage = 0;
};
struct FPaxCampaignWeaponSlotProfile
{
    int32_t WeaponModuleId = 0, SlotIndex = 0;
    std::string Family;
    int32_t DamagePerSalvo = 0, BaseSalvos = 0, Range = 0, CooldownTicks = 0;
};
struct FPaxCampaignWeaponProfile
{
    int32_t WeaponCount = 0, BaseSalvoCount = 0, NominalSharedCooldownTicks = 0, MinimumRange = 0, MaximumRange = 0;
    std::vector<FPaxCampaignWeaponSlotProfile> Weapons;
};
struct FPaxCampaignCombatEstimate
{
    int32_t RoundsToKill = 0;
    int32_t HitChancePercent = 0;
    int32_t ShieldDamagePerRound = 0, HullDamagePerRound = 0;
    int32_t TargetShield = 0, TargetHull = 0;
};
struct FPaxCampaignEvent
{
    uint64_t Sequence = 0, Tick = 0;
    EPaxCampaignEventKind Kind = EPaxCampaignEventKind::ResearchCompleted;
    int32_t EmpireId = -1, EntityId = 0, SystemId = 0;
    int32_t PlanetId = 0, JobId = 0; // Optional real completion context; EntityId keeps its original meaning.
};
enum class EPaxSalvageChoice : int32_t { None, Materials, Research };
struct FPaxCampaignSalvageSite
{
    int32_t SystemId = 0;
    int32_t ClaimedByEmpireId = -1;
    EPaxSalvageChoice Choice = EPaxSalvageChoice::None;
    uint64_t ClaimedTick = 0;
    uint8_t DiscoveredEmpiresMask = 0;
};
enum class EPaxDiscoveryChoice : int32_t { None, SensorData, Materials };
/** One hidden sensor contact that becomes a one-time decision after a ship uncovers it. */
struct FPaxCampaignDiscoverySite
{
    int32_t SystemId = 0;
    int32_t ResolvedByEmpireId = -1;
    EPaxDiscoveryChoice Choice = EPaxDiscoveryChoice::None;
    uint64_t ResolvedTick = 0;
    uint8_t DiscoveredEmpiresMask = 0;
};
enum class EPaxFrontierSectorState : int32_t { Pending, Open, Active, Resolved };
enum class EPaxFrontierSectorChoice : int32_t { None, Evacuate, TradeRoute, DefendGate };
/** One short frontier campaign whose outcome is decided by a real player order. */
struct FPaxFrontierSector
{
    int32_t SystemId = 0, ColonyPlanetId = 0, HomeSystemId = 0;
    EPaxFrontierSectorState State = EPaxFrontierSectorState::Pending;
    EPaxFrontierSectorChoice Choice = EPaxFrontierSectorChoice::None;
    uint64_t OpenedTick = 0, DeadlineTick = 0, ResolvedTick = 0;
    int32_t CivilianPopulation = 0, ConvoyShipId = 0, RaiderShipId = 0;
    int32_t ResultStars = 0;
    bool bSuccess = false;
};
struct FPaxCampaignDecisionEffect
{
    int32_t Energy = 0, Alloys = 0, Influence = 0;
    int32_t Relation = 0, Population = 0, Unrest = 0, RepairHull = 0, BuildTicks = 0;
    bool IsZero() const
    {
        return Energy == 0 && Alloys == 0 && Influence == 0 && Relation == 0 && Population == 0
            && Unrest == 0 && RepairHull == 0 && BuildTicks == 0;
    }
    bool operator==(const FPaxCampaignDecisionEffect& Other) const
    {
        return Energy == Other.Energy && Alloys == Other.Alloys && Influence == Other.Influence
            && Relation == Other.Relation && Population == Other.Population && Unrest == Other.Unrest
            && RepairHull == Other.RepairHull && BuildTicks == Other.BuildTicks;
    }
    bool operator!=(const FPaxCampaignDecisionEffect& Other) const { return !(*this == Other); }
};
struct FPaxCampaignDecisionRepair
{
    int32_t ShipId = 0, Amount = 0;
};
struct FPaxCampaignDecisionJobStep
{
    int32_t JobId = 0, Ticks = 0;
};
/** One computed resolution: both the preview and the applied answer use this exact result. */
struct FPaxCampaignDecisionPlan
{
    FPaxCampaignDecisionEffect Effect;
    int32_t HomePlanetId = 0;
    bool bRelationUpdate = false;
    int32_t RelationValueAfter = 0;
    std::vector<FPaxCampaignDecisionRepair> Repairs;
    std::vector<FPaxCampaignDecisionJobStep> JobSteps;
};
struct FPaxCampaignDecisionOption
{
    int32_t Id = 0; // 1..3 within one event.
    std::string Label, Hint;
    FPaxCampaignDecisionEffect Effect;
};
/** Static deterministic definition of one decision event. Never stored in saves. */
struct FPaxCampaignDecisionEventDefinition
{
    int32_t Id = 0; // 1..12; also the emission order of one campaign.
    std::string Title, Narrative;
    std::vector<FPaxCampaignDecisionOption> Options;
};
/** One appeared event of the current campaign; options are applied exactly once. */
struct FPaxCampaignDecisionEvent
{
    int32_t EventId = 0;
    uint64_t AppearedTick = 0;
    int32_t ChosenOption = 0; // 0 while open, otherwise 1..3.
    uint64_t ChosenTick = 0;
};
enum class EPaxFreePortState : int32_t { Hidden, Offered, Contracted, Contested, Blockaded, Closed };
enum class EPaxFreePortChoice : int32_t { None, Contract, Escort, Blockade };
/** One neutral harbor and the player's visible trade corridor to it. */
struct FPaxCampaignFreePort
{
    int32_t SystemId = 0, PortPlanetId = 0, HomeSystemId = 0;
    EPaxFreePortState State = EPaxFreePortState::Hidden;
    uint64_t ContactTick = 0, OfferExpiresTick = 0, ContractEndsTick = 0;
    uint64_t NextDeliveryTick = 0, NextVolumeTick = 0, NextRaidTick = 0, RaidDeadlineTick = 0;
    int32_t ContractLevel = 0, TradeVolume = 0, Reputation = 0;
    int32_t EscortShipId = 0, RaiderShipId = 0;
    int32_t Deliveries = 0, RaidsRepelled = 0;
};
struct FPaxCampaignState
{
    bool bActive = false;
    FPaxCampaignSetup Setup;
    int32_t PlayerEmpireId = 0;
    uint64_t Tick = 0, NextEventSequence = 1;
    int32_t NextDesignId = 1, NextJobId = 1, NextShipId = 1, NextBattleId = 1;
    std::vector<FPaxCampaignSystem> Systems;
    std::vector<FPaxCampaignEmpire> Empires;
    std::vector<FPaxCampaignPlanet> Planets;
    std::vector<FPaxCampaignDesign> Designs; // immutable entries, same ID with increasing revision
    std::vector<FPaxCampaignJob> Jobs;
    std::vector<FPaxCampaignShip> Ships; // destroyed ships retained at Hull=0 for stable references
    std::vector<FPaxCampaignBattle> Battles;
    std::vector<FPaxCampaignEvent> Events; // bounded newest 256, sequence never resets within a game
    std::vector<FPaxCampaignFleet> Fleets;
    std::vector<FPaxCampaignRelation> Relations;
    std::string CatalogHash;
    int32_t SimulationRulesVersion = 1; // Persisted in the domain header, never inferred from current build.
    std::string PhysicalWorldHash;
    uint64_t NextCombatShotSequence = 1;
    uint32_t CombatShotWriteIndex = 0;
    // Physical storage is a bounded ring; Sequence, not vector position, is the presentation cursor.
    std::vector<FPaxCampaignShotRecord> CombatShotJournal;
    std::vector<FPaxCampaignBattleReport> BattleReports;
    std::vector<FPaxCampaignBattleReport> ActiveBattleReports; // Saved in-progress aggregates, not completed UI reports.
    std::vector<FPaxCampaignSalvageSite> SalvageSites;
    std::vector<FPaxCampaignDiscoverySite> DiscoverySites;
    std::vector<FPaxFrontierSector> FrontierSectors; // Bounded short-campaign site list (0 or 1).
    std::vector<FPaxCampaignFreePort> FreePorts; // Bounded neutral harbor / trade corridor (0 or 1).
    int32_t GoalWarningLevel = 0; // Highest player goal warning already emitted: 0 none, 1 at 75 %, 2 at 90 %.
    std::vector<FPaxCampaignDecisionEvent> DecisionEvents; // Bounded to MaxDecisionEvents, in emission order.
    uint64_t NextDecisionEventTick = 0; // Deterministic schedule cursor of the decision events.
};

// Presentation and measurement counters for diplomacy commands of one empire.
// Not serialized and not part of StateHash: saves and simulations never depend on them.
struct FPaxCampaignDiplomacyUsage
{
    int32_t Actions = 0;    // Executed diplomacy abilities (offers, accept, gift, trade, war).
    int32_t Offers = 0;     // 8009..8012 offered (accepted or declined).
    int32_t Treaties = 0;   // Offers that became a treaty (AI accepted, or own offer accepted).
    int32_t Accepted = 0;   // 8013 own accept of a foreign offer.
    int32_t Gifts = 0;      // 8021.
    int32_t Deals = 0;      // 8016 resource trade.
    int32_t Wars = 0;       // 8014 war declarations.
};

class PAXSIM_API FPaxCampaign
{
public:
    static constexpr int32_t TickRateHz = 10;
    static constexpr double TickSeconds = 1.0 / TickRateHz;
    static constexpr uint64_t MaxBattleDurationTicks = 300ull * TickRateHz; // 300 simulated seconds.
    static_assert(TickRateHz == 10, "Spec: strategy simulation runs at 10 Hz.");
    static_assert(MaxBattleDurationTicks == 3000ull, "Spec: combat ends within 300 simulated seconds.");
    static constexpr uint64_t PlanetLandingDurationTicks = 50; // 5 simulated seconds at 10 Hz.
    static constexpr int32_t EconomyPeriodTicks = 50; // 5 simulated seconds at 10 Hz.
    static constexpr int32_t MaxCommandShips = 64;
    static constexpr int32_t FormatVersion = 3;
    static constexpr int32_t RulesVersion = 1;
    static constexpr int32_t PhysicalFormatVersion = 4;
    static constexpr int32_t PhysicalRulesVersion = 2;
    static constexpr int32_t CombatFeedbackFormatVersion = 5;
    static constexpr int32_t ResearchPacingFormatVersion = 6;
    static constexpr int32_t SalvageFormatVersion = 7;
    static constexpr int32_t FleetRoutingFormatVersion = 8;
    static constexpr int32_t FreeTravelFormatVersion = 9;
    static constexpr int32_t RangeTacticsFormatVersion = 10;
    static constexpr int32_t EscortFormatVersion = 11;
    static constexpr int32_t CombatBalanceFormatVersion = 12;
    static constexpr int32_t FrontierSectorFormatVersion = 13;
    static constexpr int32_t FreePortFormatVersion = 14;
    static constexpr int32_t IntelligenceFormatVersion = 15;
    static constexpr int32_t CombatTelemetryFormatVersion = 16; // Report telemetry fields, with or without Fog of War.
    static constexpr int32_t ResearchGoalFormatVersion = 17; // Persistent single research goal; old saves keep goal 0.
    static constexpr int32_t ResearchQueueFormatVersion = 18; // Ordered research goal queue.
    static constexpr int32_t CampaignGoalFormatVersion = 19; // Campaign goal, AI difficulty and goal warning level.
    static constexpr int32_t DiplomacyFormatVersion = 20; // Relation value, last delta, reason and change tick.
    static constexpr int32_t DecisionEventsFormatVersion = 21; // Deterministic decision events and their schedule cursor.
    static constexpr int32_t ColonyManagementFormatVersion = 22; // Building queue, paid job costs and colony auto-build.
    static constexpr int32_t DiscoveryFormatVersion = 23; // Sensor-uncovered discovery sites and their one-time decisions.
    static constexpr int32_t StandingOrdersFormatVersion = 24; // Persistent standing fleet orders and automatic exploration.
    static constexpr int32_t AutoBuildFocusFormatVersion = 25; // Per-colony auto-build focus in the colony management profile.
    static constexpr int32_t DiplomacyStartValue = 20;
    static constexpr int32_t DiplomacyMaxValue = 100;
    static constexpr int32_t DiplomacyContactThreshold = 20;
    static constexpr int32_t DiplomacyTradeThreshold = 35;
    static constexpr int32_t DiplomacyAllianceThreshold = 55;
    static constexpr int32_t DiplomacyFederationThreshold = 75;
    static constexpr int32_t DiplomacyContactDelta = 8;
    static constexpr int32_t DiplomacyTradeDelta = 12;
    static constexpr int32_t DiplomacyAllianceDelta = 15;
    static constexpr int32_t DiplomacyFederationDelta = 18;
    static constexpr int32_t DiplomacyGiftDelta = 12;
    static constexpr int32_t DiplomacyDealDelta = 2; // Resource trade and technology sharing.
    static constexpr int32_t DiplomacyDeclineDelta = -4;
    static constexpr int32_t DiplomacyWarDelta = -30;
    static constexpr int32_t GoalResearchTechs = 48;
    static constexpr int32_t GoalEconomyResources = 4000;
    static constexpr int32_t MaxResearchGoalQueue = 16;
    static constexpr int32_t MaxBuildingQueue = 8;
    static constexpr uint32_t MaxDecisionEvents = 12;
    static constexpr uint64_t DecisionEventFirstTick = 300; // 30 simulated seconds at 10 Hz.
    static constexpr uint64_t DecisionEventFirstTickSpread = 200;
    static constexpr uint64_t DecisionEventRepeatLockTicks = 20;
    static constexpr uint64_t DecisionEventMinGapTicks = 1200;
    static constexpr uint64_t DecisionEventGapSpreadTicks = 800;
    static constexpr uint32_t MaxFreePorts = 1;
    static constexpr uint64_t FreePortContactTick = 800; // 80 simulated seconds at 10 Hz.
    static constexpr uint64_t FreePortOfferDurationTicks = 4000;
    static constexpr uint64_t FreePortContractDurationTicks = 6000;
    static constexpr uint64_t FreePortDeliveryPeriodTicks = 600;
    static constexpr uint64_t FreePortVolumePeriodTicks = 200;
    static constexpr uint64_t FreePortRaidDelayTicks = 1200;
    static constexpr uint64_t FreePortRaidDeadlineTicks = 450;
    static constexpr int32_t FreePortContractInfluenceCost = 20;
    static constexpr int32_t FreePortBlockadeInfluenceGain = 25;
    static constexpr int32_t FreePortContractReputationGain = 5;
    static constexpr int32_t FreePortRaidReputationGain = 15;
    static constexpr int32_t FreePortRaidReputationLoss = 15;
    static constexpr int32_t FreePortMaxTradeVolume = 100;
    static constexpr int32_t FreePortMaxReputation = 100;
    static constexpr uint32_t MaxFrontierSectors = 1;
    static constexpr uint64_t FrontierSectorOpeningTick = 1500; // 150 simulated seconds at 10 Hz.
    static constexpr uint64_t FrontierSectorDurationTicks = 4500;
    static constexpr FPaxCampaignStock FrontierEvacuationReward{0, 0, 30, 0};
    static constexpr FPaxCampaignStock FrontierTradeReward{120, 80, 20, 0};
    static constexpr FPaxCampaignStock FrontierDefenseReward{80, 60, 40, 0};
    static constexpr int32_t FrontierFailureInfluenceLoss = 10;
    static constexpr int32_t EscortFollowDistance = 800;
    static constexpr int32_t EscortCoverageDistance = 1200;
    static constexpr int32_t MaxFleetRouteWaypoints = 8;
    static constexpr uint32_t MaxSalvageSites = 2;
    static constexpr uint32_t SalvageResearchDurationTicks = 1800; // Three simulated minutes at 10 Hz.
    static constexpr int64_t SalvageResearchRateBonus = 2000; // Hundredths of FP per simulated minute.
    static constexpr FPaxCampaignStock SalvageMaterialsReward{100,70,20,0};
    static constexpr uint32_t MaxDiscoverySites = 2;
    static constexpr FPaxCampaignStock DiscoveryMaterialsReward{80,60,15,0};
    static constexpr uint32_t MaxCombatShotRecords = 512;
    static constexpr uint32_t MaxBattleReports = 16;
    static constexpr uint32_t MaxBattleReportParticipants = 4096;
    static constexpr uint32_t MaxSerializedBytes = 2*1024*1024;
    const FPaxCampaignState& GetState() const { return State; }
    // Presentation-only orbital time-lapse. Never serialized, never part of StateHash.
    // Axial spin and the astronomical calendar intentionally remain on real campaign time.
    void SetPresentationOrbitScale(double Scale);
    double GetPresentationOrbitScale() const { return PresentationOrbitScale; }
    // Perspective of a participating empire. Derived from living ships and inhabited colonies.
    // With a campaign goal, the first empire to reach the shared goal wins; higher progress
    // breaks a same-tick tie, and the lower empire id (the player) breaks a full tie.
    EPaxCampaignOutcome GetOutcome(int32_t EmpireId) const;
    // Why the campaign ended for this empire: elimination first, then the reached campaign goal.
    EPaxCampaignOutcomeReason GetOutcomeReason(int32_t EmpireId) const;
    // Supremacy needs a majority of all systems; research needs 48 technologies (about 65 minutes); economy needs 4000 stored resources.
    FPaxCampaignGoalProgress EvaluateGoalProgress(int32_t EmpireId, EPaxCampaignGoal Goal) const;
    FPaxCampaignGoalProgress GetGoalProgress(int32_t EmpireId) const;
    /** Target planet for a goal colony ship in an owned system: a reachable neutral planet in an
        unowned system first, then a neutral planet in another owned system. Returns 0 when the ship is
        not an idle colony ship in an owned system or no candidate exists; the caller then falls back
        to the normal colonization rules, which include a second planet in the ship's own system. */
    int32_t ChooseGoalColonyTarget(int32_t EmpireId, int32_t ShipId) const;
    int32_t GetGoalWarningLevel() const { return State.GoalWarningLevel; }
    // Authoritative AI level from the campaign setup. An AI-run player empire uses the neutral level 1.
    int32_t GetAiDifficultyFor(int32_t EmpireId) const
    {
        if (EmpireId == State.PlayerEmpireId) { return 1; }
        return State.Setup.AiDifficulty < 0 ? 0 : State.Setup.AiDifficulty > 2 ? 2 : State.Setup.AiDifficulty;
    }
    // Measurement-only tall bot. Gameplay never sets Setup.bGoalMeasurementBot; the balance
    // harness sets it so an AI-run player empire can pursue research or economy without raiding.
    bool IsGoalMeasurementBot(int32_t EmpireId) const
    {
        if (!State.Setup.bGoalMeasurementBot || !State.Setup.bExpandedCatalog || EmpireId != State.PlayerEmpireId) { return false; }
        const auto* Empire = FindEmpire(EmpireId);
        if (!Empire || !Empire->bAI) { return false; }
        const auto Goal = static_cast<EPaxCampaignGoal>(State.Setup.CampaignGoal);
        return Goal == EPaxCampaignGoal::Research || Goal == EPaxCampaignGoal::Economy;
    }
    FPaxCampaignResult NewGame(const FPaxCampaignSetup& Setup);
    // Gameplay authorities call this after decoding an older save.
    FPaxCampaignResult EnableFreeTravel();
    FPaxCampaignResult EnableRangeTactics();
    FPaxCampaignResult EnableEscort(double SimulatedRemainderSeconds=0.0);
    FPaxCampaignResult CanEscortShip(int32_t EmpireId,int32_t ShipId,int32_t TargetShipId,int32_t ExpectedBattleId) const;
    FPaxCampaignResult DoEscortShip(int32_t EmpireId,int32_t ShipId,int32_t TargetShipId,int32_t ExpectedBattleId);
    bool IsEscortAssignmentValid(const FPaxCampaignShip& Escort,const FPaxCampaignShip& Target) const;
    int32_t GetEscortProtectionPercent(const FPaxCampaignShip& Escort,const FPaxCampaignShip& Target) const;
    FPaxCampaignResult CanCommand(const FPaxCampaignCommand& Command) const;
    // Estimates jumps for Move, Navigate, Attack and SiegePlanet. On rejection only Result is populated.
    FPaxCampaignTravelPreview PreviewTravel(const FPaxCampaignCommand& Command) const;
    /** Sequential preview of the complete fleet route under the same admission as the real command. */
    FPaxCampaignFleetRoutePreview PreviewFleetRoute(int32_t EmpireId, int32_t FleetNumber,
        const std::vector<int32_t>& WaypointSystemIds) const;
    FPaxCampaignResult ApplyCommand(const FPaxCampaignCommand& Command);
    FPaxCampaignResult SetEmpireAI(int32_t EmpireId, bool bEnabled);
    // Documented difficulty factors of the rival AI for level 0 (recruit), 1 (officer) and 2 (admiral).
    static int32_t AiScoutStartTickFor(int32_t Value) { return Value <= 0 ? 3000 : Value >= 2 ? 750 : 1500; }
    static bool AiTreatsEqualStrengthAsReady(int32_t Value) { return Value >= 2; }
    static int32_t AiAttackMarginFor(int32_t Value) { return Value <= 0 ? 1 : 0; }
    static int32_t AiDesiredWarshipsFor(int32_t Value, int32_t TargetStrength)
    {
        if (Value <= 0) { return TargetStrength < 1 ? 1 : TargetStrength; }
        if (Value >= 2) { return TargetStrength + 2 < 3 ? 3 : TargetStrength + 2; }
        return TargetStrength + 1 < 2 ? 2 : TargetStrength + 1;
    }
    /** Ticks between goal building investments of the goal-driven rival AI: 0 recruit, 1 officer, 2 admiral. */
    static int32_t AiGoalInvestmentIntervalFor(int32_t Value) { return Value <= 0 ? 900 : Value >= 2 ? 450 : 600; }
    /** Goal tempo of the rival in percent (research and resource income) while a goal is active: 0 recruit 80, 1 officer 100, 2 admiral 120. */
    static int32_t AiGoalTempoPercentFor(int32_t Value) { return Value <= 0 ? 80 : Value >= 2 ? 120 : 100; }
    /** Ticks between gift decisions of the goal rival: 0 recruit 1200, 1 officer 600, 2 admiral 240. */
    static int32_t AiGoalGiftIntervalFor(int32_t Value) { return Value <= 0 ? 1200 : Value >= 2 ? 240 : 600; }
    /** True when a periodic AI decision with the given interval is due on this AI tick (the AI runs every EconomyPeriodTicks). */
    static bool IsAiDecisionTick(uint64_t Tick, int32_t Interval)
    { return Interval > 0 && Tick % static_cast<uint64_t>(Interval) < static_cast<uint64_t>(EconomyPeriodTicks); }
    /** Fixed diplomacy rules: minimum relation value and acceptance delta per treaty level. */
    static int32_t DiplomacyThresholdFor(EPaxCampaignRelation Level)
    {
        switch (Level)
        {
        case EPaxCampaignRelation::Contact: return DiplomacyContactThreshold;
        case EPaxCampaignRelation::Trade: return DiplomacyTradeThreshold;
        case EPaxCampaignRelation::Alliance: return DiplomacyAllianceThreshold;
        case EPaxCampaignRelation::Federation: return DiplomacyFederationThreshold;
        default: return 0;
        }
    }
    static int32_t DiplomacyAcceptDeltaFor(EPaxCampaignRelation Level)
    {
        switch (Level)
        {
        case EPaxCampaignRelation::Contact: return DiplomacyContactDelta;
        case EPaxCampaignRelation::Trade: return DiplomacyTradeDelta;
        case EPaxCampaignRelation::Alliance: return DiplomacyAllianceDelta;
        case EPaxCampaignRelation::Federation: return DiplomacyFederationDelta;
        default: return 0;
        }
    }
    const FPaxCampaignEmpire* FindEmpire(int32_t Id) const;
    const FPaxCampaignPlanet* FindPlanet(int32_t Id) const;
    const FPaxCampaignDesign* FindDesign(int32_t Id, int32_t Revision = 0) const;
    const FPaxCampaignHullDefinition* GetHullDefinition(int32_t Id) const
    { return FPaxCampaignCatalog::Hull(Id, State.Setup.CombatBalanceVersion); }
    const FPaxCampaignModuleDefinition* GetModuleDefinition(int32_t Id) const
    { return FPaxCampaignCatalog::Module(Id, State.Setup.CombatBalanceVersion); }
    const FPaxCampaignShip* FindShip(int32_t Id) const;
    const FPaxCampaignBattle* FindBattle(int32_t Id) const;
    const std::vector<FPaxCampaignShotRecord>& GetCombatShotJournal() const;
    uint64_t GetLastCombatShotSequence() const;
    const FPaxCampaignBattleReport* GetBattleReport(int32_t BattleId) const;
    const std::vector<FPaxCampaignBattleReport>& GetBattleReports() const;
    FPaxCampaignCombatTelemetry GetCombatTelemetry(const FPaxCampaignBattleReport& Report, int32_t EmpireId = -1) const;
    // Nominal installed combat weapons only; no target-dependent DPS or promised hit chance.
    FPaxCampaignWeaponProfile GetDesignWeaponProfile(const FPaxCampaignDesign& Design) const;
    /** Balance-layer TTK estimate for the design comparison; no RNG and no state mutation. */
    FPaxCampaignCombatEstimate EstimateDesignCombat(const FPaxCampaignDesign& Attacker, const FPaxCampaignDesign& Target) const;
    bool HasTech(int32_t EmpireId, int32_t TechId) const;
    // PlanetId -1: research only; 0: all empire buildings; >0: planet/orbit and its system buildings.
    std::vector<FPaxResearchStatValue> GetEffectiveStats(int32_t EmpireId, int32_t PlanetId = 0) const;
    int64_t GetEffectiveStat(int32_t EmpireId, const std::string& Key, int32_t PlanetId = 0) const;
    int64_t GetResearchRateFPPerMinute(int32_t EmpireId) const; // hundredths of FP per simulated minute
    std::vector<FPaxCampaignSalvageSite> GetVisibleSalvageSites(int32_t EmpireId) const;
    // Unresolved signals plus sites this empire already uncovered or resolved itself.
    std::vector<FPaxCampaignDiscoverySite> GetVisibleDiscoverySites(int32_t EmpireId) const;
    uint32_t GetSalvageResearchTicksRemaining(int32_t EmpireId) const;
    int64_t GetResearchWork(int32_t EmpireId, int32_t TechId) const; // 24000 work = 1 FP
    int64_t GetResearchEtaTicks(int32_t EmpireId) const;
    int64_t EstimateResearchTicks(int32_t EmpireId, int32_t TechId) const;
    int32_t GetResearchCostFP(int32_t EmpireId, int32_t TechId) const;
    bool IsResearchPaused(int32_t EmpireId) const;
    FPaxCampaignResult CanResearchControl(const FPaxCampaignCommand& Command) const;
    FPaxCampaignResult DoResearchControl(const FPaxCampaignCommand& Command);
    	const FPaxCampaignFleet* GetFleet(int32_t EmpireId, int32_t Number) const;
	/** Border posture of an AI empire derived from its real ships, colonies and hostility. */
	    FPaxAiBorderReport GetAiBorderReport(int32_t EmpireId) const;
    /** Current short frontier campaign. Empty/default when the profile is off. */
    FPaxFrontierSector GetFrontierSector() const;
    /** Current neutral harbor and trade corridor. Empty/default when the profile is off. */
    FPaxCampaignFreePort GetFreePort() const;
    /** Twelve fixed decision events with 2-3 options each. Never depends on wall time. */
    static const std::vector<FPaxCampaignDecisionEventDefinition>& DecisionEventDefinitions();
    static int32_t FirstDecisionEventTickFor(int32_t Seed);
    static uint64_t DecisionEventGapFor(int32_t Seed, int32_t EventId);
    const FPaxCampaignDecisionEvent* FindDecisionEvent(int32_t EventId) const;
    const FPaxCampaignDecisionEvent* FindOpenDecisionEvent() const;
    const FPaxCampaignDecisionEventDefinition* GetDecisionEventDefinition(int32_t EventId) const;
    /** Actual effect of one option on the current state, including every clamp. */
    FPaxCampaignDecisionEffect PreviewDecisionOption(int32_t EventId, int32_t OptionId) const;
    /** The single effect calculation: clamps, relation, home planet, ship repairs and job steps. */
    FPaxCampaignDecisionPlan BuildDecisionPlan(int32_t EmpireId, const FPaxCampaignDecisionEffect& Nominal) const;
    static std::string FormatDecisionEffect(const FPaxCampaignDecisionEffect& Effect);
    FPaxCampaignResult CanFleetCommand(const FPaxCampaignCommand& Command) const;
    FPaxCampaignResult DoFleetCommand(const FPaxCampaignCommand& Command);
    EPaxCampaignRelation GetRelation(int32_t EmpireA, int32_t EmpireB) const;
    /** Stored relation entry of a pair; nullptr when no entry exists yet. */
    const FPaxCampaignRelation* FindRelation(int32_t EmpireA, int32_t EmpireB) const;
    /** Relation value 0..100. The same empire counts as 100, a missing entry as the start value. */
    int32_t GetRelationValue(int32_t EmpireA, int32_t EmpireB) const;
    /** Diplomacy command counters of one empire for this session (never serialized). */
    FPaxCampaignDiplomacyUsage GetDiplomacyUsage(int32_t EmpireId) const;
    bool IsHostile(int32_t EmpireA, int32_t EmpireB) const;
    FPaxCampaignResult CanAbility(const FPaxCampaignCommand& Command) const;
    FPaxCampaignResult DoAbility(const FPaxCampaignCommand& Command);
    void InvalidateDerivedStats();
    int32_t GetDesignModuleSlots(const FPaxCampaignDesign& Design) const;
    int32_t GetDesignHull(const FPaxCampaignDesign& Design) const;
    int32_t GetDesignShield(const FPaxCampaignDesign& Design) const;
    bool HasShipyard(int32_t EmpireId, int32_t PlanetId) const;
    FPaxCampaignStock GetBuildingCost(int32_t EmpireId, int32_t PlanetId, int32_t BuildingId) const;
    FPaxCampaignStock DesignCost(const FPaxCampaignDesign& Design) const;
    int32_t DesignPowerDraw(const FPaxCampaignDesign& Design) const;
    int32_t CommandBonusPercent(int32_t EmpireId, int32_t BattleId) const; // at most 10%, nonstacking
    // Layout helpers are shared by simulation, click projection and presentation.
    // TickFraction is clamped to [0,1]; coordinates are relative to the system centre.
    FPaxCampaignPoint GetPlanetLocalPosition(int32_t PlanetId, double TickFraction = 0.0) const;
    bool HasPhysicalSystem(int32_t SystemId) const;
    const FPaxCampaignSystem* FindSystem(int32_t SystemId) const;
    FPaxPhysicalVector GetPlanetPhysicalPositionAU(int32_t PlanetId,double TickFraction=0.0) const;
    // Presentation-only revolution window. The physical authority above stays exact;
    // this bounded mapping keeps every displayed orbit readable at 1x, 30x and 120x.
    static constexpr double PresentationMaxOrbitSeconds = 180.0;
    static double PresentationOrbitPeriodDays(double PhysicalPeriodDays,double DaysPerSecond);
    double GetPresentationOrbitDaysPerSecond() const;
    FPaxPhysicalVector GetPlanetPresentationPositionAU(int32_t PlanetId,double TickFraction=0.0) const;
    FPaxPhysicalVector NavigationToPhysicalAU(int32_t SystemId,const FPaxPhysicalVector& Position) const;
    FPaxPhysicalVector PhysicalAUToNavigation(int32_t SystemId,const FPaxPhysicalVector& Position) const;
    double GetPlanetRadiusNavigation(int32_t PlanetId) const;
    double GetStarRadiusNavigation(int32_t SystemId) const;
    double GetPlanetSpinRadians(int32_t PlanetId,double TickFraction=0.0) const;
    double GetAstronomicalDays(double TickFraction=0.0) const;
    FPaxCampaignPoint GetHabitableZoneAU(int32_t SystemId) const; // Xinner,Youter; optimistic NASA POE model1.
    FPaxCampaignPoint GetHabitableZoneNavigation(int32_t SystemId) const;
    double GetSystemNavigationBound(int32_t SystemId) const;
    double GetPlanetApproachRadiusNavigation(int32_t PlanetId) const;
    FPaxCampaignPoint GetShipLocalPosition(int32_t ShipId, double TickFraction = 0.0) const;
    // Cached deterministic jump graph of the current galaxy layout. Repeated neighbor
    // and jump-range queries reuse it instead of rebuilding the planar route graph.
    const std::vector<FSimRoute>& GetGalaxyRoutes() const;
    std::vector<int32_t> GetNeighborSystemIds(int32_t SystemId) const;
    std::vector<int32_t> GetSystemsWithinJumps(int32_t SystemId, int32_t MaxJumps) const;
    bool IsColonizationFrontier(int32_t EmpireId, int32_t SystemId) const;
    std::vector<int32_t> GetReachableSystemIds(int32_t EmpireId, int32_t SystemId) const;
    int32_t GetDesignPowerOutput(const FPaxCampaignDesign& Design) const;
    int32_t GetEmpireVisualStyle(int32_t EmpireId) const;
    std::string GetEmpireRaceKey(int32_t EmpireId) const;
    /** Sensor radius in system-local cm. Target0 omits target signature/cloak. */
    int32_t GetShipSensorRange(int32_t ShipId,int32_t TargetShipId=0) const;
    // Sensor visibility only. The caller determines which contacts belong to the battle.
    bool CanDetectBattleShip(const FPaxCampaignShip& Observer, const FPaxCampaignShip& Target) const;
    int32_t GetBattleWeaponReach(const FPaxCampaignShip& Ship) const;
    int32_t GetDesignUsedSlots(const FPaxCampaignDesign& Design) const;
    int32_t GetDesignMass(const FPaxCampaignDesign& Design) const;
    int32_t GetDesignSpeedPermille(const FPaxCampaignDesign& Design) const;
    int64_t GetDesignUpkeepPerMinute(const FPaxCampaignDesign& Design) const; // hundredths of credits
    int32_t GetStockCapacity(int32_t EmpireId) const;
    FPaxCampaignEconomyBreakdown GetEconomyBreakdown(int32_t EmpireId) const;
    int32_t GetFleetCapacity(int32_t EmpireId) const;
    int32_t GetCargoCapacity(int32_t ShipId) const;
    int32_t GetShipyardCapacity(int32_t EmpireId, int32_t PlanetId) const;
    int32_t GetShipyardMaxHullSlots(int32_t EmpireId, int32_t PlanetId) const;
    int32_t GetColonyClassRequirement(int32_t PlanetId) const;
    bool IsShipSupplied(int32_t ShipId) const;
    bool IsSystemDiscovered(int32_t EmpireId,int32_t SystemId) const;
    bool CanDetectGalaxyShip(int32_t EmpireId,const FPaxCampaignShip& Target) const;
    int32_t GetTravelFuelCost(int32_t ShipId) const;
    bool IsNeighborSystem(int32_t FromSystemId, int32_t ToSystemId) const;

    FPaxCampaignResult CanResearch(int32_t EmpireId, int32_t TechId) const;
    FPaxCampaignResult DoResearch(int32_t EmpireId, int32_t TechId);
    // Ordered missing projects that lead to TechId, prerequisites first and goal last.
    std::vector<int32_t> GetResearchGoalPath(int32_t EmpireId, int32_t TechId) const;
    // Deterministic planner view for one goal: transitive order, skipped completed steps, active step and blockers.
    FPaxResearchGoalPlanView PlanResearchGoal(int32_t EmpireId, int32_t TechId) const;
    // Complete plan for the stored goal queue: one segment per goal, every step unique.
    std::vector<FPaxResearchGoalPlan> GetResearchGoalQueuePlan(int32_t EmpireId) const;
    FPaxCampaignResult CanResearchGoal(int32_t EmpireId, int32_t TechId) const;
    FPaxCampaignResult DoResearchGoal(int32_t EmpireId, int32_t TechId);
    FPaxCampaignResult CanBuilding(int32_t EmpireId, int32_t PlanetId, int32_t BuildingId) const;
    FPaxCampaignResult DoBuilding(int32_t EmpireId, int32_t PlanetId, int32_t BuildingId);
    FPaxCampaignResult CanCancelJob(int32_t EmpireId, int32_t JobId) const;
    FPaxCampaignResult DoCancelJob(int32_t EmpireId, int32_t JobId);
    FPaxCampaignStock GetCancelRefund(int32_t JobId) const;
    FPaxCampaignResult CanColonyAutoBuild(int32_t EmpireId, int32_t PlanetId, int32_t Enable) const;
    FPaxCampaignResult DoColonyAutoBuild(int32_t EmpireId, int32_t PlanetId, int32_t Enable);
    FPaxCampaignResult CanColonyAutoBuildFocus(int32_t EmpireId, int32_t PlanetId, int32_t Focus) const;
    FPaxCampaignResult DoColonyAutoBuildFocus(int32_t EmpireId, int32_t PlanetId, int32_t Focus);
    FPaxCampaignResult CanAutoExplore(int32_t EmpireId, int32_t ShipId, int32_t Enable) const;
    FPaxCampaignResult DoAutoExplore(int32_t EmpireId, int32_t ShipId, int32_t Enable);
    int32_t GetAutoExploreNextSystem(int32_t ShipId) const;
    int32_t ChooseAutoBuildBuilding(int32_t EmpireId, int32_t PlanetId) const;
    FPaxCampaignResult CanDesign(int32_t EmpireId, const std::string& Name, int32_t HullId, int32_t CoreId,
        const std::vector<int32_t>& Modules, int32_t ExistingDesignId = 0) const;
    FPaxCampaignResult DoDesign(int32_t EmpireId, const std::string& Name, int32_t HullId, int32_t CoreId,
        const std::vector<int32_t>& Modules, int32_t ExistingDesignId = 0);
    FPaxCampaignResult CanShip(int32_t EmpireId, int32_t PlanetId, int32_t DesignId, int32_t Revision = 0) const;
    FPaxCampaignResult DoShip(int32_t EmpireId, int32_t PlanetId, int32_t DesignId, int32_t Revision = 0);
    FPaxCampaignResult CanRefit(int32_t EmpireId, int32_t PlanetId, int32_t ShipId, int32_t DesignId, int32_t Revision = 0) const;
    FPaxCampaignResult DoRefit(int32_t EmpireId, int32_t PlanetId, int32_t ShipId, int32_t DesignId, int32_t Revision = 0);
    FPaxCampaignResult CanMove(int32_t EmpireId, int32_t ShipId, int32_t DestinationSystemId, bool bRequireReachableRoute = true) const;
    FPaxCampaignResult DoMove(int32_t EmpireId, int32_t ShipId, int32_t DestinationSystemId, bool bRequireReachableRoute = true);
    FPaxCampaignResult CanNavigate(int32_t EmpireId, int32_t ShipId, int32_t X, int32_t Y, int32_t PlanetId = 0, int32_t DestinationSystemId = 0) const;
    FPaxCampaignResult DoNavigate(int32_t EmpireId, int32_t ShipId, int32_t X, int32_t Y, int32_t PlanetId = 0, int32_t DestinationSystemId = 0);
    FPaxCampaignResult CanAttack(int32_t EmpireId, int32_t ShipId, int32_t TargetShipId) const;
    FPaxCampaignResult DoAttack(int32_t EmpireId, int32_t ShipId, int32_t TargetShipId);
    /** Auto-resolve gate: active battle and a living participant of the requesting empire. */
    FPaxCampaignResult CanAutoResolveBattle(int32_t EmpireId, int32_t BattleId) const;
    /** Resolves the battle with the same rules and seed within one tick (<=300 s). */
    FPaxCampaignResult AutoResolveBattle(int32_t EmpireId, int32_t BattleId);
    FPaxCampaignResult CanColonize(int32_t EmpireId, int32_t PlanetId, int32_t ColonyShipId) const;
    FPaxCampaignResult DoColonize(int32_t EmpireId, int32_t PlanetId, int32_t ColonyShipId);
    FPaxCampaignResult CanSiegePlanet(int32_t EmpireId,int32_t ShipId,int32_t PlanetId) const;
    FPaxCampaignResult DoSiegePlanet(int32_t EmpireId,int32_t ShipId,int32_t PlanetId);
    FPaxCampaignResult CanCeasePlanetAssault(int32_t EmpireId,int32_t ShipId,int32_t PlanetId) const;
    FPaxCampaignResult DoCeasePlanetAssault(int32_t EmpireId,int32_t ShipId,int32_t PlanetId);
    FPaxCampaignResult DoTactic(int32_t EmpireId, int32_t ShipId, EPaxCampaignTactic Tactic);
    FPaxCampaignResult DoTarget(int32_t EmpireId, int32_t ShipId, int32_t TargetShipId);
    FPaxCampaignResult DoBattleMove(int32_t EmpireId, int32_t ShipId, int32_t X, int32_t Y);
    FPaxCampaignResult DoRetreat(int32_t EmpireId, int32_t ShipId);
    void AdvanceTicks(uint32_t Count);

    std::vector<uint8_t> Serialize() const;
    static FPaxCampaignResult Deserialize(const std::vector<uint8_t>& Bytes, FPaxCampaign& Out);
    uint64_t StateHash() const;
    FPaxCampaignResult ValidateState() const;

private:
    FPaxCampaignState State;
    double PresentationOrbitScale = 1.0;
    void UpdateCampaignGoalWarning();
    FPaxCampaignResult ApplyCommandCore(const FPaxCampaignCommand& Command);
    FPaxCampaignResult ApplyShipGroup(const FPaxCampaignCommand& Command, FPaxCampaign* Output) const;
    FPaxCampaignResult AutoResolveFromCommand(const FPaxCampaignCommand& Command);
    bool IsSystemSupplied(int32_t EmpireId, int32_t SystemId) const;
    void AdvanceOneTick();
    void UpdateSystemDiscovery();
    void RevealSystemAndNeighbors(int32_t EmpireId, int32_t SystemId);
    void AdvanceBattles();
    void DetectBattles();
    void EndBattleByTimeout(FPaxCampaignBattle& Battle);
    void AdvanceNavigation();
    void AdvanceExpandedResearch();
    void StartNextResearchGoalProject(int32_t EmpireId, bool bInterruptUnrelated);
    int64_t GetBaseResearchRateFPPerMinute(int32_t EmpireId) const;
    uint32_t GetSalvageResearchTicksRemainingAt(int32_t EmpireId,uint64_t Tick) const;
    std::vector<FPaxCampaignSalvageSite> GetInitialSalvageSites() const;
    void ObserveSalvageSite(int32_t EmpireId,int32_t SystemId);
    FPaxCampaignResult ValidateSalvage() const;
    FPaxCampaignResult CanSalvage(const FPaxCampaignCommand& Command) const;
    FPaxCampaignResult DoSalvage(const FPaxCampaignCommand& Command);
    std::vector<FPaxCampaignDiscoverySite> GetInitialDiscoverySites() const;
    void AdvanceDiscoverySites();
    FPaxCampaignResult ValidateDiscoverySites() const;
    FPaxCampaignResult CanDiscovery(const FPaxCampaignCommand& Command) const;
    FPaxCampaignResult DoDiscovery(const FPaxCampaignCommand& Command);
    FPaxCampaignResult CanFrontierSector(const FPaxCampaignCommand& Command) const;
    FPaxCampaignResult DoFrontierSector(const FPaxCampaignCommand& Command);
    void AdvanceFrontierSectors();
    std::vector<FPaxFrontierSector> GetInitialFrontierSector() const;
    FPaxCampaignResult ValidateFrontierSectors() const;
    void ResolveFrontierSector(bool bSuccess, int32_t Stars, const FPaxCampaignStock& Reward);
    FPaxCampaignResult CanFreePort(const FPaxCampaignCommand& Command) const;
    FPaxCampaignResult DoFreePort(const FPaxCampaignCommand& Command);
    void AdvanceFreePorts();
    std::vector<FPaxCampaignFreePort> GetInitialFreePort() const;
    FPaxCampaignResult ValidateFreePorts() const;
    FPaxCampaignResult CanDecisionEvent(const FPaxCampaignCommand& Command) const;
    FPaxCampaignResult DoDecisionEvent(const FPaxCampaignCommand& Command);
    void AdvanceDecisionEvents();
    FPaxCampaignResult ValidateDecisionEvents() const;
    void AdvanceExpandedEconomy();
    	void AdvanceExpandedAI();
    // Rival goal play: diplomacy every AI cycle, supremacy research path and goal buildings.
    void AdvanceAiDiplomacy(int32_t EmpireId);
    void AimAiGoalResearch(int32_t EmpireId, EPaxCampaignGoal Goal);
    FPaxCampaignDiplomacyUsage& DiplomacyUsageFor(int32_t EmpireId);
	void AdvanceAiBorderStrategy(int32_t EmpireId);
	void AdvanceLegacyAiAttack(int32_t EmpireId);
	void AiEscortColonyMove(int32_t EmpireId, int32_t OriginSystemId, int32_t DestinationSystemId);
    void AdvanceFleets();
    void AdvanceAutoExplore();
    FPaxCampaignResult CanFleetRouteCommand(const FPaxCampaignCommand& Command) const;
    FPaxCampaignResult DoFleetRouteCommand(const FPaxCampaignCommand& Command);
    FPaxCampaignResult ValidateFleetRoute(const FPaxCampaignFleet& Fleet) const;
    void CaptureFleetRouteContacts();
    void AdvanceFleetRoutes();
    void OverrideFleetRoutes(const FPaxCampaignCommand& Command);
    void AdvanceExpandedBattles();
    void PruneEscortOrders();
    int32_t GetEscortPointDefencePercent(const FPaxCampaignShip& Ship) const;
    int32_t CombatStatsPlanetId(int32_t EmpireId, int32_t SystemId) const;
    int32_t GetStandoffWeaponRange(const FPaxCampaignShip& Ship) const;
    int32_t GetBattleWeaponRange(const FPaxCampaignShip& Ship, bool bFiniteOnly) const;
    void AdvanceAbilities();
    void AdvancePlanetSieges();
    FPaxCampaignResult ExecuteAbility(const FPaxCampaignCommand& Command, bool bResolveLanding);
    void InitializeExpandedGame();
    void InitializePhysicalWorld();
    FPaxCampaignResult ValidatePhysicalWorld() const;
    struct FStatsCache { int32_t EmpireId = -1, PlanetId = 0; uint64_t Epoch = 0; std::vector<FPaxResearchStatValue> Values; };
    mutable std::vector<FStatsCache> DerivedStatsCache;
    void EnsureRouteCache() const;
    mutable std::vector<FSimRoute> CachedRoutes;
    mutable std::vector<std::vector<int32_t>> CachedNeighbors;
    mutable uint64_t CachedRouteSignature = 0;
    mutable bool bRouteCacheValid = false;
    std::vector<FPaxCampaignDiplomacyUsage> DiplomacyUsage; // Index = empire id; session-only counters.
    uint64_t DerivedStatsEpoch = 1;
    const std::vector<FPaxResearchStatValue>& CachedStats(int32_t EmpireId, int32_t PlanetId) const;
    void AddShip(int32_t EmpireId, int32_t SystemId, const FPaxCampaignDesign& Design);
    void Emit(EPaxCampaignEventKind Kind, int32_t EmpireId, int32_t EntityId, int32_t SystemId = 0, int32_t PlanetId = 0, int32_t JobId = 0);
    void StartCombatFeedback(const FPaxCampaignBattle& Battle);
    void RecordCombatParticipant(const FPaxCampaignBattle& Battle, const FPaxCampaignShip& Ship);
    void RecordCombatShot(FPaxCampaignShotRecord Shot);
    void RecordCombatKill(int32_t BattleId, int32_t SourceShipId, int32_t TargetShipId);
    void RecordCombatDeparture(const FPaxCampaignShip& Ship, EPaxCampaignBattleEndReason Reason);
    void RecordUnattributedCombatDamage(const FPaxCampaignShip& Ship, int32_t Damage);
    void RecordCombatShieldOffline(int32_t BattleId, int32_t ShipId);
    void RecordCombatDotDamage(const FPaxCampaignShip& Ship, int32_t Damage);
    void FinishCombatFeedback(const FPaxCampaignBattle& Battle, EPaxCampaignBattleEndReason Reason = EPaxCampaignBattleEndReason::Unrecorded);
    FPaxCampaignBattleReport* MutableCombatFeedback(int32_t BattleId);
    FPaxCampaignResult ValidateCombatFeedback() const;
};
