#include "FPaxCampaign.h"
#include "FPaxCampaignInternal.h"
#include "FGalaxyGenerator.h"
#include "FPaxSimTypes.h"
#include <algorithm>
#include <cstring>
#include <set>
#include <map>
using namespace PaxCampaignInternal;

namespace
{
// Preserve system IDs and planet assignments, but place homes at more distant
// generated positions for new direct-flight campaigns. Existing
// saves retain their serialized galaxy; ties keep the original position.
void SeparateStartingSystems(std::vector<FSimSystem>& Systems)
{
    if(Systems.size()<3) return;
    const auto Distance=[&]()
    {
        const auto Routes=FGalaxyGenerator::GenerateRoutes(Systems);
        std::map<int32_t,int32_t> Steps{{Systems.front().Id,0}};
        std::vector<int32_t> Queue{Systems.front().Id};
        for(size_t I=0;I<Queue.size();++I) for(const auto& R:Routes)
        {
            const int32_t To=R.FromSystemId==Queue[I]?R.ToSystemId:(R.ToSystemId==Queue[I]?R.FromSystemId:0);
            if(To && !Steps.count(To)){Steps[To]=Steps[Queue[I]]+1;Queue.push_back(To);}
        }
        const auto It=Steps.find(Systems.back().Id);
        return It==Steps.end()?0:It->second;
    };
    int Best=Distance();size_t BestPlayer=0,BestRival=Systems.size()-1;
    // The ring layout already puts the home systems on opposite sides (3 hops on
    // 8 systems, 4+ on 16 and 7+ on 32). Only search for a better swap when the
    // generated map falls below this separation; avoids quadratic route builds.
    if(Best>=(Systems.size()>=16?4:3)) return;
    // Small maps benefit from moving both homes. On large maps selecting only
    // the rival is sufficient and avoids a quadratic number of route builds.
    const size_t PlayerCandidates=Systems.size()<=16?Systems.size()-1:1;
    for(size_t A=0;A<PlayerCandidates;++A) for(size_t B=1;B<Systems.size();++B)
    {
        if(A==B) continue;
        std::swap(Systems[0].PositionX,Systems[A].PositionX);
        std::swap(Systems[0].PositionY,Systems[A].PositionY);
        std::swap(Systems[B].PositionX,Systems.back().PositionX);
        std::swap(Systems[B].PositionY,Systems.back().PositionY);
        const int Candidate=Distance();
        if(Candidate>Best){Best=Candidate;BestPlayer=A;BestRival=B;}
        std::swap(Systems[B].PositionX,Systems.back().PositionX);
        std::swap(Systems[B].PositionY,Systems.back().PositionY);
        std::swap(Systems[0].PositionX,Systems[A].PositionX);
        std::swap(Systems[0].PositionY,Systems[A].PositionY);
    }
    std::swap(Systems[0].PositionX,Systems[BestPlayer].PositionX);
    std::swap(Systems[0].PositionY,Systems[BestPlayer].PositionY);
    std::swap(Systems[BestRival].PositionX,Systems.back().PositionX);
    std::swap(Systems[BestRival].PositionY,Systems.back().PositionY);
}
bool ValidName(const std::string& Name)
{
    return !Name.empty() && Name.size()<=64 && Name.find_first_not_of(" \t\r\n")!=std::string::npos
        && std::none_of(Name.begin(),Name.end(),[](unsigned char C){ return C<32 || C==127; });
}
FPaxCampaignResult OwnedPlanet(const FPaxCampaign& Game,int32_t EmpireId,int32_t PlanetId)
{
    auto Result=ActiveEmpire(Game,EmpireId); if (!Result) return Result;
    const auto* Planet=Game.FindPlanet(PlanetId);
    if (!Planet) return Fail(EPaxCampaignError::InvalidTarget,"Planet nicht gefunden.");
    if (Planet->OwnerEmpireId!=EmpireId) return Fail(EPaxCampaignError::NotOwner,"Der Planet gehoert einem anderen Reich.");
    return {};
}
FPaxCampaignResult YardAvailable(const FPaxCampaign& Game,int32_t EmpireId,int32_t PlanetId)
{
    auto Result=OwnedPlanet(Game,EmpireId,PlanetId); if (!Result) return Result;
    if (!Game.HasShipyard(EmpireId,PlanetId)) return Fail(EPaxCampaignError::NoShipyard,"Eine eigene Werft ist erforderlich.");
    int ActiveJobs=0;for(const auto& J:Game.GetState().Jobs)if(J.PlanetId==PlanetId&&J.Kind!=EPaxCampaignJobKind::Building)++ActiveJobs;
    if ((!Game.GetState().Setup.bExpandedCatalog && Busy(Game.GetState(),PlanetId)) || (Game.GetState().Setup.bExpandedCatalog&&ActiveJobs>=Game.GetShipyardCapacity(EmpireId,PlanetId))) return Fail(EPaxCampaignError::Busy,"Alle Werftplaetze sind belegt.");
    return {};
}
bool ShipJob(const FPaxCampaignState& State,int32_t ShipId)
{ for (const auto& Job : State.Jobs) if (Job.Kind==EPaxCampaignJobKind::Refit && Job.ShipId==ShipId) return true; return false; }
FPaxCampaignPoint PlanetApproach(const FPaxCampaign& Game,const FPaxCampaignShip& Ship,double Fraction)
{
    auto Point=Game.GetPlanetLocalPosition(Ship.NavigationPlanetId,Fraction);
    const double Angle=Ship.DefensePlanetId ? (static_cast<double>(Game.GetState().Tick)+Fraction)*FPaxCampaign::TickSeconds*.08+Ship.Id*2.39996322972865332:Ship.Id*2.39996322972865332;
    const double Approach=Game.GetPlanetApproachRadiusNavigation(Ship.NavigationPlanetId);
    Point.X+=Approach*std::cos(Angle)+Ship.FormationOffsetX; Point.Y+=Approach*std::sin(Angle)+Ship.FormationOffsetY; return Point;
}
int32_t LocalSpeed(const FPaxCampaign& Game,const FPaxCampaignShip& Ship)
{
    const auto* Empire=Game.FindEmpire(Ship.OwnerEmpireId); const auto* Design=Game.FindDesign(Ship.DesignId,Ship.DesignRevision);
    if(Game.GetState().Setup.bExpandedCatalog)return std::max(30,200*Game.GetDesignSpeedPermille(*Design)/1000);
    return 200*(100+Modifier(Empire->Race,&FPaxCampaignTraitDefinition::SpeedPercent)+(Contains(Design->ModuleIds,9)?25:0))/100;
}
FPaxCampaignPoint StepToward(int32_t X,int32_t Y,double TargetX,double TargetY,double Speed)
{
    const double DX=TargetX-X,DY=TargetY-Y,Length=std::hypot(DX,DY);
    if(Length<=Speed || Length==0.0) return {TargetX,TargetY};
    return {X+DX*Speed/Length,Y+DY*Speed/Length};
}
double GalaxyDistance(const FPaxCampaignSystem& From, const FPaxCampaignSystem& To)
{
    return std::hypot(From.X-To.X,From.Y-To.Y);
}
bool GroupKind(EPaxCampaignCommandKind Kind)
{
    return Kind==EPaxCampaignCommandKind::Move || Kind==EPaxCampaignCommandKind::Navigate || Kind==EPaxCampaignCommandKind::Attack
        || Kind==EPaxCampaignCommandKind::Target || Kind==EPaxCampaignCommandKind::BattleMove
        || Kind==EPaxCampaignCommandKind::Retreat || Kind==EPaxCampaignCommandKind::Tactic || Kind==EPaxCampaignCommandKind::SiegePlanet
        || Kind==EPaxCampaignCommandKind::AutoExplore;
}
}

const FPaxCampaignEmpire* FPaxCampaign::FindEmpire(int32_t Id) const { return Find(State.Empires,Id); }

namespace
{
struct FPaxOutcomeEvaluation
{
    EPaxCampaignOutcome Outcome = EPaxCampaignOutcome::Ongoing;
    EPaxCampaignOutcomeReason Reason = EPaxCampaignOutcomeReason::None;
};

// Elimination has priority. If both empires survive, the shared campaign goal decides:
// the first empire to reach it wins and every other empire loses. If two empires reach it
// in the same tick, the higher goal progress wins; a full tie goes to the lower empire id
// (the player). Free play never ends through a goal.
FPaxOutcomeEvaluation EvaluateOutcome(const FPaxCampaign& Domain, int32_t EmpireId)
{
    FPaxOutcomeEvaluation Result;
    const auto& State = Domain.GetState();
    if (!State.bActive || !State.Setup.bExpandedCatalog || !Domain.FindEmpire(EmpireId)) { return Result; }

    bool bEmpireSurvives = false, bOpponentSurvives = false;
    const auto RecordSurvivor = [&](int32_t OwnerId)
    {
        if (OwnerId == EmpireId) { bEmpireSurvives = true; }
        else { bOpponentSurvives = true; }
        return bEmpireSurvives && bOpponentSurvives;
    };
        for (const auto& Planet : State.Planets)
        if (Planet.OwnerEmpireId >= 0 && !Planet.bDestroyed && Planet.Population > 0 && RecordSurvivor(Planet.OwnerEmpireId)) { break; }
    if (!(bEmpireSurvives && bOpponentSurvives))
        for (const auto& Ship : State.Ships)
            if (Ship.Hull > 0 && RecordSurvivor(Ship.OwnerEmpireId)) { break; }

    if (!bEmpireSurvives || !bOpponentSurvives)
    {
        Result.Reason = EPaxCampaignOutcomeReason::Conquest;
        Result.Outcome = bEmpireSurvives ? EPaxCampaignOutcome::Victory
            : bOpponentSurvives ? EPaxCampaignOutcome::Defeat : EPaxCampaignOutcome::Draw;
        return Result;
    }

    const EPaxCampaignGoal Goal = static_cast<EPaxCampaignGoal>(State.Setup.CampaignGoal);
    if (Goal != EPaxCampaignGoal::Free)
    {
        int32_t Winner = -1;
        int32_t BestProgress = -1;
        for (const auto& Empire : State.Empires)
        {
            const FPaxCampaignGoalProgress Progress = Domain.EvaluateGoalProgress(Empire.Id, Goal);
            if (!Progress.bReached) { continue; }
            if (Progress.Current > BestProgress || (Progress.Current == BestProgress && Empire.Id < Winner))
            {
                BestProgress = Progress.Current;
                Winner = Empire.Id;
            }
        }
        if (Winner >= 0)
        {
            Result.Reason = EPaxCampaignOutcomeReason::Goal;
            Result.Outcome = EmpireId == Winner ? EPaxCampaignOutcome::Victory : EPaxCampaignOutcome::Defeat;
        }
    }
    return Result;
}
}

EPaxCampaignOutcome FPaxCampaign::GetOutcome(int32_t EmpireId) const
{
    return EvaluateOutcome(*this, EmpireId).Outcome;
}

EPaxCampaignOutcomeReason FPaxCampaign::GetOutcomeReason(int32_t EmpireId) const
{
    return EvaluateOutcome(*this, EmpireId).Reason;
}

FPaxCampaignGoalProgress FPaxCampaign::EvaluateGoalProgress(int32_t EmpireId, EPaxCampaignGoal Goal) const
{
    FPaxCampaignGoalProgress Progress;
    Progress.Goal = Goal;
    const auto* Empire = FindEmpire(EmpireId);
    if (!Empire) { return Progress; }
    switch (Goal)
    {
    case EPaxCampaignGoal::Supremacy:
    {
        // Majority of all systems, not only of the inhabited ones: one colony must never reach it.
        Progress.Target = static_cast<int32_t>(State.Systems.size()) / 2 + 1;
        for (const auto& System : State.Systems)
        {
            bool bOwned = false;
            for (const auto& Planet : State.Planets)
            {
                if (Planet.SystemId == System.Id && Planet.OwnerEmpireId == EmpireId
                    && !Planet.bDestroyed && Planet.Population > 0) { bOwned = true; break; }
            }
            if (bOwned) { ++Progress.Current; }
        }
        Progress.bReached = Progress.Target > 0 && Progress.Current >= Progress.Target;
        break;
    }
    case EPaxCampaignGoal::Research:
        Progress.Current = static_cast<int32_t>(Empire->CompletedTechIds.size());
        Progress.Target = GoalResearchTechs;
        Progress.bReached = Progress.Current >= Progress.Target;
        break;
    case EPaxCampaignGoal::Economy:
        Progress.Current = Empire->Stock.Energy + Empire->Stock.Alloys + Empire->Stock.Influence;
        Progress.Target = GoalEconomyResources;
        Progress.bReached = Progress.Current >= Progress.Target;
        break;
    default:
        break;
    }
    return Progress;
}

FPaxCampaignGoalProgress FPaxCampaign::GetGoalProgress(int32_t EmpireId) const
{
    return EvaluateGoalProgress(EmpireId, static_cast<EPaxCampaignGoal>(State.Setup.CampaignGoal));
}

void FPaxCampaign::UpdateCampaignGoalWarning()
{
    if (!State.Setup.bExpandedCatalog || !FindEmpire(State.PlayerEmpireId)) { return; }
    const EPaxCampaignGoal Goal = static_cast<EPaxCampaignGoal>(State.Setup.CampaignGoal);
    if (Goal == EPaxCampaignGoal::Free) { return; }
    if (GetOutcome(State.PlayerEmpireId) != EPaxCampaignOutcome::Ongoing) { return; }
    const FPaxCampaignGoalProgress Progress = GetGoalProgress(State.PlayerEmpireId);
    int32_t Level = 0;
    if (Progress.Target > 0 && Progress.Current > 0)
    {
        if (static_cast<int64_t>(Progress.Current) * 10 >= static_cast<int64_t>(Progress.Target) * 9) { Level = 2; }
        else if (static_cast<int64_t>(Progress.Current) * 4 >= static_cast<int64_t>(Progress.Target) * 3) { Level = 1; }
    }
    if (Level > State.GoalWarningLevel)
    {
        State.GoalWarningLevel = Level;
        Emit(EPaxCampaignEventKind::CampaignGoalWarning, State.PlayerEmpireId, Level);
    }
}

const FPaxCampaignPlanet* FPaxCampaign::FindPlanet(int32_t Id) const { return Find(State.Planets,Id); }
const FPaxCampaignShip* FPaxCampaign::FindShip(int32_t Id) const { return Find(State.Ships,Id); }
const FPaxCampaignBattle* FPaxCampaign::FindBattle(int32_t Id) const { return Find(State.Battles,Id); }
const FPaxCampaignDesign* FPaxCampaign::FindDesign(int32_t Id,int32_t Revision) const
{
    const FPaxCampaignDesign* Best=nullptr;
    for (const auto& Design : State.Designs) if (Design.Id==Id && (Revision==0 || Design.Revision==Revision)
        && (!Best || Design.Revision>Best->Revision)) Best=&Design;
    return Best;
}
bool FPaxCampaign::HasTech(int32_t EmpireId,int32_t TechId) const
{ const auto* Empire=FindEmpire(EmpireId); return Empire && (TechId==0 || Contains(Empire->CompletedTechIds,TechId)); }
FPaxCampaignResult FPaxCampaign::SetEmpireAI(int32_t EmpireId,bool bEnabled)
{
    auto Result=ActiveEmpire(*this,EmpireId); if (!Result) return Result;
    auto* Empire=Find(State.Empires,EmpireId);
    if (bEnabled && !Empire->bAI && State.Setup.FleetRoutingVersion == 1)
    {
        for (auto& Fleet : State.Fleets)
            if (Fleet.OwnerEmpireId == EmpireId && !Fleet.Route.Waypoints.empty() &&
                Fleet.Route.StopReason == EPaxFleetRouteStopReason::None)
                Fleet.Route.StopReason = EPaxFleetRouteStopReason::Interrupted;
    }
    Empire->bAI=bEnabled; return {};
}
FPaxCampaignResult FPaxCampaign::EnableFreeTravel()
{
    if (!State.bActive) return Fail(EPaxCampaignError::Inactive,"Keine aktive Partie.");
    if (State.Setup.FreeTravelVersion == 1) return {};
    State.Setup.FreeTravelVersion = 1;
    State.Setup.FleetRoutingVersion = 0;
    // Keep direct flights already issued to individual ships, including their current arrival times.
    for (auto& Fleet : State.Fleets) Fleet.Route = {};
    return {};
}

FPaxCampaignResult FPaxCampaign::EnableRangeTactics()
{
    if (!State.bActive) return Fail(EPaxCampaignError::Inactive,"Keine aktive Partie.");
    if (State.Setup.FreeTravelVersion!=1 || !State.Setup.bExpandedCatalog)
        return Fail(EPaxCampaignError::Locked,"Distanzhalten benoetigt das erweiterte Gefechtsprofil.");
    State.Setup.RangeTacticsVersion = 1;
    return {};
}

FPaxCampaignResult FPaxCampaign::EnableEscort(double SimulatedRemainderSeconds)
{
    if (!State.bActive || State.Setup.RangeTacticsVersion!=1)
        return Fail(EPaxCampaignError::Locked,"Geleitschutz benoetigt das aktuelle Gefechtsprofil.");
    auto& Setup=State.Setup;
    if(Setup.PhysicalWorldVersion==1 && Setup.AstronomicalDaysPerSimSecondMillionths==FPaxCampaignSetup::LegacyAstronomicalDaysPerSimSecondMillionths)
    {
        if(!std::isfinite(SimulatedRemainderSeconds) || SimulatedRemainderSeconds<0.0 || SimulatedRemainderSeconds>=TickSeconds)
            return Fail(EPaxCampaignError::InvalidSetup,"Ungueltiger Rest der Simulationszeit.");
        constexpr auto NewRate=FPaxCampaignSetup::CurrentAstronomicalDaysPerSimSecondMillionths;
        constexpr auto RateDifference=NewRate-FPaxCampaignSetup::LegacyAstronomicalDaysPerSimSecondMillionths;
        constexpr int64_t TicksPerSecond=10;
        static_assert(100 % TicksPerSecond==0);
        constexpr int64_t DifferencePerTick=RateDifference/TicksPerSecond;
        static_assert(DifferencePerTick*TicksPerSecond==RateDifference);
        Setup.AstronomicalEpochOffsetMillionths=-static_cast<int64_t>(State.Tick)*DifferencePerTick
            -static_cast<int64_t>(std::llround(SimulatedRemainderSeconds*RateDifference));
        Setup.AstronomicalDaysPerSimSecondMillionths=NewRate;
    }
    Setup.EscortVersion=1;
    return {};
}

FPaxCampaignResult FPaxCampaign::NewGame(const FPaxCampaignSetup& Setup)
{
    FPaxCampaignSetup Normalized=Setup;
    if(Setup.AstronomicalEpochOffsetMillionths!=0)
        return Fail(EPaxCampaignError::InvalidSetup,"Eine neue Kampagne beginnt am astronomischen Nullpunkt.");
    if (Setup.EscortVersion<0 || Setup.EscortVersion>1 || (Setup.EscortVersion==1 && Setup.RangeTacticsVersion!=1))
        return Fail(EPaxCampaignError::InvalidSetup,"Ungueltiges Geleitschutzprofil.");
    if (Setup.CombatBalanceVersion<0 || Setup.CombatBalanceVersion>1
        || (Setup.CombatBalanceVersion==1 && Setup.EscortVersion!=1))
        return Fail(EPaxCampaignError::InvalidSetup,"Ungueltige Kampfbalance.");
    if (Setup.RangeTacticsVersion < 0 || Setup.RangeTacticsVersion > 1 ||
        (Setup.RangeTacticsVersion == 1 && (Setup.FreeTravelVersion != 1 || !Setup.bExpandedCatalog)))
        return Fail(EPaxCampaignError::InvalidSetup,"Ungueltiges Profil fuer Gefechtsdistanzen.");
    if (Setup.FreeTravelVersion < 0 || Setup.FreeTravelVersion > 1 ||
        (Setup.FreeTravelVersion == 1 && Setup.FleetRoutingVersion != 0))
        return Fail(EPaxCampaignError::InvalidSetup,"Ungueltiges Profil fuer direkte Reisen.");
    if(Setup.CombatFeedbackVersion<0||Setup.CombatFeedbackVersion>1)
        return Fail(EPaxCampaignError::InvalidSetup,"Unbekannte Gefechtsrueckmeldungs-Version.");
    if(Setup.ResearchPacingVersion<0 || Setup.ResearchPacingVersion>1
        || (Setup.ResearchPacingVersion==1 && (!Setup.bExpandedCatalog || Setup.CombatFeedbackVersion!=1 || Setup.PhysicalWorldVersion!=1)))
        return Fail(EPaxCampaignError::InvalidSetup,"Unbekanntes oder inkompatibles Forschungstempo.");
    if(Setup.SalvageVersion<0 || Setup.SalvageVersion>1 || (Setup.SalvageVersion==1 && Setup.ResearchPacingVersion!=1))
        return Fail(EPaxCampaignError::InvalidSetup,"Unbekanntes oder inkompatibles Bergungsprofil.");
    if(Setup.FrontierSectorVersion<0 || Setup.FrontierSectorVersion>1
        || (Setup.FrontierSectorVersion==1 && !Setup.bExpandedCatalog))
        return Fail(EPaxCampaignError::InvalidSetup,"Unbekanntes oder inkompatibles Grenzsektorprofil.");
    if(Setup.FreePortVersion<0 || Setup.FreePortVersion>1
        || (Setup.FreePortVersion==1 && !Setup.bExpandedCatalog))
        return Fail(EPaxCampaignError::InvalidSetup,"Unbekanntes oder inkompatibles Freihafenprofil.");
    if(Setup.DecisionEventsVersion<0 || Setup.DecisionEventsVersion>1
        || (Setup.DecisionEventsVersion==1 && !Setup.bExpandedCatalog))
        return Fail(EPaxCampaignError::InvalidSetup,"Unbekanntes oder inkompatibles Entscheidungsereignis-Profil.");
    if(Setup.ColonyManagementVersion<0 || Setup.ColonyManagementVersion>1
        || (Setup.ColonyManagementVersion==1 && !Setup.bExpandedCatalog))
        return Fail(EPaxCampaignError::InvalidSetup,"Unbekanntes oder inkompatibles Kolonieverwaltungsprofil.");
    if(Setup.DiscoveryVersion<0 || Setup.DiscoveryVersion>1
        || (Setup.DiscoveryVersion==1 && !Setup.bExpandedCatalog))
        return Fail(EPaxCampaignError::InvalidSetup,"Unbekanntes oder inkompatibles Entdeckungsprofil.");
    if(Setup.StandingOrdersVersion<0 || Setup.StandingOrdersVersion>1
        || (Setup.StandingOrdersVersion==1 && !Setup.bExpandedCatalog))
        return Fail(EPaxCampaignError::InvalidSetup,"Unbekanntes oder inkompatibles Profil fuer stehende Befehle.");
    if (Setup.FleetRoutingVersion < 0 || Setup.FleetRoutingVersion > 1 ||
        (Setup.FleetRoutingVersion == 1 && Setup.SalvageVersion != 1))
        return Fail(EPaxCampaignError::InvalidSetup, "Unbekanntes oder inkompatibles Flottenroutenprofil.");
    if((Setup.PhysicalWorldVersion!=0&&Setup.PhysicalWorldVersion!=1)
        ||(Setup.PhysicalWorldVersion==1&&(!Setup.bExpandedCatalog||Setup.AstronomicalDaysPerSimSecondMillionths<1||Setup.AstronomicalDaysPerSimSecondMillionths>1000000)))
        return Fail(EPaxCampaignError::InvalidSetup,"Ungueltiges physisches Weltmodell oder astronomischer Zeitfaktor.");
    if(Setup.GalaxyFogOfWarVersion<0||Setup.GalaxyFogOfWarVersion>1)
        return Fail(EPaxCampaignError::InvalidSetup,"Ungueltiges Aufklaerungsprofil.");
    if(Setup.ResearchGoalVersion<0||Setup.ResearchGoalVersion>2||(Setup.ResearchGoalVersion>=1&&!Setup.bExpandedCatalog))
        return Fail(EPaxCampaignError::InvalidSetup,"Ungueltiges Forschungszielprofil.");
    if(Setup.CampaignGoal<0||Setup.CampaignGoal>3||Setup.AiDifficulty<0||Setup.AiDifficulty>2
        ||((Setup.CampaignGoal!=0||Setup.AiDifficulty!=1)&&!Setup.bExpandedCatalog))
        return Fail(EPaxCampaignError::InvalidSetup,"Ungueltiges Partieziel oder ungueltige Schwierigkeit.");
    const bool NewPreset=Setup.PlayerRace.PresetId>=2&&Setup.PlayerRace.PresetId<=4;
    if(NewPreset&&!Setup.bExpandedCatalog)return Fail(EPaxCampaignError::InvalidSetup,"Diese Spezies benoetigt das erweiterte Regelprofil.");
    if(NewPreset)Normalized.VisualStyle=Setup.PlayerRace.PresetId-2;
    if (Normalized.VisualStyle<0 || Normalized.VisualStyle>2 || (Setup.SystemCount!=8 && Setup.SystemCount!=16 && Setup.SystemCount!=32))
        return Fail(EPaxCampaignError::InvalidSetup,"Erlaubt sind 8, 16 oder 32 Systeme.");
    auto Valid=FPaxCampaignCatalog::ValidateRace(Setup.PlayerRace); if (!Valid) return Valid;
    FPaxCampaign Next; Next.State.bActive=true; Next.State.Setup=Normalized;
    if (const auto* Preset=FPaxCampaignCatalog::RacePreset(Setup.PlayerRace.PresetId))Next.State.Setup.PlayerRace=*Preset;
    auto GeneratedSystems=FGalaxyGenerator::Generate(Setup.Seed,Setup.SystemCount);
    if(Setup.FreeTravelVersion==1) SeparateStartingSystems(GeneratedSystems);
    for (const auto& System : GeneratedSystems)
    {
        static const char* Names[]={"Sol","Altair","Vega","Sirius","Rigel","Deneb","Arcturus","Antares",
            "Procyon","Capella","Aldebaran","Betelgeuse","Spica","Pollux","Castor","Regulus",
            "Fomalhaut","Bellatrix","Mirach","Alpheratz","Alhena","Alnair","Ankaa","Avior",
            "Canopus","Diphda","Enif","Gacrux","Hamal","Izar","Menkar","Nunki"};
        const int32_t NebulaDensity=Setup.bExpandedCatalog && System.Id%4==0 ? std::max(0,30+Setup.Seed%40):0;
        Next.State.Systems.push_back({System.Id,Names[System.Id-1],System.PositionX,System.PositionY,NebulaDensity});
        for (int32_t Orbit=0; Orbit<3; ++Orbit)
            Next.State.Planets.push_back({System.Id*10+Orbit+1,System.Id,Orbit,(System.Id+Orbit)%3,-1,0,{}});
    }
    for (int32_t EmpireId=0; EmpireId<2; ++EmpireId)
    {
        FPaxCampaignEmpire Empire; Empire.Id=EmpireId; Empire.bAI=EmpireId==1;
        Empire.Race=EmpireId==0 ? Next.State.Setup.PlayerRace : FPaxCampaignCatalog::Races()[Setup.PlayerRace.PresetId==1 ? 0:1];
        if(EmpireId==1&&Setup.bExpandedCatalog&&(NewPreset||Setup.PlayerRace.PresetId==-1))
            Empire.Race=*FPaxCampaignCatalog::RacePreset(2+(Normalized.VisualStyle+1)%3);
        Empire.Stock={150,180,60,30}; Next.State.Empires.push_back(Empire);
        const int32_t HomeSystem=EmpireId==0 ? 1:Setup.SystemCount;
        auto* Planet=Find(Next.State.Planets,HomeSystem*10+1);
        Planet->OwnerEmpireId=EmpireId; Planet->Population=5; Planet->Buildings={{1,1},{4,1}};
        FPaxCampaignDesign Corvette{Next.State.NextDesignId++,1,EmpireId,"Korvette I",2,6,{1,5}};
        FPaxCampaignDesign Ark{Next.State.NextDesignId++,1,EmpireId,"Arche I",1,6,{}};
        Next.State.Designs.push_back(Corvette); Next.State.Designs.push_back(Ark);
        Next.AddShip(EmpireId,HomeSystem,Corvette); Next.AddShip(EmpireId,HomeSystem,Ark);
    }
    if(Next.State.Setup.PhysicalWorldVersion==1)Next.InitializePhysicalWorld();
    Next.InvalidateDerivedStats();if(Next.State.Setup.bExpandedCatalog)Next.InitializeExpandedGame();
    if(Next.State.Setup.SalvageVersion==1)Next.State.SalvageSites=Next.GetInitialSalvageSites();
    if(Next.State.Setup.DiscoveryVersion==1)Next.State.DiscoverySites=Next.GetInitialDiscoverySites();
    if(Next.State.Setup.FrontierSectorVersion==1)
    {
        Next.State.FrontierSectors=Next.GetInitialFrontierSector();
        if(!Next.State.FrontierSectors.empty())
        {
            if(auto* Colony=Find(Next.State.Planets,Next.State.FrontierSectors.front().ColonyPlanetId))
            {
                Colony->OwnerEmpireId=0;
                Colony->Population=Next.State.FrontierSectors.front().CivilianPopulation;
                Colony->TypeId=1;Colony->Climate=0;Colony->bDestroyed=false;
            }
        }
    }
    if(Next.State.Setup.FreePortVersion==1)Next.State.FreePorts=Next.GetInitialFreePort();
    if(Next.State.Setup.DecisionEventsVersion==1)
        Next.State.NextDecisionEventTick=static_cast<uint64_t>(FPaxCampaign::FirstDecisionEventTickFor(Next.State.Setup.Seed));
    Next.UpdateSystemDiscovery();
    auto Complete=Next.ValidateState();if(!Complete)return Complete;
    State=std::move(Next.State);InvalidateDerivedStats();return {};
}
void FPaxCampaign::Emit(EPaxCampaignEventKind Kind,int32_t EmpireId,int32_t EntityId,int32_t SystemId,int32_t PlanetId,int32_t JobId)
{
    if (State.Setup.ResearchPacingVersion==1)
    {
        if (auto* Empire=Find(State.Empires,EmpireId))
        {
            if (Kind==EPaxCampaignEventKind::Colonized) {Empire->OpeningMilestones|=OpeningColony;}
            if (Kind==EPaxCampaignEventKind::ResearchCompleted) {Empire->OpeningMilestones|=OpeningResearch;}
            if (Kind==EPaxCampaignEventKind::ShipCompleted) {Empire->OpeningMilestones|=OpeningShip;}
        }
    }
    if (State.NextEventSequence>=1000000000000000ull) return;
    State.Events.push_back({State.NextEventSequence++,State.Tick,Kind,EmpireId,EntityId,SystemId});
    if(State.Setup.CombatFeedbackVersion==1){State.Events.back().PlanetId=PlanetId;State.Events.back().JobId=JobId;}
    if (State.Events.size()>256) State.Events.erase(State.Events.begin());
}
void FPaxCampaign::AddShip(int32_t EmpireId,int32_t SystemId,const FPaxCampaignDesign& Design)
{
    FPaxCampaignShip Ship; Ship.Id=State.NextShipId++; Ship.OwnerEmpireId=EmpireId; Ship.SystemId=SystemId;
    Ship.DesignId=Design.Id; Ship.DesignRevision=Design.Revision;
    const auto* Empire=FindEmpire(EmpireId); const auto* Hull=FPaxCampaignCatalog::Hull(Design.HullId);
    Ship.Hull=Ship.MaxHull=GetDesignHull(Design);
    Ship.Shield=Ship.MaxShield=GetDesignShield(Design); InitializeLocalPosition(Ship); State.Ships.push_back(Ship);
}
FPaxCampaignStock FPaxCampaign::DesignCost(const FPaxCampaignDesign& Design) const
{
    FPaxCampaignStock Cost;
    if (const auto* Hull=FPaxCampaignCatalog::Hull(Design.HullId)) Add(Cost,Hull->Cost);
    if (const auto* Core=FPaxCampaignCatalog::Core(Design.CoreId)) Add(Cost,Core->Cost);
    for (int32_t Id : Design.ModuleIds) if (const auto* Module=FPaxCampaignCatalog::Module(Id)) Add(Cost,Module->Cost);
    if(State.Setup.bExpandedCatalog && Design.HullId>=3000) {
        const int64_t P=100-std::clamp<int64_t>(GetEffectiveStat(Design.OwnerEmpireId,"baukostenReduktion"),0,95);
        Cost.Energy=static_cast<int32_t>((Cost.Energy*P+99)/100);Cost.Alloys=static_cast<int32_t>((Cost.Alloys*P+99)/100);
        Cost.Influence=static_cast<int32_t>((Cost.Influence*P+99)/100);
    }
    if(State.Setup.bExpandedCatalog && Design.HullId>=3000)if(const auto* H=FPaxCampaignCatalog::Hull(Design.HullId)) {
        if(H->Role=="Zivil")Cost.Energy=static_cast<int32_t>((Cost.Energy*(100-std::clamp<int64_t>(GetEffectiveStat(Design.OwnerEmpireId,"frachtkostenReduktion",-1),0,100))+99)/100);
        if(H->Key=="sh_kolonie"||H->Key=="sh_org_samenkapsel"||H->Key=="sh_kri_garten") {
            const int64_t Percent=100-std::clamp<int64_t>(GetEffectiveStat(Design.OwnerEmpireId,"siedlerkostenReduktion",-1),0,100);
            Cost.Alloys=static_cast<int32_t>((Cost.Alloys*Percent+99)/100);Cost.Energy=static_cast<int32_t>((Cost.Energy*Percent+99)/100);
        }
    }
    return Cost;
}
int32_t FPaxCampaign::DesignPowerDraw(const FPaxCampaignDesign& Design) const
{ int32_t Draw=0; for (int32_t Id : Design.ModuleIds) if (const auto* M=FPaxCampaignCatalog::Module(Id)) Draw+=M->PowerDraw;
 if(State.Setup.bExpandedCatalog && Design.HullId>=3000)Draw=static_cast<int32_t>(Draw*(100-std::clamp<int64_t>(GetEffectiveStat(Design.OwnerEmpireId,"energieEffizienz"),0,100))/100);return Draw; }
FPaxCampaignResult FPaxCampaign::CanResearch(int32_t EmpireId,int32_t TechId) const
{
    auto Result=ActiveEmpire(*this,EmpireId); if (!Result) return Result;
    const auto* Tech=FPaxCampaignCatalog::Tech(TechId);
    if (!Tech) return Fail(EPaxCampaignError::UnknownDefinition,"Technologie nicht gefunden.");
    if(const auto* Canon=FPaxResearchCatalog::Tech(TechId))if(!Canon->RaceKey.empty()&&Canon->RaceKey!=GetEmpireRaceKey(EmpireId))return Fail(EPaxCampaignError::Locked,"Dieses Projekt gehoert zu einer anderen Bauweise.");
    if(!State.Setup.bExpandedCatalog && FPaxResearchCatalog::Tech(TechId))return Fail(EPaxCampaignError::Locked,"Dieses Projekt benoetigt das erweiterte Regelprofil.");
    if (HasTech(EmpireId,TechId)) return Fail(EPaxCampaignError::Locked,"Bereits erforscht.");
    if ((!State.Setup.bExpandedCatalog && FindEmpire(EmpireId)->ResearchTechId) || FindEmpire(EmpireId)->ResearchTechId==TechId) return Fail(EPaxCampaignError::Busy,"Ein Forschungsprojekt laeuft bereits.");
    if(State.Setup.bExpandedCatalog && !FPaxResearchCatalog::Tech(TechId))return Fail(EPaxCampaignError::UnknownDefinition,"Dieses Forschungsprojekt gehoert zum alten Regelprofil.");
    for (int32_t Required : Tech->Prerequisites) if (!HasTech(EmpireId,Required)) return Fail(EPaxCampaignError::Locked,"Vorausgehende Technologie fehlt.");
    return {};
}
FPaxCampaignResult FPaxCampaign::DoResearch(int32_t EmpireId,int32_t TechId)
{
    auto Result=CanResearch(EmpireId,TechId); if (!Result) return Result;
    auto* Empire=Find(State.Empires,EmpireId); Empire->ResearchTechId=TechId; Empire->ResearchProgress=static_cast<int32_t>(GetResearchWork(EmpireId,TechId)/24000);Empire->bResearchPaused=false;
    return {EPaxCampaignError::None,{},TechId};
}
FPaxCampaignResult FPaxCampaign::CanBuilding(int32_t EmpireId,int32_t PlanetId,int32_t BuildingId) const
{
    auto Result=OwnedPlanet(*this,EmpireId,PlanetId); if (!Result) return Result;
    const auto* Definition=FPaxCampaignCatalog::Building(BuildingId);
    if (!Definition) return Fail(EPaxCampaignError::UnknownDefinition,"Gebaeude nicht gefunden.");
    if(!Definition->RaceKey.empty()&&Definition->RaceKey!=GetEmpireRaceKey(EmpireId))return Fail(EPaxCampaignError::Locked,"Dieses Gebaeude gehoert zu einer anderen Bauweise.");
    if(State.Setup.bExpandedCatalog && BuildingId<2000)return Fail(EPaxCampaignError::Locked,"Dieses Gebaeude gehoert zum alten Regelprofil.");
    if (State.NextJobId>=MaxId) return Fail(EPaxCampaignError::LimitExceeded,"Auftragslimit erreicht.");
    if (!HasTech(EmpireId,Definition->RequiredTechId)) return Fail(EPaxCampaignError::Locked,"Gebaeudetechnologie fehlt.");
    if(State.Setup.ColonyManagementVersion==1)
    {
        int32_t Queued=0;
        for(const auto& J:State.Jobs) if(J.PlanetId==PlanetId&&J.Kind==EPaxCampaignJobKind::Building)
        {
            if(J.DefinitionId==BuildingId) return Fail(EPaxCampaignError::Busy,"Dieses Gebaeude ist bereits in der Warteschlange.");
            ++Queued;
        }
        if(Queued>=MaxBuildingQueue) return Fail(EPaxCampaignError::Busy,"Die Bauwarteschlange ist voll.");
    }
    else
    {
        const bool BuildBusy=std::any_of(State.Jobs.begin(),State.Jobs.end(),[&](const auto& J){return J.PlanetId==PlanetId&&(!State.Setup.bExpandedCatalog||J.Kind==EPaxCampaignJobKind::Building);});
        if (BuildBusy) return Fail(EPaxCampaignError::Busy,"Der Planet bearbeitet bereits einen Auftrag.");
    }
    if (State.Jobs.size()>=512) return Fail(EPaxCampaignError::Busy,"Der Planet bearbeitet bereits einen Auftrag.");
    const int32_t Current=Level(*FindPlanet(PlanetId),BuildingId);
    if (Current>=Definition->MaxLevel) return Fail(EPaxCampaignError::Locked,"Maximale Ausbaustufe erreicht.");
    if(Definition->Id>=2000 && !State.Setup.bExpandedCatalog)return Fail(EPaxCampaignError::Locked,"Der erweiterte Katalog ist fuer diese Partie nicht aktiv.");
    if(Definition->Scope==EPaxResearchBuildingScope::System) for(const auto& P:State.Planets)if(P.SystemId==FindPlanet(PlanetId)->SystemId && Level(P,BuildingId)>0)return Fail(EPaxCampaignError::Locked,"Dieser Systembau existiert bereits im System.");
    if(const auto* Canon=FPaxResearchCatalog::Building(BuildingId))
    {
        const auto Family=BuildingFamily(Canon->Key);
        for(const auto& P:State.Planets)if(P.Id==PlanetId||(Canon->Scope==EPaxResearchBuildingScope::System&&P.SystemId==FindPlanet(PlanetId)->SystemId))
        {
            for(const auto& B:P.Buildings)if(const auto* Existing=FPaxResearchCatalog::Building(B.TypeId))
                if(BuildingFamily(Existing->Key)==Family&&Existing->Tier>=Canon->Tier)return Fail(EPaxCampaignError::Locked,"Eine gleichwertige oder bessere Ausbaustufe existiert bereits.");
            for(const auto& J:State.Jobs)if(J.PlanetId==P.Id&&J.Kind==EPaxCampaignJobKind::Building)
                if(const auto* Pending=FPaxResearchCatalog::Building(J.DefinitionId))if(BuildingFamily(Pending->Key)==Family)return Fail(EPaxCampaignError::Busy,"Diese Gebaeudelinie wird bereits ausgebaut.");
        }
    }
    if (!Affordable(FindEmpire(EmpireId)->Stock,GetBuildingCost(EmpireId,PlanetId,BuildingId))) return Fail(EPaxCampaignError::InsufficientResources,"Rohstoffe fuer diesen Ausbau fehlen.");
    return {};
}
FPaxCampaignResult FPaxCampaign::DoBuilding(int32_t EmpireId,int32_t PlanetId,int32_t BuildingId)
{
    auto Result=CanBuilding(EmpireId,PlanetId,BuildingId); if (!Result) return Result;
    const auto* Definition=FPaxCampaignCatalog::Building(BuildingId); const int32_t Scale=Level(*FindPlanet(PlanetId),BuildingId)+1;
    const FPaxCampaignStock Cost=GetBuildingCost(EmpireId,PlanetId,BuildingId);
    Pay(Find(State.Empires,EmpireId)->Stock,Cost);
    FPaxCampaignJob Job; Job.Id=State.NextJobId++; Job.OwnerEmpireId=EmpireId; Job.PlanetId=PlanetId;
    Job.Kind=EPaxCampaignJobKind::Building; Job.DefinitionId=BuildingId; Job.PaidCost=Cost; Job.TotalTicks=Job.RemainingTicks=Definition->BuildTicks*Scale;
    if(State.Setup.bExpandedCatalog)Job.TotalTicks=Job.RemainingTicks=std::max(4,static_cast<int32_t>(Job.TotalTicks*(100-GetEffectiveStat(EmpireId,"bauzeitReduktion",PlanetId))/100));
    if(State.Setup.bExpandedCatalog && Definition->Scope==EPaxResearchBuildingScope::System && GetEffectiveStat(EmpireId,"gravitationsbau",-1)>0)
        Job.TotalTicks=Job.RemainingTicks=std::max(4,Job.TotalTicks/2);
    State.Jobs.push_back(Job); return {EPaxCampaignError::None,{},Job.Id};
}
FPaxCampaignResult FPaxCampaign::CanCancelJob(int32_t EmpireId,int32_t JobId) const
{
    auto Result=ActiveEmpire(*this,EmpireId); if (!Result) return Result;
    if(State.Setup.ColonyManagementVersion!=1) return Fail(EPaxCampaignError::Locked,"Auftragsstorno ist in dieser Partie nicht verfuegbar.");
    const auto* Job=Find(State.Jobs,JobId);
    if(!Job || Job->OwnerEmpireId!=EmpireId) return Fail(EPaxCampaignError::InvalidTarget,"Auftrag nicht gefunden.");
    const auto* Planet=FindPlanet(Job->PlanetId);
    if(!Planet || Planet->OwnerEmpireId!=EmpireId) return Fail(EPaxCampaignError::NotOwner,"Der Planet gehoert nicht mehr zu diesem Reich.");
    return {};
}
FPaxCampaignStock FPaxCampaign::GetCancelRefund(int32_t JobId) const
{
    FPaxCampaignStock Refund;
    if(State.Setup.ColonyManagementVersion!=1) return Refund;
    const auto* Job=Find(State.Jobs,JobId);
    if(!Job || Job->TotalTicks<=0) return Refund;
    const auto Portion=[&](int32_t Paid){return static_cast<int32_t>((static_cast<int64_t>(Paid)*Job->RemainingTicks)/Job->TotalTicks);};
    Refund.Energy=Portion(Job->PaidCost.Energy); Refund.Alloys=Portion(Job->PaidCost.Alloys);
    Refund.Influence=Portion(Job->PaidCost.Influence); Refund.Research=Portion(Job->PaidCost.Research);
    return Refund;
}
FPaxCampaignResult FPaxCampaign::DoCancelJob(int32_t EmpireId,int32_t JobId)
{
    auto Result=CanCancelJob(EmpireId,JobId); if (!Result) return Result;
    const FPaxCampaignStock Refund=GetCancelRefund(JobId);
    Add(Find(State.Empires,EmpireId)->Stock,Refund);
    State.Jobs.erase(std::remove_if(State.Jobs.begin(),State.Jobs.end(),[JobId](const auto& J){return J.Id==JobId;}),State.Jobs.end());
    return {EPaxCampaignError::None,{},JobId};
}
FPaxCampaignResult FPaxCampaign::CanColonyAutoBuild(int32_t EmpireId,int32_t PlanetId,int32_t Enable) const
{
    auto Result=OwnedPlanet(*this,EmpireId,PlanetId); if (!Result) return Result;
    if(State.Setup.ColonyManagementVersion!=1) return Fail(EPaxCampaignError::Locked,"Kolonie-Autobau ist in dieser Partie nicht verfuegbar.");
    if(Enable!=0 && Enable!=1) return Fail(EPaxCampaignError::InvalidTarget,"Ungueltiger Autobau-Zustand.");
    return {};
}
FPaxCampaignResult FPaxCampaign::DoColonyAutoBuild(int32_t EmpireId,int32_t PlanetId,int32_t Enable)
{
    auto Result=CanColonyAutoBuild(EmpireId,PlanetId,Enable); if (!Result) return Result;
    auto* Planet=Find(State.Planets,PlanetId);
    Planet->bAutoBuild=Enable==1;
    if(Planet->bAutoBuild)
    {
        const bool bBusy=std::any_of(State.Jobs.begin(),State.Jobs.end(),[&](const auto& J){return J.PlanetId==PlanetId&&J.Kind==EPaxCampaignJobKind::Building;});
        if(!bBusy) if(const int32_t Id=ChooseAutoBuildBuilding(EmpireId,PlanetId)) DoBuilding(EmpireId,PlanetId,Id);
    }
    return {EPaxCampaignError::None,{},PlanetId};
}
FPaxCampaignResult FPaxCampaign::CanColonyAutoBuildFocus(int32_t EmpireId,int32_t PlanetId,int32_t Focus) const
{
    auto Result=OwnedPlanet(*this,EmpireId,PlanetId); if (!Result) return Result;
    if(State.Setup.ColonyManagementVersion!=1) return Fail(EPaxCampaignError::Locked,"Autobau-Schwerpunkt ist in dieser Partie nicht verfuegbar.");
    if(Focus<0 || Focus>4) return Fail(EPaxCampaignError::InvalidTarget,"Ungueltiger Autobau-Schwerpunkt.");
    return {};
}
FPaxCampaignResult FPaxCampaign::DoColonyAutoBuildFocus(int32_t EmpireId,int32_t PlanetId,int32_t Focus)
{
    auto Result=CanColonyAutoBuildFocus(EmpireId,PlanetId,Focus); if (!Result) return Result;
    auto* Planet=Find(State.Planets,PlanetId);
    Planet->AutoBuildFocus=Focus;
    if(Planet->bAutoBuild)
    {
        const bool bBusy=std::any_of(State.Jobs.begin(),State.Jobs.end(),[&](const auto& J){return J.PlanetId==PlanetId&&J.Kind==EPaxCampaignJobKind::Building;});
        if(!bBusy) if(const int32_t Id=ChooseAutoBuildBuilding(EmpireId,PlanetId)) DoBuilding(EmpireId,PlanetId,Id);
    }
    return {EPaxCampaignError::None,{},PlanetId};
}
FPaxCampaignResult FPaxCampaign::CanDesign(int32_t EmpireId,const std::string& Name,int32_t HullId,int32_t CoreId,
    const std::vector<int32_t>& Modules,int32_t ExistingDesignId) const
{
    auto Result=ActiveEmpire(*this,EmpireId); if (!Result) return Result;
    if (!ValidName(Name) || Modules.size()>64 || State.Designs.size()>=1024) return Fail(EPaxCampaignError::InvalidDesign,"Entwurfsname oder Modulanzahl ungueltig.");
    if (!ExistingDesignId && State.NextDesignId>=MaxId) return Fail(EPaxCampaignError::LimitExceeded,"Entwurfslimit erreicht.");
    const auto* Hull=FPaxCampaignCatalog::Hull(HullId); const auto* Core=FPaxCampaignCatalog::Core(CoreId);
    if (!Hull || !Core) return Fail(EPaxCampaignError::UnknownDefinition,"Rumpf oder Kern nicht gefunden.");
    if(!Hull->RaceKey.empty()&&Hull->RaceKey!=GetEmpireRaceKey(EmpireId))return Fail(EPaxCampaignError::Locked,"Dieser Rumpf gehoert zu einer anderen Bauweise.");
    if(State.Setup.bExpandedCatalog && (HullId<3000||CoreId<10000))return Fail(EPaxCampaignError::Locked,"Dieser Rumpf oder Kern gehoert zum alten Regelprofil.");
    if (!HasTech(EmpireId,Hull->RequiredTechId) || !HasTech(EmpireId,Core->RequiredTechId)) return Fail(EPaxCampaignError::Locked,"Rumpf- oder Kerntechnologie fehlt.");
    if(HullId>=3000 && !State.Setup.bExpandedCatalog)return Fail(EPaxCampaignError::Locked,"Der erweiterte Katalog ist fuer diese Partie nicht aktiv.");
    FPaxCampaignDesign Probe;Probe.OwnerEmpireId=EmpireId;Probe.HullId=HullId;
    Probe.CoreId=CoreId;Probe.ModuleIds=Modules;
    if (GetDesignUsedSlots(Probe)>GetDesignModuleSlots(Probe)) return Fail(EPaxCampaignError::SlotLimit,"Nicht genug Modulplaetze.");
    if(HullId>=3000 && GetDesignMass(Probe)>Hull->Mass)return Fail(EPaxCampaignError::InvalidDesign,"Die Modulmasse uebersteigt die Traglast des Rumpfs.");
    if (ExistingDesignId)
    {
        const auto* Existing=FindDesign(ExistingDesignId);
        if (!Existing || Existing->OwnerEmpireId!=EmpireId) return Fail(EPaxCampaignError::NotOwner,"Der Entwurf gehoert einem anderen Reich.");
    }
    int32_t Draw=0; std::set<int32_t> Unique;
    for (int32_t Id : Modules)
    {
        const auto* Module=FPaxCampaignCatalog::Module(Id);
        if (!Module) return Fail(EPaxCampaignError::UnknownDefinition,"Modul nicht gefunden; Kerne haben einen eigenen Platz.");
        if(State.Setup.bExpandedCatalog && Id<20000)return Fail(EPaxCampaignError::Locked,"Dieses Modul gehoert zum alten Regelprofil.");
        if (!HasTech(EmpireId,Module->RequiredTechId) || (FPaxResearchCatalog::Tech(Module->RequiredTechId)&&!FPaxResearchCatalog::Tech(Module->RequiredTechId)->RaceKey.empty()&&FPaxResearchCatalog::Tech(Module->RequiredTechId)->RaceKey!=GetEmpireRaceKey(EmpireId))) return Fail(EPaxCampaignError::Locked,"Modultechnologie fehlt.");
        if (Module->Kind==EPaxCampaignModuleKind::Command && HullId!=5 && !(HullId>=3000 && (Hull->Role=="Kapital" || Hull->Key=="sh_kommandoschiff"))) return Fail(EPaxCampaignError::InvalidDesign,"Fuehrungsmodule benoetigen ein Flaggschiff.");
        if ((Module->Kind==EPaxCampaignModuleKind::Command || Module->Kind==EPaxCampaignModuleKind::Sensor || Module->Kind==EPaxCampaignModuleKind::Engine)
            && !Unique.insert(Id).second) return Fail(EPaxCampaignError::InvalidDesign,"Dieses Hilfsmodul ist nur einmal erlaubt.");
        Draw+=Module->PowerDraw;
    }
    if(State.Setup.bExpandedCatalog && HullId>=3000)Draw=std::max(0,static_cast<int32_t>(Draw*(100-GetEffectiveStat(EmpireId,"energieEffizienz"))/100));
    if (Draw>GetDesignPowerOutput(FPaxCampaignDesign{0,1,EmpireId,Name,HullId,CoreId,Modules})) return Fail(EPaxCampaignError::PowerBudget,"Der Kern liefert nicht genug Leistung.");
    return {};
}
FPaxCampaignResult FPaxCampaign::DoDesign(int32_t EmpireId,const std::string& Name,int32_t HullId,int32_t CoreId,
    const std::vector<int32_t>& Modules,int32_t ExistingDesignId)
{
    auto Result=CanDesign(EmpireId,Name,HullId,CoreId,Modules,ExistingDesignId); if (!Result) return Result;
    const int32_t Revision=ExistingDesignId ? FindDesign(ExistingDesignId)->Revision+1 : 1;
    const int32_t Id=ExistingDesignId ? ExistingDesignId : State.NextDesignId++;
    State.Designs.push_back({Id,Revision,EmpireId,Name,HullId,CoreId,Modules}); return {EPaxCampaignError::None,{},Id,Revision};
}
FPaxCampaignResult FPaxCampaign::CanShip(int32_t EmpireId,int32_t PlanetId,int32_t DesignId,int32_t Revision) const
{
    auto Result=YardAvailable(*this,EmpireId,PlanetId); if (!Result) return Result;
    const auto* Design=FindDesign(DesignId,Revision);
    if (!Design || Design->OwnerEmpireId!=EmpireId) return Fail(EPaxCampaignError::NotOwner,"Kein eigener Entwurf.");
    if(Design->bCaptured)return Fail(EPaxCampaignError::Locked,"Ein gekaperter Entwurf ist keine Nachbaulizenz.");
    if (State.NextJobId>=MaxId) return Fail(EPaxCampaignError::LimitExceeded,"Auftragslimit erreicht.");
    // Stored immutable revisions were validated on creation/load; the design-save quota
    // must not prevent building a valid existing revision. Reserve slots for paid jobs too.
    size_t Queued=0;
    for (const auto& Job : State.Jobs) if (Job.Kind==EPaxCampaignJobKind::Ship) ++Queued;
    const auto OwnShips=std::count_if(State.Ships.begin(),State.Ships.end(),[&](const auto& S){return S.OwnerEmpireId==EmpireId&&S.Hull>0;});
    const auto OwnQueued=std::count_if(State.Jobs.begin(),State.Jobs.end(),[&](const auto& J){return J.OwnerEmpireId==EmpireId&&J.Kind==EPaxCampaignJobKind::Ship;});
    if(State.Setup.bExpandedCatalog&&OwnShips+OwnQueued>=GetFleetCapacity(EmpireId))return Fail(EPaxCampaignError::LimitExceeded,"Die Flottenkapazitaet ist ausgeschoepft.");
    if (State.Ships.size()+Queued>=4096 || static_cast<uint64_t>(State.NextShipId)+Queued>=MaxId) return Fail(EPaxCampaignError::LimitExceeded,"Flottenlimit erreicht.");
    if(State.Setup.bExpandedCatalog && Design->HullId>=3000 && GetShipyardMaxHullSlots(EmpireId,PlanetId)<GetHullDefinition(Design->HullId)->ModuleSlots)return Fail(EPaxCampaignError::NoShipyard,"Die Werft ist fuer diesen Rumpf zu klein.");
    if (!Affordable(FindEmpire(EmpireId)->Stock,DesignCost(*Design))) return Fail(EPaxCampaignError::InsufficientResources,"Rohstoffe fuer den Schiffsbau fehlen.");
    return {};
}
FPaxCampaignResult FPaxCampaign::DoShip(int32_t EmpireId,int32_t PlanetId,int32_t DesignId,int32_t Revision)
{
    auto Result=CanShip(EmpireId,PlanetId,DesignId,Revision); if (!Result) return Result;
    const auto* Design=FindDesign(DesignId,Revision); const FPaxCampaignStock Cost=DesignCost(*Design); Pay(Find(State.Empires,EmpireId)->Stock,Cost);
    FPaxCampaignJob Job; Job.Id=State.NextJobId++; Job.OwnerEmpireId=EmpireId; Job.PlanetId=PlanetId;
    Job.Kind=EPaxCampaignJobKind::Ship; Job.DesignId=Design->Id; Job.DesignRevision=Design->Revision; Job.PaidCost=Cost;
    Job.TotalTicks=Job.RemainingTicks=FPaxCampaignCatalog::Hull(Design->HullId)->BuildTicks;
    State.Jobs.push_back(Job); return {EPaxCampaignError::None,{},Job.Id};
}
FPaxCampaignResult FPaxCampaign::CanRefit(int32_t EmpireId,int32_t PlanetId,int32_t ShipId,int32_t DesignId,int32_t Revision) const
{
    auto Result=YardAvailable(*this,EmpireId,PlanetId); if (!Result) return Result;
    if (State.NextJobId>=MaxId) return Fail(EPaxCampaignError::LimitExceeded,"Auftragslimit erreicht.");
    const auto* Ship=FindShip(ShipId); const auto* Design=FindDesign(DesignId,Revision);
    if (!Ship || Ship->OwnerEmpireId!=EmpireId || !Design || Design->OwnerEmpireId!=EmpireId) return Fail(EPaxCampaignError::NotOwner,"Schiff oder Entwurf gehoert einem anderen Reich.");
    if(Design->bCaptured)return Fail(EPaxCampaignError::Locked,"Ein gekaperter Entwurf ist keine Umbaulizenz.");
    if (Ship->Hull<=0 || Ship->SystemId!=FindPlanet(PlanetId)->SystemId || Ship->TransitTicks || Ship->BattleId) return Fail(EPaxCampaignError::InvalidTarget,"Schiff muss einsatzbereit an der Werft liegen.");
    const auto* Old=FindDesign(Ship->DesignId,Ship->DesignRevision);
    if (Old->HullId!=Design->HullId || (Ship->DesignId==Design->Id && Ship->DesignRevision==Design->Revision)) return Fail(EPaxCampaignError::InvalidDesign,"Refit braucht denselben Rumpf und einen anderen Entwurf.");
    if (ShipJob(State,ShipId)) return Fail(EPaxCampaignError::Busy,"Dieses Schiff wird bereits umgebaut.");
    if (!Affordable(FindEmpire(EmpireId)->Stock,RefitCost(DesignCost(*Design)))) return Fail(EPaxCampaignError::InsufficientResources,"Rohstoffe fuer den Umbau fehlen.");
    return {};
}
FPaxCampaignResult FPaxCampaign::DoRefit(int32_t EmpireId,int32_t PlanetId,int32_t ShipId,int32_t DesignId,int32_t Revision)
{
    auto Result=CanRefit(EmpireId,PlanetId,ShipId,DesignId,Revision); if (!Result) return Result;
    ClearNavigation(*Find(State.Ships,ShipId));
    const auto* Design=FindDesign(DesignId,Revision); const FPaxCampaignStock Cost=RefitCost(DesignCost(*Design)); Pay(Find(State.Empires,EmpireId)->Stock,Cost);
    FPaxCampaignJob Job; Job.Id=State.NextJobId++; Job.OwnerEmpireId=EmpireId; Job.PlanetId=PlanetId; Job.ShipId=ShipId;
    Job.Kind=EPaxCampaignJobKind::Refit; Job.DesignId=Design->Id; Job.DesignRevision=Design->Revision; Job.PaidCost=Cost;
    Job.RemainingTicks=Job.TotalTicks=20; State.Jobs.push_back(Job); return {EPaxCampaignError::None,{},Job.Id};
}
FPaxCampaignResult FPaxCampaign::CanMove(int32_t EmpireId,int32_t ShipId,int32_t DestinationSystemId,bool bRequireReachableRoute) const
{
    auto Result=ActiveEmpire(*this,EmpireId); if (!Result) return Result;
    const auto* Ship=FindShip(ShipId);
    if (!Ship || Ship->OwnerEmpireId!=EmpireId) return Fail(EPaxCampaignError::NotOwner,"Kein eigenes Schiff.");
    if (!Find(State.Systems,DestinationSystemId) || DestinationSystemId==Ship->SystemId || Ship->Hull<=0) return Fail(EPaxCampaignError::InvalidTarget,"Ungueltiges Reiseziel.");
    if (Ship->BattleId) return Fail(EPaxCampaignError::InCombat,"Im Gefecht: Rueckzug oder taktische Bewegung verwenden.");
    if (Ship->TransitTicks || ShipJob(State,ShipId)) return Fail(EPaxCampaignError::Busy,"Das Schiff ist unterwegs oder im Umbau.");
    if(!Contains(GetSystemsWithinJumps(Ship->SystemId,3),DestinationSystemId))
        return Fail(EPaxCampaignError::NoRoute,"Maximal 3 Systemverbindungen. Zwischenziel wählen.");
    if(bRequireReachableRoute && State.Setup.bExpandedCatalog && State.Setup.FreeTravelVersion != 1 && State.Setup.FleetRoutingVersion != 1 && !Contains(GetReachableSystemIds(EmpireId,Ship->SystemId),DestinationSystemId))
        return Fail(EPaxCampaignError::NoRoute,"Ziel liegt ausserhalb der erforschten Sprungweite.");
    if (State.NextBattleId>=MaxId)
    {
        const bool Existing=std::any_of(State.Battles.begin(),State.Battles.end(),[&](const FPaxCampaignBattle& B){return B.bActive && B.SystemId==DestinationSystemId;});
        const bool Hostile=std::any_of(State.Ships.begin(),State.Ships.end(),[&](const FPaxCampaignShip& S){return S.Hull>0 && !S.TransitTicks && S.SystemId==DestinationSystemId && S.OwnerEmpireId!=EmpireId;});
        if (!Existing && Hostile) return Fail(EPaxCampaignError::LimitExceeded,"Gefechtslimit erreicht.");
    }
    return {};
}
FPaxCampaignResult FPaxCampaign::DoMove(int32_t EmpireId,int32_t ShipId,int32_t DestinationSystemId,bool bRequireReachableRoute)
{
    auto Result=CanMove(EmpireId,ShipId,DestinationSystemId,bRequireReachableRoute); if (!Result) return Result;
    auto* Ship=Find(State.Ships,ShipId);
    if(Ship->DefensePlanetId){Ship->DefensePlanetId=0;for(auto& F:State.Fleets)if(F.OwnerEmpireId==EmpireId&&Contains(F.ShipIds,ShipId))F.DefensePlanetId=0;}
    const auto* Design=FindDesign(Ship->DesignId,Ship->DesignRevision);
    const auto* From=Find(State.Systems,Ship->SystemId); const auto* To=Find(State.Systems,DestinationSystemId);
    const double Distance=GalaxyDistance(*From,*To);
    int32_t Speed=100+Modifier(FindEmpire(EmpireId)->Race,&FPaxCampaignTraitDefinition::SpeedPercent)+(Contains(Design->ModuleIds,9)?25:0);
    Ship->TransitTicks=Ship->TransitTotalTicks=std::max(4,static_cast<int32_t>(std::ceil((FPaxCampaignCatalog::Hull(Design->HullId)->MoveTicks+Distance*20)*100/Speed)));
    if(State.Setup.bExpandedCatalog) {
        int PlanetId=-1;for(const auto& P:State.Planets)if(P.OwnerEmpireId==EmpireId&&P.SystemId==Ship->SystemId&&!P.bDestroyed){PlanetId=P.Id;break;}
        const int64_t BaseCharge=GetEffectiveStat(EmpireId,"sprungladung",-1)>0?GetEffectiveStat(EmpireId,"sprungladung",-1):100;
        const int64_t LocalBonus=PlanetId>0?GetEffectiveStat(EmpireId,"sprungladung",PlanetId)-GetEffectiveStat(EmpireId,"sprungladung",-1):0;
        const int64_t Charge=BaseCharge-LocalBonus;
        Ship->TransitTicks=std::max(4,static_cast<int32_t>(Ship->TransitTicks*1000LL/GetDesignSpeedPermille(*Design)));
        Ship->TransitTicks=Ship->TransitTotalTicks=std::max(4,static_cast<int32_t>(Ship->TransitTicks*std::clamp<int64_t>(Charge,10,100)/100));
    }
    // Longer routes include additional charging time, even when the map draws a direct line.
    const auto OneJump=GetSystemsWithinJumps(Ship->SystemId,1);
    const auto TwoJumps=GetSystemsWithinJumps(Ship->SystemId,2);
    const int32_t Hops=Contains(OneJump,DestinationSystemId)?1:(Contains(TwoJumps,DestinationSystemId)?2:3);
    Ship->TransitTicks=Ship->TransitTotalTicks=(Ship->TransitTicks*(100+25*(Hops-1))+99)/100;
    if(State.Setup.bExpandedCatalog)for(const auto& P:State.Planets)if(P.OwnerEmpireId>=0&&IsHostile(EmpireId,P.OwnerEmpireId)&&P.SystemId==DestinationSystemId&&GetEffectiveStat(P.OwnerEmpireId,"sprungErkennung",P.Id)>0)
        {Emit(EPaxCampaignEventKind::JumpDetected,P.OwnerEmpireId,ShipId,DestinationSystemId);break;}
    Ship->DestinationSystemId=DestinationSystemId; ClearNavigation(*Ship); return {EPaxCampaignError::None,{},ShipId};
}
FPaxCampaignPoint FPaxCampaign::GetPlanetLocalPosition(int32_t PlanetId,double TickFraction) const
{
    const auto* Planet=FindPlanet(PlanetId); if(!Planet) return {};
    if(HasPhysicalSystem(Planet->SystemId))
    {const auto P=PhysicalAUToNavigation(Planet->SystemId,GetPlanetPhysicalPositionAU(PlanetId,TickFraction));return {P.X,P.Y};}
    const double Fraction=std::isfinite(TickFraction) ? std::clamp(TickFraction,0.0,1.0):0.0;
    const double Seconds=(static_cast<double>(State.Tick)+Fraction)*TickSeconds;
    const double Angle=.7*(Planet->SystemId%16)+Planet->OrbitIndex*2.1+Seconds*.025/(Planet->OrbitIndex+1);
    const double Radius=1500.0*(Planet->OrbitIndex+1);
    return {Radius*std::cos(Angle),Radius*std::sin(Angle)};
}
FPaxCampaignPoint FPaxCampaign::GetShipLocalPosition(int32_t ShipId,double TickFraction) const
{
    const auto* Ship=FindShip(ShipId); if(!Ship) return {};
    const double Fraction=std::isfinite(TickFraction) ? std::clamp(TickFraction,0.0,1.0):0.0;
    if(Ship->TransitTicks || Ship->BattleId || Ship->Hull<=0 || Ship->OrderKind==EPaxCampaignOrderKind::None) return {static_cast<double>(Ship->LocalX),static_cast<double>(Ship->LocalY)};
    if(Ship->OrderKind==EPaxCampaignOrderKind::Navigate && Ship->NavigationPlanetId && Ship->bNavigationArrived)
        return PlanetApproach(*this,*Ship,Fraction);
    FPaxCampaignPoint Target{static_cast<double>(Ship->NavigationTargetX),static_cast<double>(Ship->NavigationTargetY)};
    if(Ship->OrderKind==EPaxCampaignOrderKind::Navigate && Ship->NavigationPlanetId) Target=PlanetApproach(*this,*Ship,1.0);
    if(Ship->OrderKind==EPaxCampaignOrderKind::Attack)
    {
        const auto* Enemy=FindShip(Ship->AttackTargetShipId);
        if(!Enemy || Enemy->Hull<=0 || Enemy->SystemId!=Ship->SystemId || Enemy->TransitTicks) return {static_cast<double>(Ship->LocalX),static_cast<double>(Ship->LocalY)};
        Target={static_cast<double>(Enemy->LocalX),static_cast<double>(Enemy->LocalY)};
    }
    const auto Next=StepToward(Ship->LocalX,Ship->LocalY,Target.X,Target.Y,LocalSpeed(*this,*Ship));
    return {Ship->LocalX+(std::llround(Next.X)-Ship->LocalX)*Fraction,Ship->LocalY+(std::llround(Next.Y)-Ship->LocalY)*Fraction};
}
namespace
{
// FNV-1a over system ids and raw normalized positions. Any replaced, loaded or
// regenerated galaxy layout changes the signature and rebuilds the route cache.
uint64_t GalaxyLayoutSignature(const std::vector<FPaxCampaignSystem>& Systems)
{
    uint64_t Hash = 1469598103934665603ull;
    const auto Mix = [&Hash](uint32_t Value) { Hash = (Hash ^ Value) * 1099511628211ull; };
    Mix(static_cast<uint32_t>(Systems.size()));
    for (const auto& System : Systems)
    {
        Mix(static_cast<uint32_t>(System.Id));
        uint32_t XBits = 0, YBits = 0;
        static_assert(sizeof(float) == sizeof(uint32_t), "unexpected float width");
        std::memcpy(&XBits, &System.X, sizeof(uint32_t));
        std::memcpy(&YBits, &System.Y, sizeof(uint32_t));
        Mix(XBits); Mix(YBits);
    }
    return Hash;
}
}
void FPaxCampaign::EnsureRouteCache() const
{
    const uint64_t Signature = GalaxyLayoutSignature(State.Systems);
    if (bRouteCacheValid && Signature == CachedRouteSignature) { return; }
    std::vector<FSimSystem> Systems;
    Systems.reserve(State.Systems.size());
    for (const auto& System : State.Systems)
    {
        FSimSystem Legacy;
        Legacy.Id = System.Id; Legacy.Name = System.Name;
        Legacy.PositionX = System.X; Legacy.PositionY = System.Y;
        Systems.push_back(Legacy);
    }
    CachedRoutes = FGalaxyGenerator::GenerateRoutes(Systems);
    CachedNeighbors.assign(State.Systems.size(), {});
    const auto IndexOf = [this](int32_t SystemId)
    {
        for (std::size_t Index = 0; Index < State.Systems.size(); ++Index)
        {
            if (State.Systems[Index].Id == SystemId) { return static_cast<int>(Index); }
        }
        return -1;
    };
    for (const auto& Route : CachedRoutes)
    {
        const int From = IndexOf(Route.FromSystemId), To = IndexOf(Route.ToSystemId);
        if (From < 0 || To < 0) { continue; }
        CachedNeighbors[static_cast<std::size_t>(From)].push_back(Route.ToSystemId);
        CachedNeighbors[static_cast<std::size_t>(To)].push_back(Route.FromSystemId);
    }
    for (auto& Neighbors : CachedNeighbors) { std::sort(Neighbors.begin(), Neighbors.end()); }
    CachedRouteSignature = Signature;
    bRouteCacheValid = true;
}
const std::vector<FSimRoute>& FPaxCampaign::GetGalaxyRoutes() const
{
    EnsureRouteCache();
    return CachedRoutes;
}
std::vector<int32_t> FPaxCampaign::GetNeighborSystemIds(int32_t SystemId) const
{
    for (std::size_t Index = 0; Index < State.Systems.size(); ++Index)
    {
        if (State.Systems[Index].Id != SystemId) { continue; }
        EnsureRouteCache();
        return CachedNeighbors[Index];
    }
    return {};
}
bool FPaxCampaign::IsNeighborSystem(int32_t FromSystemId,int32_t ToSystemId) const
{
    for (std::size_t Index = 0; Index < State.Systems.size(); ++Index)
    {
        if (State.Systems[Index].Id != FromSystemId) { continue; }
        EnsureRouteCache();
        const auto& Neighbors = CachedNeighbors[Index];
        return std::binary_search(Neighbors.begin(), Neighbors.end(), ToSystemId);
    }
    return false;
}
std::vector<int32_t> FPaxCampaign::GetSystemsWithinJumps(int32_t SystemId,int32_t MaxJumps) const
{
    if(MaxJumps<1) return {};
    const auto IndexOf=[this](int32_t Id)
    {
        for(std::size_t Index=0;Index<State.Systems.size();++Index)
            if(State.Systems[Index].Id==Id) return static_cast<int>(Index);
        return -1;
    };
    const int Start=IndexOf(SystemId);
    if(Start<0) return {};
    EnsureRouteCache();
    std::vector<int32_t> Distance(State.Systems.size(),-1);
    std::vector<int32_t> Queue;
    Distance[static_cast<std::size_t>(Start)]=0;
    Queue.push_back(SystemId);
    std::vector<int32_t> Out;
    for(std::size_t Head=0;Head<Queue.size();++Head)
    {
        const int32_t From=Queue[Head];
        const int32_t FromIndex=IndexOf(From);
        if(FromIndex<0 || Distance[static_cast<std::size_t>(FromIndex)]>=MaxJumps) continue;
        for(const int32_t To:CachedNeighbors[static_cast<std::size_t>(FromIndex)])
        {
            const int32_t ToIndex=IndexOf(To);
            if(ToIndex<0 || Distance[static_cast<std::size_t>(ToIndex)]>=0) continue;
            Distance[static_cast<std::size_t>(ToIndex)]=Distance[static_cast<std::size_t>(FromIndex)]+1;
            Queue.push_back(To);
            Out.push_back(To);
        }
    }
    std::sort(Out.begin(),Out.end());
    return Out;
}
bool FPaxCampaign::IsColonizationFrontier(int32_t EmpireId,int32_t SystemId) const
{
    if(!FindEmpire(EmpireId)||!Find(State.Systems,SystemId)) return false;
    const auto Neighbors=GetNeighborSystemIds(SystemId);
    for(const auto& P:State.Planets)
        if(P.OwnerEmpireId==EmpireId && !P.bDestroyed && (P.SystemId==SystemId || Contains(Neighbors,P.SystemId))) return true;
    return false;
}
FPaxCampaignResult FPaxCampaign::CanNavigate(int32_t EmpireId,int32_t ShipId,int32_t X,int32_t Y,int32_t PlanetId,int32_t DestinationSystemId) const
{
    auto Result=ActiveEmpire(*this,EmpireId); if(!Result) return Result;
    const auto* Ship=FindShip(ShipId);
    if(!Ship || Ship->OwnerEmpireId!=EmpireId) return Fail(EPaxCampaignError::NotOwner,"Kein eigenes Schiff.");
    if(Ship->Hull<=0) return Fail(EPaxCampaignError::InvalidTarget,"Das Schiff ist zerstoert.");
    if(Ship->BattleId) return Fail(EPaxCampaignError::InCombat,"Im Gefecht taktische Bewegung verwenden.");
    if(Ship->TransitTicks || ShipJob(State,ShipId)) return Fail(EPaxCampaignError::Busy,"Das Schiff ist unterwegs oder im Umbau.");
    if(PlanetId)
    {
        const auto* Planet=FindPlanet(PlanetId);
        if(!Planet || (DestinationSystemId && DestinationSystemId!=Planet->SystemId)) return Fail(EPaxCampaignError::InvalidTarget,"Ungueltiger Zielplanet.");
        DestinationSystemId=Planet->SystemId;
    }
    else if(std::abs(static_cast<int64_t>(X))>12000 || std::abs(static_cast<int64_t>(Y))>12000)
        return Fail(EPaxCampaignError::InvalidTarget,"Der Punkt liegt ausserhalb des Systems.");
    if(!DestinationSystemId) DestinationSystemId=Ship->SystemId;
    if(!Find(State.Systems,DestinationSystemId)) return Fail(EPaxCampaignError::InvalidTarget,"Zielsystem nicht gefunden.");
    // Direct navigation shares the same maximum flight range; it needs no fuel.
    return DestinationSystemId!=Ship->SystemId ? CanMove(EmpireId,ShipId,DestinationSystemId,false):FPaxCampaignResult{};
}
FPaxCampaignResult FPaxCampaign::DoNavigate(int32_t EmpireId,int32_t ShipId,int32_t X,int32_t Y,int32_t PlanetId,int32_t DestinationSystemId)
{
    auto Result=CanNavigate(EmpireId,ShipId,X,Y,PlanetId,DestinationSystemId); if(!Result) return Result;
    auto* Ship=Find(State.Ships,ShipId);
    if(Ship->DefensePlanetId&&PlanetId!=Ship->DefensePlanetId){Ship->DefensePlanetId=0;for(auto& F:State.Fleets)if(F.OwnerEmpireId==EmpireId&&Contains(F.ShipIds,ShipId))F.DefensePlanetId=0;}
    if(PlanetId) DestinationSystemId=FindPlanet(PlanetId)->SystemId;
    if(DestinationSystemId && DestinationSystemId!=Ship->SystemId) DoMove(EmpireId,ShipId,DestinationSystemId,false);
    ClearNavigation(*Ship); Ship->OrderKind=EPaxCampaignOrderKind::Navigate;Ship->NavigationPlanetId=PlanetId;
    const auto Point=PlanetId ? PlanetApproach(*this,*Ship,0.0):FPaxCampaignPoint{static_cast<double>(X),static_cast<double>(Y)};
    Ship->NavigationTargetX=static_cast<int32_t>(std::llround(Point.X));Ship->NavigationTargetY=static_cast<int32_t>(std::llround(Point.Y));
    return {EPaxCampaignError::None,{},ShipId};
}
FPaxCampaignResult FPaxCampaign::CanAttack(int32_t EmpireId,int32_t ShipId,int32_t TargetShipId) const
{
    auto Result=ActiveEmpire(*this,EmpireId); if(!Result) return Result;
    const auto* Ship=FindShip(ShipId);const auto* Target=FindShip(TargetShipId);
    if(!Ship || Ship->OwnerEmpireId!=EmpireId) return Fail(EPaxCampaignError::NotOwner,"Kein eigenes Schiff.");
    if(!Target || Ship->Hull<=0 || Target->Hull<=0 || Target->OwnerEmpireId==EmpireId) return Fail(EPaxCampaignError::InvalidTarget,"Ein lebendes feindliches Schiff ist erforderlich.");
    if(State.Setup.bExpandedCatalog&&!IsHostile(EmpireId,Target->OwnerEmpireId))return Fail(EPaxCampaignError::InvalidTarget,"Das Zielreich ist kein Kriegsgegner.");
    if(Ship->BattleId)
    {
        const auto* Battle=FindBattle(Ship->BattleId);
        if(!Battle || !Battle->bActive || Target->BattleId!=Ship->BattleId)
            return Fail(EPaxCampaignError::InvalidTarget,"Das Ziel muss im selben laufenden Gefecht sein.");
        if(State.Setup.FreeTravelVersion==1 && Ship->bRetreating)
            return Fail(EPaxCampaignError::Busy,"Der Rückzug läuft bereits.");
        return {};
    }
    if(Ship->TransitTicks || ShipJob(State,ShipId)) return Fail(EPaxCampaignError::Busy,"Das Schiff ist unterwegs oder im Umbau.");
    const int32_t Destination=Target->TransitTicks ? Target->DestinationSystemId:Target->SystemId;
    return Destination!=Ship->SystemId ? CanMove(EmpireId,ShipId,Destination):FPaxCampaignResult{};
}
FPaxCampaignResult FPaxCampaign::DoAttack(int32_t EmpireId,int32_t ShipId,int32_t TargetShipId)
{
    auto Result=CanAttack(EmpireId,ShipId,TargetShipId); if(!Result) return Result;
    auto* Ship=Find(State.Ships,ShipId);
    if(Ship->DefensePlanetId){Ship->DefensePlanetId=0;for(auto& F:State.Fleets)if(F.OwnerEmpireId==EmpireId&&Contains(F.ShipIds,ShipId))F.DefensePlanetId=0;}
    const auto* Target=FindShip(TargetShipId);
    if(Ship->BattleId) DoTarget(EmpireId,ShipId,TargetShipId);
    else
    {
        const int32_t Destination=Target->TransitTicks ? Target->DestinationSystemId:Target->SystemId;
        if(Destination!=Ship->SystemId) DoMove(EmpireId,ShipId,Destination);
    }
    ClearNavigation(*Ship);Ship->OrderKind=EPaxCampaignOrderKind::Attack;Ship->AttackTargetShipId=TargetShipId;
    return {EPaxCampaignError::None,{},ShipId};
}
void FPaxCampaign::AdvanceNavigation()
{
    for(auto& Ship:State.Ships)
    {
        if(Ship.Hull<=0) {ClearNavigation(Ship);continue;}
        if(Ship.TransitTicks || Ship.BattleId || Ship.OrderKind==EPaxCampaignOrderKind::None) continue;
        FPaxCampaignPoint Target{static_cast<double>(Ship.NavigationTargetX),static_cast<double>(Ship.NavigationTargetY)};
        if(Ship.OrderKind==EPaxCampaignOrderKind::Attack)
        {
            const auto* Enemy=FindShip(Ship.AttackTargetShipId);
            if(!Enemy || Enemy->Hull<=0) {ClearNavigation(Ship);continue;}
            const int32_t Destination=Enemy->TransitTicks ? Enemy->DestinationSystemId:Enemy->SystemId;
            if(Destination!=Ship.SystemId)
            {
                const int32_t EnemyId=Ship.AttackTargetShipId;
                const auto Move=DoMove(Ship.OwnerEmpireId,Ship.Id,Destination);
                if(Move) {Ship.OrderKind=EPaxCampaignOrderKind::Attack;Ship.AttackTargetShipId=EnemyId;}
                else if(Move.Error==EPaxCampaignError::NoRoute) ClearNavigation(Ship);
                continue;
            }
            if(Enemy->TransitTicks) continue;
            Target={static_cast<double>(Enemy->LocalX),static_cast<double>(Enemy->LocalY)};
        }
        else if(Ship.NavigationPlanetId) Target=PlanetApproach(*this,Ship,0.0);
        Ship.NavigationTargetX=static_cast<int32_t>(std::llround(Target.X));Ship.NavigationTargetY=static_cast<int32_t>(std::llround(Target.Y));
        const auto Next=StepToward(Ship.LocalX,Ship.LocalY,Target.X,Target.Y,LocalSpeed(*this,Ship));
        Ship.LocalX=static_cast<int32_t>(std::llround(Next.X));Ship.LocalY=static_cast<int32_t>(std::llround(Next.Y));
        if(Ship.OrderKind==EPaxCampaignOrderKind::Navigate && Ship.LocalX==Ship.NavigationTargetX && Ship.LocalY==Ship.NavigationTargetY)
        {
            if(!Ship.bNavigationArrived) Emit(EPaxCampaignEventKind::Arrived,Ship.OwnerEmpireId,Ship.Id,Ship.SystemId);
            Ship.bNavigationArrived=true;
            if(!Ship.NavigationPlanetId) ClearNavigation(Ship);
        }
    }
}
FPaxCampaignResult FPaxCampaign::CanColonize(int32_t EmpireId,int32_t PlanetId,int32_t ColonyShipId) const
{
    auto Result=ActiveEmpire(*this,EmpireId); if (!Result) return Result;
    const auto* Planet=FindPlanet(PlanetId); const auto* Ship=FindShip(ColonyShipId);
    if (!Planet || Planet->OwnerEmpireId!=-1) return Fail(EPaxCampaignError::InvalidTarget,"Planet ist bereits besiedelt.");
    if(State.Setup.GalaxyFogOfWarVersion==1 && !IsSystemDiscovered(EmpireId,Planet->SystemId)) return Fail(EPaxCampaignError::Locked,"Das System muss zuerst aufgeklaert werden.");
    if (!IsColonizationFrontier(EmpireId,Planet->SystemId)) return Fail(EPaxCampaignError::NoRoute,"Neue Kolonien muessen in einem eigenen oder direkt benachbarten System liegen.");
    if (!Ship || Ship->OwnerEmpireId!=EmpireId) return Fail(EPaxCampaignError::NotOwner,"Kein eigenes Kolonieschiff.");
    if (ShipJob(State,ColonyShipId)) return Fail(EPaxCampaignError::Busy,"Die Arche wird bereits in der Werft umgebaut.");
    const auto* Design=FindDesign(Ship->DesignId,Ship->DesignRevision);
    if ((Design->HullId!=1 && FPaxCampaignCatalog::Hull(Design->HullId)->Key!="sh_kolonie" && FPaxCampaignCatalog::Hull(Design->HullId)->Key!="sh_org_samenkapsel" && FPaxCampaignCatalog::Hull(Design->HullId)->Key!="sh_kri_garten") || Ship->Hull<=0 || Ship->SystemId!=Planet->SystemId || Ship->TransitTicks || Ship->BattleId) return Fail(EPaxCampaignError::InvalidTarget,"Eine einsatzbereite Arche muss am Planeten liegen.");
    if(State.Setup.bExpandedCatalog) {
        int Colonies=0;for(const auto& P:State.Planets)if(P.OwnerEmpireId==EmpireId&&!P.bDestroyed)++Colonies;
        if(Colonies>=1+GetEffectiveStat(EmpireId,"verwaltung"))return Fail(EPaxCampaignError::Locked,"Die Verwaltungskapazitaet reicht fuer keine weitere Kolonie.");
        const bool Vacuum=GetEffectiveStat(EmpireId,"vakuumUeberleben",-1)>0;
        const int Class=Vacuum&&Planet->TypeId==0?1:GetColonyClassRequirement(PlanetId);
        if(Class>GetEffectiveStat(EmpireId,"kolonieKlasse",-1))return Fail(EPaxCampaignError::Locked,"Die erforschte Kolonietechnik reicht fuer diese Planetklasse nicht.");
    }
    return {};
}
FPaxCampaignResult FPaxCampaign::DoColonize(int32_t EmpireId,int32_t PlanetId,int32_t ColonyShipId)
{
    auto Result=CanColonize(EmpireId,PlanetId,ColonyShipId); if (!Result) return Result;
    auto* Planet=Find(State.Planets,PlanetId); Planet->OwnerEmpireId=EmpireId; Planet->Population=3; InvalidateDerivedStats();
    auto* Ship=Find(State.Ships,ColonyShipId); Ship->Hull=0; ClearNavigation(*Ship); AdvanceFleets();Emit(EPaxCampaignEventKind::Colonized,EmpireId,PlanetId,Planet->SystemId);
    return {EPaxCampaignError::None,{},PlanetId};
}
FPaxCampaignResult FPaxCampaign::CanCommand(const FPaxCampaignCommand& C) const
{
    if (IsFleetRouteCommand(C.Kind)) return CanFleetRouteCommand(C);
    if(C.Kind==EPaxCampaignCommandKind::FleetAssign || C.Kind==EPaxCampaignCommandKind::FleetTactic || C.Kind==EPaxCampaignCommandKind::DefendOrbit)return CanFleetCommand(C);
    if(C.Kind==EPaxCampaignCommandKind::ResearchControl)return CanResearchControl(C);
    if(C.Kind==EPaxCampaignCommandKind::Ability)return CanAbility(C);
    if(!C.ShipIds.empty()) return ApplyShipGroup(C,nullptr);
    switch(C.Kind)
    {
    case EPaxCampaignCommandKind::Research: return CanResearch(C.EmpireId,C.DefinitionId);
    case EPaxCampaignCommandKind::Building: return CanBuilding(C.EmpireId,C.PlanetId,C.DefinitionId);
    case EPaxCampaignCommandKind::CancelJob: return CanCancelJob(C.EmpireId,C.DefinitionId);
    case EPaxCampaignCommandKind::ColonyAutoBuild: return CanColonyAutoBuild(C.EmpireId,C.PlanetId,C.DefinitionId);
    case EPaxCampaignCommandKind::ColonyAutoBuildFocus: return CanColonyAutoBuildFocus(C.EmpireId,C.PlanetId,C.DefinitionId);
    case EPaxCampaignCommandKind::AutoExplore: return CanAutoExplore(C.EmpireId,C.ShipId,C.DefinitionId);
    case EPaxCampaignCommandKind::Design: return CanDesign(C.EmpireId,C.Name,C.HullId,C.CoreId,C.ModuleIds,C.DesignId);
    case EPaxCampaignCommandKind::Ship: return CanShip(C.EmpireId,C.PlanetId,C.DesignId,C.Revision);
    case EPaxCampaignCommandKind::Refit: return CanRefit(C.EmpireId,C.PlanetId,C.ShipId,C.DesignId,C.Revision);
    case EPaxCampaignCommandKind::Move: return CanMove(C.EmpireId,C.ShipId,C.DestinationSystemId);
    case EPaxCampaignCommandKind::Navigate: return CanNavigate(C.EmpireId,C.ShipId,C.X,C.Y,C.PlanetId,C.DestinationSystemId);
    case EPaxCampaignCommandKind::Attack: return CanAttack(C.EmpireId,C.ShipId,C.TargetShipId);
    case EPaxCampaignCommandKind::Colonize: return CanColonize(C.EmpireId,C.PlanetId,C.ShipId);
    case EPaxCampaignCommandKind::SiegePlanet: return CanSiegePlanet(C.EmpireId,C.ShipId,C.PlanetId);
    case EPaxCampaignCommandKind::CeasePlanetAssault: return CanCeasePlanetAssault(C.EmpireId,C.ShipId,C.PlanetId);
    case EPaxCampaignCommandKind::EscortShip: return CanEscortShip(C.EmpireId,C.ShipId,C.TargetShipId,C.DefinitionId);
    case EPaxCampaignCommandKind::Salvage: return CanSalvage(C);
    case EPaxCampaignCommandKind::Discovery: return CanDiscovery(C);
    case EPaxCampaignCommandKind::FrontierSector: return CanFrontierSector(C);
    case EPaxCampaignCommandKind::FreePort: return CanFreePort(C);
    case EPaxCampaignCommandKind::DecisionEvent: return CanDecisionEvent(C);
    case EPaxCampaignCommandKind::AutoResolve: return CanAutoResolveBattle(C.EmpireId,C.BattleId);
    default: { FPaxCampaign Copy=*this; return Copy.ApplyCommand(C); }
    }
}
FPaxCampaignResult FPaxCampaign::ApplyShipGroup(const FPaxCampaignCommand& C,FPaxCampaign* Output) const
{
    if(C.ShipIds.size()>MaxCommandShips) return Fail(EPaxCampaignError::LimitExceeded,"Hoechstens 64 Schiffe pro Gruppenbefehl.");
    if(!GroupKind(C.Kind)) return Fail(EPaxCampaignError::InvalidTarget,"Dieser Befehl unterstuetzt keine Schiffsgruppe.");
    if(C.Kind==EPaxCampaignCommandKind::Tactic && C.Tactic==EPaxCampaignTactic::KeepRange)
        return Fail(EPaxCampaignError::InvalidTarget,"Distanzhalten erfordert ein einzelnes Schiff.");
    std::set<int32_t> Ids;
    for(int32_t Id:C.ShipIds) if(Id<=0 || !Ids.insert(Id).second) return Fail(EPaxCampaignError::InvalidTarget,"Doppelte oder ungueltige Schiffsauswahl.");
    if (C.Kind==EPaxCampaignCommandKind::SiegePlanet && std::none_of(Ids.begin(),Ids.end(),[&](int32_t Id){return CanSiegePlanet(C.EmpireId,Id,C.PlanetId).Ok();}))
        return CanSiegePlanet(C.EmpireId,*Ids.begin(),C.PlanetId);
    FPaxCampaign Candidate=*this; FPaxCampaignCommand Single=C;Single.ShipIds.clear();
    int32_t FormationIndex=0;
    for(int32_t Id:Ids) {
        Single.ShipId=Id;
        Single.Kind=C.Kind;
        if (C.Kind==EPaxCampaignCommandKind::SiegePlanet && CanSiegePlanet(C.EmpireId,Id,C.PlanetId).Error==EPaxCampaignError::InvalidDesign)
            Single.Kind=EPaxCampaignCommandKind::Navigate; // Unarmed escorts approach the same orbit.
        if(State.Setup.bExpandedCatalog && C.Kind==EPaxCampaignCommandKind::Navigate && !C.PlanetId) {
            auto* S=Find(Candidate.State.Ships,Id);
            if(!S) return Candidate.CanCommand(Single);
            const double Spacing=State.Setup.PhysicalWorldVersion==1?1.0:350.0;
            const double Angle=FormationIndex*2.39996322972865332,Radius=FormationIndex==0?0:Spacing*std::sqrt(static_cast<double>(FormationIndex));
            S->FormationOffsetX=static_cast<int32_t>(std::llround(std::cos(Angle)*Radius));S->FormationOffsetY=static_cast<int32_t>(std::llround(std::sin(Angle)*Radius));
            Single.X=C.X+S->FormationOffsetX;Single.Y=C.Y+S->FormationOffsetY;
        }
        if(State.Setup.FreeTravelVersion==1 && C.Kind==EPaxCampaignCommandKind::BattleMove &&
            C.X>=-12000 && C.X<=12000 && C.Y>=-12000 && C.Y<=12000)
        {
            const double Angle=FormationIndex*2.39996322972865332;
            const double Radius=420.0*std::sqrt(static_cast<double>(FormationIndex));
            Single.X=std::clamp(C.X+static_cast<int32_t>(std::llround(std::cos(Angle)*Radius)),-12000,12000);
            Single.Y=std::clamp(C.Y+static_cast<int32_t>(std::llround(std::sin(Angle)*Radius)),-12000,12000);
        }
        auto Result=Candidate.ApplyCommandCore(Single);if(!Result)return Result;
        if(State.Setup.bExpandedCatalog&&C.Kind==EPaxCampaignCommandKind::Move) {
            auto* S=Find(Candidate.State.Ships,Id);const int Capacity=std::max(1,static_cast<int>(GetEffectiveStat(C.EmpireId,"sprungFlottengroesse",-1)));
            const int Delay=(FormationIndex/Capacity)*4;S->TransitTicks+=Delay;S->TransitTotalTicks+=Delay;
        }
        ++FormationIndex;
    }
    if(Output) Output->State=std::move(Candidate.State);
    return {};
}
FPaxCampaignTravelPreview FPaxCampaign::PreviewTravel(const FPaxCampaignCommand& Command) const
{
    FPaxCampaignTravelPreview Preview;
    if (Command.Kind != EPaxCampaignCommandKind::Move && Command.Kind != EPaxCampaignCommandKind::Navigate &&
        Command.Kind != EPaxCampaignCommandKind::Attack && Command.Kind != EPaxCampaignCommandKind::SiegePlanet)
    {
        Preview.Result = Fail(EPaxCampaignError::InvalidTarget, "Dieser Befehl hat keine Sprungvorschau.");
        return Preview;
    }

    // Use the same admission, per-ship effects and atomic group staging as the actual order.
    FPaxCampaign Candidate;
    if (Command.ShipIds.empty())
    {
        Candidate = *this;
        Preview.Result = Candidate.ApplyCommand(Command);
    }
    else
    {
        Preview.Result = ApplyShipGroup(Command, &Candidate);
    }
    if (!Preview.Result) return Preview;

    Preview.EnergyBefore = FindEmpire(Command.EmpireId)->Stock.Energy;
    Preview.TotalEnergyCost = Preview.EnergyBefore - Candidate.FindEmpire(Command.EmpireId)->Stock.Energy;
    auto ShipIds = Command.ShipIds;
    if (ShipIds.empty()) ShipIds.push_back(Command.ShipId);
    std::sort(ShipIds.begin(), ShipIds.end()); // Same order as formation admission.
    Preview.Ships.reserve(ShipIds.size());
    for (const int32_t Id : ShipIds)
    {
        const auto& Before = *FindShip(Id);
        const auto& After = *Candidate.FindShip(Id);
        FPaxCampaignShipTravelPreview Ship;
        Ship.ShipId = Id;
        Ship.OriginSystemId = Before.SystemId;
        Ship.DestinationSystemId = After.TransitTicks ? After.DestinationSystemId : After.SystemId;
        Ship.Distance = GalaxyDistance(*FindSystem(Ship.OriginSystemId), *FindSystem(Ship.DestinationSystemId));
        Ship.FuelBefore = Before.Fuel;
        Ship.FuelAfter = After.Fuel;
        Ship.FuelCost = Ship.FuelBefore - Ship.FuelAfter;
        Ship.TransitTicks = After.TransitTicks;
        Ship.bSuppliedAtOrigin = IsShipSupplied(Id);
        Ship.bDestinationHasSupply = Candidate.IsSystemSupplied(Command.EmpireId, Ship.DestinationSystemId);
        Preview.TotalFuelCost += Ship.FuelCost;
        Preview.SlowestTransitTicks = std::max(Preview.SlowestTransitTicks, Ship.TransitTicks);
        Preview.Ships.push_back(Ship);
    }
    return Preview;
}

FPaxCampaignResult FPaxCampaign::ApplyCommand(const FPaxCampaignCommand& C)
{
    if (IsFleetRouteCommand(C.Kind)) return DoFleetRouteCommand(C);
    const auto Result = ApplyCommandCore(C);
    if (Result && (State.Setup.FleetRoutingVersion == 1 || State.Setup.FreeTravelVersion == 1)) OverrideFleetRoutes(C);
    return Result;
}

FPaxCampaignResult FPaxCampaign::ApplyCommandCore(const FPaxCampaignCommand& C)
{
    if(C.Kind==EPaxCampaignCommandKind::FleetAssign || C.Kind==EPaxCampaignCommandKind::FleetTactic || C.Kind==EPaxCampaignCommandKind::DefendOrbit)return DoFleetCommand(C);
    if(C.Kind==EPaxCampaignCommandKind::ResearchControl)return DoResearchControl(C);
    if(C.Kind==EPaxCampaignCommandKind::Ability)return DoAbility(C);
    if(!C.ShipIds.empty()) return ApplyShipGroup(C,this);
    switch(C.Kind)
    {
    case EPaxCampaignCommandKind::Research: return DoResearch(C.EmpireId,C.DefinitionId);
    case EPaxCampaignCommandKind::Building: return DoBuilding(C.EmpireId,C.PlanetId,C.DefinitionId);
    case EPaxCampaignCommandKind::CancelJob: return DoCancelJob(C.EmpireId,C.DefinitionId);
    case EPaxCampaignCommandKind::ColonyAutoBuild: return DoColonyAutoBuild(C.EmpireId,C.PlanetId,C.DefinitionId);
    case EPaxCampaignCommandKind::ColonyAutoBuildFocus: return DoColonyAutoBuildFocus(C.EmpireId,C.PlanetId,C.DefinitionId);
    case EPaxCampaignCommandKind::AutoExplore: return DoAutoExplore(C.EmpireId,C.ShipId,C.DefinitionId);
    case EPaxCampaignCommandKind::Design: return DoDesign(C.EmpireId,C.Name,C.HullId,C.CoreId,C.ModuleIds,C.DesignId);
    case EPaxCampaignCommandKind::Ship: return DoShip(C.EmpireId,C.PlanetId,C.DesignId,C.Revision);
    case EPaxCampaignCommandKind::Refit: return DoRefit(C.EmpireId,C.PlanetId,C.ShipId,C.DesignId,C.Revision);
    case EPaxCampaignCommandKind::Move: return DoMove(C.EmpireId,C.ShipId,C.DestinationSystemId);
    case EPaxCampaignCommandKind::Navigate: return DoNavigate(C.EmpireId,C.ShipId,C.X,C.Y,C.PlanetId,C.DestinationSystemId);
    case EPaxCampaignCommandKind::Attack: return DoAttack(C.EmpireId,C.ShipId,C.TargetShipId);
    case EPaxCampaignCommandKind::Colonize: return DoColonize(C.EmpireId,C.PlanetId,C.ShipId);
    case EPaxCampaignCommandKind::SiegePlanet: return DoSiegePlanet(C.EmpireId,C.ShipId,C.PlanetId);
    case EPaxCampaignCommandKind::CeasePlanetAssault: return DoCeasePlanetAssault(C.EmpireId,C.ShipId,C.PlanetId);
    case EPaxCampaignCommandKind::EscortShip: return DoEscortShip(C.EmpireId,C.ShipId,C.TargetShipId,C.DefinitionId);
    case EPaxCampaignCommandKind::Salvage: return DoSalvage(C);
    case EPaxCampaignCommandKind::Discovery: return DoDiscovery(C);
    case EPaxCampaignCommandKind::FrontierSector: return DoFrontierSector(C);
    case EPaxCampaignCommandKind::FreePort: return DoFreePort(C);
    case EPaxCampaignCommandKind::DecisionEvent: return DoDecisionEvent(C);
    case EPaxCampaignCommandKind::AutoResolve: return AutoResolveFromCommand(C);
    case EPaxCampaignCommandKind::Tactic: return DoTactic(C.EmpireId,C.ShipId,C.Tactic);
    case EPaxCampaignCommandKind::Target: return DoTarget(C.EmpireId,C.ShipId,C.TargetShipId);
    case EPaxCampaignCommandKind::BattleMove: return DoBattleMove(C.EmpireId,C.ShipId,C.X,C.Y);
    case EPaxCampaignCommandKind::Retreat: return DoRetreat(C.EmpireId,C.ShipId);
    default: return Fail(EPaxCampaignError::UnknownDefinition,"Unbekannter Befehl.");
    }
}
void FPaxCampaign::AdvanceTicks(uint32_t Count)
{ if (!State.bActive) return; for (uint32_t I=0; I<Count && State.Tick<1000000000000ull; ++I) AdvanceOneTick(); }
void FPaxCampaign::UpdateSystemDiscovery()
{
    if(!State.bActive||State.Setup.GalaxyFogOfWarVersion!=1)return;
    const auto Reveal=[this](int32_t EmpireId,int32_t SystemId)
    {
        if(EmpireId<0||EmpireId>=8||!FindEmpire(EmpireId))return;
        if(auto* System=Find(State.Systems,SystemId))System->DiscoveredEmpiresMask|=static_cast<uint8_t>(1u<<EmpireId);
    };
    for(const auto& Planet:State.Planets)
        if(!Planet.bDestroyed&&Planet.OwnerEmpireId>=0)Reveal(Planet.OwnerEmpireId,Planet.SystemId);
    for(const auto& Ship:State.Ships)
        if(Ship.Hull>0&&!Ship.TransitTicks)Reveal(Ship.OwnerEmpireId,Ship.SystemId);
}
void FPaxCampaign::RevealSystemAndNeighbors(int32_t EmpireId,int32_t SystemId)
{
    if(!State.bActive||State.Setup.GalaxyFogOfWarVersion!=1)return;
    if(EmpireId<0||EmpireId>=8||!FindEmpire(EmpireId)||!Find(State.Systems,SystemId))return;
    const auto Reveal=[this,EmpireId](int32_t Id)
    {
        if(auto* System=Find(State.Systems,Id))System->DiscoveredEmpiresMask|=static_cast<uint8_t>(1u<<EmpireId);
    };
    Reveal(SystemId);
    for(int32_t Neighbor:GetNeighborSystemIds(SystemId))Reveal(Neighbor);
}
void FPaxCampaign::AdvanceOneTick()
{
    ++State.Tick;
    if(State.Setup.bExpandedCatalog)AdvanceExpandedResearch();
    else for (auto& Empire : State.Empires)
    {
        if (!Empire.ResearchTechId || Empire.Stock.Research<=0) continue;
        --Empire.Stock.Research; ++Empire.ResearchProgress;
        if (Empire.ResearchProgress>=FPaxCampaignCatalog::Tech(Empire.ResearchTechId)->ResearchCost)
        {
            const int32_t Id=Empire.ResearchTechId; Empire.CompletedTechIds.push_back(Id);
            Empire.ResearchTechId=Empire.ResearchProgress=0; Emit(EPaxCampaignEventKind::ResearchCompleted,Empire.Id,Id);
        }
    }
    bool bBuildingCompleted=false;
    for (size_t I=0; I<State.Jobs.size();)
    {
        auto& Job=State.Jobs[I]; auto* Ship=Job.Kind==EPaxCampaignJobKind::Refit ? Find(State.Ships,Job.ShipId):nullptr;
        if (Ship && Ship->Hull>0 && Ship->BattleId) { ++I; continue; }
        if(State.Setup.bExpandedCatalog&&Job.Kind!=EPaxCampaignJobKind::Building&&!HasShipyard(Job.OwnerEmpireId,Job.PlanetId)){++I;continue;}
        if(State.Setup.ColonyManagementVersion==1&&Job.Kind==EPaxCampaignJobKind::Building)
        {
            bool bQueued=false;
            for(size_t K=0;K<I;++K) if(State.Jobs[K].PlanetId==Job.PlanetId&&State.Jobs[K].Kind==EPaxCampaignJobKind::Building){bQueued=true;break;}
            if(bQueued){++I;continue;}
        }
        int32_t Progress=1;
        if(State.Setup.bExpandedCatalog) {
            const int64_t Bonus=GetEffectiveStat(Job.OwnerEmpireId,"produktionBonus",Job.PlanetId)+(Job.Kind==EPaxCampaignJobKind::Building?0:GetEffectiveStat(Job.OwnerEmpireId,"werftBonus",Job.PlanetId));
            Job.ProgressRemainder+=std::max<int64_t>(1,(100+Bonus)*(10+GetEffectiveStat(Job.OwnerEmpireId,"produktion",Job.PlanetId))/10);
            Progress=static_cast<int32_t>(Job.ProgressRemainder/100);Job.ProgressRemainder%=100;
        }
        Job.RemainingTicks-=Progress;
        if (Job.RemainingTicks>0) { ++I; continue; }
        const auto Done=Job; const auto* Planet=FindPlanet(Done.PlanetId);
        if (Done.Kind==EPaxCampaignJobKind::Building)
        {
            auto* P=Find(State.Planets,Done.PlanetId); bool Found=false;
            if(const auto* Canon=FPaxResearchCatalog::Building(Done.DefinitionId))
            {
                const auto Family=BuildingFamily(Canon->Key);
                for(auto& Other:State.Planets)if(Other.Id==P->Id||(Canon->Scope==EPaxResearchBuildingScope::System&&Other.SystemId==P->SystemId))
                    Other.Buildings.erase(std::remove_if(Other.Buildings.begin(),Other.Buildings.end(),[&](const auto& B){const auto* D=FPaxResearchCatalog::Building(B.TypeId);return D&&BuildingFamily(D->Key)==Family&&D->Tier<Canon->Tier;}),Other.Buildings.end());
            }
            for (auto& Building : P->Buildings) if (Building.TypeId==Done.DefinitionId) { ++Building.Level; Found=true; break; }
            if (!Found) P->Buildings.push_back({Done.DefinitionId,1});
            if (Done.DefinitionId==6) ++P->Population; InvalidateDerivedStats();
            bBuildingCompleted=true;
            Emit(EPaxCampaignEventKind::BuildingCompleted,Done.OwnerEmpireId,Done.DefinitionId,Planet->SystemId,Done.PlanetId,Done.Id);
        }
        else if (Done.Kind==EPaxCampaignJobKind::Ship)
        {
            AddShip(Done.OwnerEmpireId,Planet->SystemId,*FindDesign(Done.DesignId,Done.DesignRevision));
            Emit(EPaxCampaignEventKind::ShipCompleted,Done.OwnerEmpireId,State.Ships.back().Id,Planet->SystemId,Done.PlanetId,Done.Id);
        }
        else if (Ship && Ship->Hull>0)
        {
            const auto* Design=FindDesign(Done.DesignId,Done.DesignRevision);
            Ship->DesignId=Design->Id; Ship->DesignRevision=Design->Revision;
            Ship->MaxShield=GetDesignShield(*Design); Ship->Shield=std::min(Ship->Shield,Ship->MaxShield);
            Emit(EPaxCampaignEventKind::RefitCompleted,Done.OwnerEmpireId,Ship->Id,Planet->SystemId,Done.PlanetId,Done.Id);
        }
        State.Jobs.erase(State.Jobs.begin()+static_cast<std::ptrdiff_t>(I));
    }
    if(State.Setup.ColonyManagementVersion==1 && (bBuildingCompleted || State.Tick%EconomyPeriodTicks==0))
    {
        for(const auto& Planet:State.Planets)
        {
            if(!Planet.bAutoBuild || Planet.OwnerEmpireId<0 || Planet.bDestroyed) continue;
            if(const int32_t Id=ChooseAutoBuildBuilding(Planet.OwnerEmpireId,Planet.Id)) DoBuilding(Planet.OwnerEmpireId,Planet.Id,Id);
        }
    }
    for (auto& Ship : State.Ships)
    {
        if (Ship.Hull<=0 || Ship.TransitTicks<=0) continue;
        if (--Ship.TransitTicks==0)
        {
            Ship.SystemId=Ship.DestinationSystemId; Ship.DestinationSystemId=0; Ship.TransitTotalTicks=0;
            if(State.Setup.bExpandedCatalog) {
                const int64_t Error=100-std::clamp<int64_t>(GetEffectiveStat(Ship.OwnerEmpireId,"sprunggenauigkeit",-1),0,100);
                const int X=((Ship.Id*73)%201)-100,Y=((Ship.Id*97)%201)-100;
                Ship.LocalX=std::clamp(Ship.LocalX+static_cast<int32_t>(X*Error/100),-12000,12000);
                Ship.LocalY=std::clamp(Ship.LocalY+static_cast<int32_t>(Y*Error/100),-12000,12000);
            }
            if(State.Setup.SalvageVersion==1)ObserveSalvageSite(Ship.OwnerEmpireId,Ship.SystemId);
            RevealSystemAndNeighbors(Ship.OwnerEmpireId,Ship.SystemId);
            Emit(EPaxCampaignEventKind::Arrived,Ship.OwnerEmpireId,Ship.Id,Ship.SystemId);
        }
    }
    if(State.Setup.bExpandedCatalog) {AdvanceExpandedEconomy();if(State.Tick%EconomyPeriodTicks==0)AdvanceExpandedAI();}
    else if (State.Tick%EconomyPeriodTicks==0)
    {
        for (auto& Empire : State.Empires)
        {
            FPaxCampaignStock Income{4,2,1,2};
            for (const auto& Planet : State.Planets) if (Planet.OwnerEmpireId==Empire.Id)
                for (const auto& Building : Planet.Buildings) Add(Income,ScaleCost(FPaxCampaignCatalog::Building(Building.TypeId)->Income,Building.Level));
            const int32_t Economy=100+Modifier(Empire.Race,&FPaxCampaignTraitDefinition::EconomyPercent);
            Income.Energy=Income.Energy*Economy/100; Income.Alloys=Income.Alloys*Economy/100; Income.Influence=Income.Influence*Economy/100;
            Income.Research=Income.Research*(100+Modifier(Empire.Race,&FPaxCampaignTraitDefinition::ResearchPercent))/100;
            Add(Empire.Stock,Income);
        }
        for (const auto& Empire : State.Empires) if (Empire.bAI)
        {
            if (!Empire.ResearchTechId) for (int32_t Tech : {1,2,4,5,6,7,8,3,9})
                if (CanResearch(Empire.Id,Tech)) { DoResearch(Empire.Id,Tech); break; }
            int32_t HomeId=0, EnemySystem=0;
            for (const auto& Planet : State.Planets)
            {
                if (Planet.OwnerEmpireId==Empire.Id && !HomeId) HomeId=Planet.Id;
                if (Planet.OwnerEmpireId>=0 && Planet.OwnerEmpireId!=Empire.Id && !EnemySystem) EnemySystem=Planet.SystemId;
            }
            if (HomeId && Level(*FindPlanet(HomeId),5)==0 && CanBuilding(Empire.Id,HomeId,5)) DoBuilding(Empire.Id,HomeId,5);
            else if (HomeId && Empire.Stock.Alloys>=60)
                for (const auto& Design : State.Designs) if (Design.OwnerEmpireId==Empire.Id && Design.HullId==2 && CanShip(Empire.Id,HomeId,Design.Id,Design.Revision))
                    { DoShip(Empire.Id,HomeId,Design.Id,Design.Revision); break; }
            std::vector<int32_t> CombatShips;
            for (const auto& Ship : State.Ships) if (Ship.OwnerEmpireId==Empire.Id && Ship.Hull>0 && FindDesign(Ship.DesignId,Ship.DesignRevision)->HullId!=1)
                CombatShips.push_back(Ship.Id);
            if (State.Tick>=1200 && CombatShips.size()>=2 && EnemySystem) for (int32_t ShipId : CombatShips) if (CanMove(Empire.Id,ShipId,EnemySystem)) DoMove(Empire.Id,ShipId,EnemySystem);
        }
    }
    AdvanceFleets();AdvanceNavigation(); DetectBattles();
    AdvanceDiscoverySites();
    if (State.Setup.FleetRoutingVersion == 1) CaptureFleetRouteContacts();
    AdvanceBattles();
    AdvanceFrontierSectors();
    AdvanceFreePorts();
    AdvanceDecisionEvents();
    if(State.Setup.bExpandedCatalog)AdvanceAbilities();
    if(State.Setup.ResearchPacingVersion==1)AdvancePlanetSieges();
    AdvanceFleets();
        if(State.Setup.FleetRoutingVersion == 1 || State.Setup.FreeTravelVersion == 1) AdvanceFleetRoutes();
    UpdateSystemDiscovery();
    AdvanceAutoExplore();
    UpdateCampaignGoalWarning();
}
