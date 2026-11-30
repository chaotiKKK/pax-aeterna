#include "FPaxCampaignInternal.h"
#include <array>
#include <limits>
#include <set>
#include <map>
using namespace PaxCampaignInternal;

namespace
{
bool SetFleetFormation(FPaxCampaignShip& Ship,int32_t Row,bool Physical)
{
    const double Spacing=Physical?1.0:350.0;
    const double Angle=Row*2.39996322972865332,Radius=Row==0?0.0:Spacing*std::sqrt(static_cast<double>(Row));
    const int32_t X=static_cast<int32_t>(std::llround(std::cos(Angle)*Radius));
    const int32_t Y=static_cast<int32_t>(std::llround(std::sin(Angle)*Radius));
    const bool Changed=Ship.FormationOffsetX!=X||Ship.FormationOffsetY!=Y;
    Ship.FormationOffsetX=X;Ship.FormationOffsetY=Y;
    // A corrected saved defense orbit is a new destination, not an instant
    // relocation of an already-arrived ship. Normal navigation closes the gap.
    if(Changed&&Physical&&Ship.DefensePlanetId&&Ship.NavigationPlanetId==Ship.DefensePlanetId
        &&Ship.OrderKind==EPaxCampaignOrderKind::Navigate)Ship.bNavigationArrived=false;
    return Changed;
}

FPaxCampaignFleet* FindFleet(std::vector<FPaxCampaignFleet>& Fleets, int32_t EmpireId, int32_t Number)
{
    const auto Fleet = std::find_if(Fleets.begin(), Fleets.end(), [&](const auto& F) {
        return F.OwnerEmpireId == EmpireId && F.Number == Number;
    });
    return Fleet == Fleets.end() ? nullptr : &*Fleet;
}

FPaxCampaignCommand FleetRouteMove(const FPaxCampaignFleet& Fleet, int32_t Destination)
{
    FPaxCampaignCommand Move;
    Move.Kind = EPaxCampaignCommandKind::Move;
    Move.EmpireId = Fleet.OwnerEmpireId;
    Move.ShipIds = Fleet.ShipIds;
    Move.DestinationSystemId = Destination;
    return Move;
}

FPaxCampaignResult CanRallyForRoute(const FPaxCampaign& Game, const FPaxCampaignFleet& Fleet, int32_t SystemId)
{
    for (const int32_t Id : Fleet.ShipIds)
    {
        const auto* Ship = Game.FindShip(Id);
        if (!Ship || Ship->Hull <= 0 || Ship->OwnerEmpireId != Fleet.OwnerEmpireId)
            return Fail(EPaxCampaignError::NotOwner, "Die Flotte hat ungueltige Mitglieder.");
        if (Ship->BattleId) return Fail(EPaxCampaignError::InCombat, "Die Flotte ist im Gefecht.");
        if (Ship->TransitTicks) return Fail(EPaxCampaignError::Busy, "Die Flotte ist noch unterwegs.");
        if (Ship->SystemId != SystemId)
            return Fail(EPaxCampaignError::InvalidTarget, "Alle Schiffe muessen im Sammelsystem sein.");
    }
    return {};
}

bool IsFollowingRouteLeg(const FPaxCampaignShip& Ship, int32_t Origin, int32_t Destination)
{
    if (Ship.TransitTicks) return Ship.SystemId == Origin && Ship.DestinationSystemId == Destination;
    return Ship.SystemId == Destination;
}
}

const FPaxCampaignFleet* FPaxCampaign::GetFleet(int32_t EmpireId,int32_t Number) const
{for(const auto& F:State.Fleets)if(F.OwnerEmpireId==EmpireId&&F.Number==Number)return &F;return nullptr;}
EPaxCampaignRelation FPaxCampaign::GetRelation(int32_t EmpireA,int32_t EmpireB) const
{
    if(EmpireA==EmpireB)return EPaxCampaignRelation::Federation;
    for(const auto& R:State.Relations)if((R.EmpireA==EmpireA&&R.EmpireB==EmpireB)||(R.EmpireA==EmpireB&&R.EmpireB==EmpireA))return R.Level;
    return EPaxCampaignRelation::War;
}
bool FPaxCampaign::IsHostile(int32_t EmpireA,int32_t EmpireB) const
{return EmpireA!=EmpireB && GetRelation(EmpireA,EmpireB)<EPaxCampaignRelation::Contact;}
bool FPaxCampaign::IsSystemDiscovered(int32_t EmpireId,int32_t SystemId) const
{
    const auto* System=Find(State.Systems,SystemId);
    if(!System)return false;
    if(State.Setup.GalaxyFogOfWarVersion!=1)return true;
    return EmpireId>=0&&EmpireId<8&&(System->DiscoveredEmpiresMask&static_cast<uint8_t>(1u<<EmpireId))!=0;
}
std::vector<int32_t> FPaxCampaign::GetReachableSystemIds(int32_t EmpireId,int32_t SystemId) const
{
    if(!FindEmpire(EmpireId)||!Find(State.Systems,SystemId))return {};
    if(!State.Setup.bExpandedCatalog)return GetNeighborSystemIds(SystemId);
    const int32_t Range=std::clamp(static_cast<int32_t>(GetEffectiveStat(EmpireId,"sprungweite")),1,32);
    std::map<int32_t,int32_t> Distance;Distance[SystemId]=0;std::vector<int32_t> Queue{SystemId};
    for(size_t I=0;I<Queue.size();++I)
    {
        const int32_t From=Queue[I];if(Distance[From]>=Range)continue;
        for(int32_t To:GetNeighborSystemIds(From))if(!Distance.count(To)){Distance[To]=Distance[From]+1;Queue.push_back(To);}
    }
    if(GetEffectiveStat(EmpireId,"torvernetzung"))
    {
        const auto HasGate = [&](int32_t CandidateSystemId)
        {
            for (const auto& Planet : State.Planets)
            {
                if (Planet.SystemId != CandidateSystemId || Planet.OwnerEmpireId != EmpireId)
                {
                    continue;
                }
                for (const auto& Building : Planet.Buildings)
                {
                    const auto* Definition = FPaxResearchCatalog::Building(Building.TypeId);
                    if (Definition && (Definition->Key.find("sprungtor") != std::string::npos
                                       || Definition->Key.find("tornetz") != std::string::npos))
                    {
                        return true;
                    }
                }
            }
            return false;
        };
        if (HasGate(SystemId))
        {
            for (const auto& System : State.Systems)
            {
                if (System.Id != SystemId && HasGate(System.Id))
                {
                    Distance[System.Id] = 1;
                }
            }
        }
    }
    std::vector<int32_t> Out;for(const auto& D:Distance)if(D.first!=SystemId)Out.push_back(D.first);return Out;
}
FPaxCampaignResult FPaxCampaign::CanFleetCommand(const FPaxCampaignCommand& C) const
{
    auto R=ActiveEmpire(*this,C.EmpireId);if(!R)return R;
    if((C.DefinitionId<1||C.DefinitionId>9) && !(C.Kind==EPaxCampaignCommandKind::DefendOrbit&&C.DefinitionId==0))return Fail(EPaxCampaignError::InvalidTarget,"Flottennummer muss zwischen 1 und 9 liegen.");
    const auto* Fleet=GetFleet(C.EmpireId,C.DefinitionId);
    const auto& Ids=C.Kind==EPaxCampaignCommandKind::FleetAssign?C.ShipIds:(C.ShipIds.empty()&&Fleet?Fleet->ShipIds:C.ShipIds);
    if(Ids.empty()||Ids.size()>MaxCommandShips)return Fail(EPaxCampaignError::LimitExceeded,"Eine Flotte benoetigt 1 bis 64 eigene Schiffe.");
    std::set<int32_t> Unique;
    for(int32_t Id:Ids)
    {
        const auto* S=FindShip(Id);if(!S||S->Hull<=0||S->OwnerEmpireId!=C.EmpireId)return Fail(EPaxCampaignError::NotOwner,"Nur lebende eigene Schiffe zuweisen.");
        if(!Unique.insert(Id).second)return Fail(EPaxCampaignError::InvalidTarget,"Doppelte Schiffszuweisung.");
        if(C.Kind==EPaxCampaignCommandKind::DefendOrbit)
        {
            const auto* P=FindPlanet(C.PlanetId);
            if(!P||P->bDestroyed||P->OwnerEmpireId!=C.EmpireId)return Fail(EPaxCampaignError::NotOwner,"Verteidigung braucht einen eigenen Planeten.");
            R=CanNavigate(C.EmpireId,Id,0,0,C.PlanetId,P->SystemId);if(!R)return R;
        }
    }
    if(C.Tactic<EPaxCampaignTactic::Hold||C.Tactic>EPaxCampaignTactic::Shield)return Fail(EPaxCampaignError::InvalidTarget,"Unbekannte Flottentaktik.");
    return {};
}
FPaxCampaignResult FPaxCampaign::DoFleetCommand(const FPaxCampaignCommand& C)
{
    auto R=CanFleetCommand(C);if(!R)return R;
    const auto* Previous=GetFleet(C.EmpireId,C.DefinitionId);
    std::vector<int32_t> Ids=C.ShipIds.empty()&&Previous?Previous->ShipIds:C.ShipIds;
    std::sort(Ids.begin(),Ids.end());
    if(C.Kind==EPaxCampaignCommandKind::DefendOrbit&&C.DefinitionId==0)
    {
        int32_t Row=0;
        for(int32_t Id:Ids)
        {
            auto* Ship=Find(State.Ships,Id);
            if(State.Setup.PhysicalWorldVersion==1)SetFleetFormation(*Ship,Row,true);
            ++Row;DoNavigate(C.EmpireId,Id,0,0,C.PlanetId,FindPlanet(C.PlanetId)->SystemId);Ship->DefensePlanetId=C.PlanetId;
        }
        return {};
    }
    if(C.Kind==EPaxCampaignCommandKind::FleetAssign || !Previous)
    {
        for(auto& F:State.Fleets)if(F.OwnerEmpireId==C.EmpireId)
        {
            if (!F.Route.Waypoints.empty())
            {
                const bool RosterChanged = F.Number == C.DefinitionId
                    ? !std::is_permutation(F.ShipIds.begin(), F.ShipIds.end(), Ids.begin(), Ids.end())
                    : std::any_of(Ids.begin(), Ids.end(), [&](int32_t Id) { return Contains(F.ShipIds, Id); });
                if (RosterChanged) F.Route = {};
            }
            F.ShipIds.erase(std::remove_if(F.ShipIds.begin(),F.ShipIds.end(),[&](int32_t Id){return Contains(Ids,Id);}),F.ShipIds.end());
        }
        auto It=std::find_if(State.Fleets.begin(),State.Fleets.end(),[&](const auto& F){return F.OwnerEmpireId==C.EmpireId&&F.Number==C.DefinitionId;});
        if(It==State.Fleets.end()){State.Fleets.push_back({C.DefinitionId,C.EmpireId,Ids,C.Tactic,0});}
        else It->ShipIds=Ids;
    }
    auto It=std::find_if(State.Fleets.begin(),State.Fleets.end(),[&](const auto& F){return F.OwnerEmpireId==C.EmpireId&&F.Number==C.DefinitionId;});
    if(C.Kind==EPaxCampaignCommandKind::FleetTactic)It->Tactic=C.Tactic;
    if(C.Kind==EPaxCampaignCommandKind::DefendOrbit)It->DefensePlanetId=C.PlanetId;
    int32_t Row=0;
    for(int32_t Id:It->ShipIds)
    {
        auto* S=Find(State.Ships,Id);S->Tactic=It->Tactic;
        if(C.Kind==EPaxCampaignCommandKind::FleetTactic)S->EscortTargetShipId=0;
        SetFleetFormation(*S,Row,State.Setup.PhysicalWorldVersion==1);++Row;
        if(C.Kind==EPaxCampaignCommandKind::DefendOrbit)
        {DoNavigate(C.EmpireId,Id,0,0,C.PlanetId,FindPlanet(C.PlanetId)->SystemId);S->DefensePlanetId=C.PlanetId;}
    }
    State.Fleets.erase(std::remove_if(State.Fleets.begin(),State.Fleets.end(),[](const auto& F){return F.ShipIds.empty();}),State.Fleets.end());
    return {EPaxCampaignError::None,{},C.DefinitionId};
}
void FPaxCampaign::AdvanceFleets()
{
    for(auto& F:State.Fleets)
    {
        const size_t PreviousSize = F.ShipIds.size();
        F.ShipIds.erase(std::remove_if(F.ShipIds.begin(),F.ShipIds.end(),[&](int32_t Id){const auto* S=FindShip(Id);return !S||S->Hull<=0||S->OwnerEmpireId!=F.OwnerEmpireId;}),F.ShipIds.end());
        if (F.ShipIds.size() != PreviousSize && !F.Route.Waypoints.empty() && F.Route.StopReason == EPaxFleetRouteStopReason::None)
            F.Route.StopReason = EPaxFleetRouteStopReason::Interrupted;
        if(F.DefensePlanetId)
        {
            const auto* P=FindPlanet(F.DefensePlanetId);
            if(!P||P->bDestroyed||P->OwnerEmpireId!=F.OwnerEmpireId){F.DefensePlanetId=0;continue;}
            int32_t Row=0;
            for(int32_t Id:F.ShipIds)
            {
                auto* S=Find(State.Ships,Id);
                const bool Defending=S->DefensePlanetId==P->Id&&S->NavigationPlanetId==P->Id&&S->OrderKind==EPaxCampaignOrderKind::Navigate;
                const bool Changed=State.Setup.PhysicalWorldVersion==1&&(Defending||S->OrderKind==EPaxCampaignOrderKind::None)
                    &&SetFleetFormation(*S,Row,true);
                ++Row;
                if(!S->BattleId&&!S->TransitTicks&&S->SystemId==P->SystemId&&(S->OrderKind==EPaxCampaignOrderKind::None||(Changed&&Defending)))
                {DoNavigate(F.OwnerEmpireId,S->Id,0,0,P->Id,P->SystemId);S->DefensePlanetId=P->Id;}
            }
        }
    }
    State.Fleets.erase(std::remove_if(State.Fleets.begin(),State.Fleets.end(),[](const auto& F){return F.ShipIds.empty();}),State.Fleets.end());
    for(auto& S:State.Ships)if(S.DefensePlanetId&&S.Hull>0&&!S.TransitTicks&&!S.BattleId&&S.OrderKind==EPaxCampaignOrderKind::None)
    {
        const auto* P=FindPlanet(S.DefensePlanetId);
        if(!P||P->bDestroyed||P->OwnerEmpireId!=S.OwnerEmpireId){S.DefensePlanetId=0;continue;}
        if(P->SystemId==S.SystemId)DoNavigate(S.OwnerEmpireId,S.Id,0,0,P->Id,P->SystemId);
    }
}

FPaxCampaignResult FPaxCampaign::CanFleetRouteCommand(const FPaxCampaignCommand& Command) const
{
    const auto Active = ActiveEmpire(*this, Command.EmpireId);
    if (!Active) return Active;
    if (State.Setup.FleetRoutingVersion != 1 &&
        (State.Setup.FreeTravelVersion != 1 || Command.Kind == EPaxCampaignCommandKind::FleetRouteSet))
        return Fail(EPaxCampaignError::Locked, "Flottenrouten sind in diesem Kampagnenprofil nicht verfuegbar.");
    if (Command.DefinitionId < 1 || Command.DefinitionId > 9)
        return Fail(EPaxCampaignError::InvalidTarget, "Flottennummer muss zwischen 1 und 9 liegen.");
    const auto* Fleet = GetFleet(Command.EmpireId, Command.DefinitionId);
    if (!Fleet || Fleet->ShipIds.empty()) return Fail(EPaxCampaignError::NotOwner, "Keine eigene Flotte in diesem Slot.");

    if (Command.Kind == EPaxCampaignCommandKind::FleetRouteSet)
    {
        if (Command.ShipIds.size() > MaxCommandShips || Command.WaypointSystemIds.size() > MaxFleetRouteWaypoints)
            return Fail(EPaxCampaignError::LimitExceeded, "Flottenrouten erlauben hoechstens acht Etappen und 64 Schiffe.");
        if (Command.WaypointSystemIds.size() < 2)
            return Fail(EPaxCampaignError::InvalidTarget, "Mindestens zwei Wegpunkte auswaehlen.");
        if (!std::is_permutation(Command.ShipIds.begin(), Command.ShipIds.end(), Fleet->ShipIds.begin(), Fleet->ShipIds.end()))
            return Fail(EPaxCampaignError::InvalidTarget, "Die Flottenauswahl hat sich geaendert. Gesamte Flotte auswaehlen.");
        if (FindEmpire(Command.EmpireId)->bAI)
            return Fail(EPaxCampaignError::NotOwner, "Die Flotte steht unter KI-Kommando.");
        const auto* Lead = FindShip(Fleet->ShipIds.front());
        if (!Lead) return Fail(EPaxCampaignError::NotOwner, "Die Flotte hat ungueltige Mitglieder.");
        const auto Rally = CanRallyForRoute(*this, *Fleet, Lead->SystemId);
        if (!Rally) return Rally;

        int32_t Origin = Lead->SystemId;
        for (const int32_t Destination : Command.WaypointSystemIds)
        {
            if (!FindSystem(Destination) || Destination == Origin)
                return Fail(EPaxCampaignError::InvalidTarget, "Die Route enthaelt einen ungueltigen Wegpunkt.");
            if (!Contains(GetReachableSystemIds(Command.EmpireId, Origin), Destination))
                return Fail(EPaxCampaignError::NoRoute, "Eine Etappe liegt ausserhalb der erforschten Sprungweite.");
            Origin = Destination;
        }
        return CanCommand(FleetRouteMove(*Fleet, Command.WaypointSystemIds.front()));
    }

    if (!Command.ShipIds.empty() || !Command.WaypointSystemIds.empty())
        return Fail(EPaxCampaignError::InvalidTarget, "Zum Fortsetzen oder Abbrechen nur die Flotte angeben.");
    if (Command.Kind == EPaxCampaignCommandKind::FleetRouteCancel) return {};
    const auto& Route = Fleet->Route;
    if (Route.Waypoints.empty() || Route.StopReason == EPaxFleetRouteStopReason::None)
        return Fail(EPaxCampaignError::InvalidTarget, "Diese Flotte hat keine angehaltene Route.");
    if (FindEmpire(Command.EmpireId)->bAI)
        return Fail(EPaxCampaignError::NotOwner, "Die Flotte steht unter KI-Kommando.");
    if (Route.bLegInProgress) return Fail(EPaxCampaignError::Busy, "Die Flotte muss die laufende Etappe erst beenden.");
    const auto Rally = CanRallyForRoute(*this, *Fleet, Route.LastRallySystemId);
    if (!Rally) return Rally;
    if (static_cast<size_t>(Route.NextWaypointIndex) >= Route.Waypoints.size()) return {};
    return CanCommand(FleetRouteMove(*Fleet, Route.Waypoints[Route.NextWaypointIndex].SystemId));
}

FPaxCampaignResult FPaxCampaign::DoFleetRouteCommand(const FPaxCampaignCommand& Command)
{
    const auto Gate = CanFleetRouteCommand(Command);
    if (!Gate) return Gate;
    auto& Fleet = *FindFleet(State.Fleets, Command.EmpireId, Command.DefinitionId);
    auto& Route = Fleet.Route;
    if (Command.Kind == EPaxCampaignCommandKind::FleetRouteCancel)
    {
        Route = {};
        return {EPaxCampaignError::None, {}, Fleet.Number};
    }

    if (Command.Kind == EPaxCampaignCommandKind::FleetRouteSet)
    {
        Route = {};
        Route.LastRallySystemId = FindShip(Fleet.ShipIds.front())->SystemId;
        for (const int32_t SystemId : Command.WaypointSystemIds) Route.Waypoints.push_back({SystemId});
    }
    else if (static_cast<size_t>(Route.NextWaypointIndex) == Route.Waypoints.size())
    {
        Route = {};
        return {EPaxCampaignError::None, {}, Fleet.Number};
    }
    Route.StopReason = EPaxFleetRouteStopReason::None;
    // The accepted route replaces local navigation and orbit defence before the first tick.
    Fleet.DefensePlanetId = 0;
    for (const int32_t Id : Fleet.ShipIds)
    {
        auto& Ship = *Find(State.Ships, Id);
        Ship.DefensePlanetId = 0;
        ClearNavigation(Ship);
    }
    return {EPaxCampaignError::None, {}, Fleet.Number};
}

void FPaxCampaign::OverrideFleetRoutes(const FPaxCampaignCommand& Command)
{
    switch (Command.Kind)
    {
    case EPaxCampaignCommandKind::Move:
    case EPaxCampaignCommandKind::Navigate:
    case EPaxCampaignCommandKind::Attack:
    case EPaxCampaignCommandKind::SiegePlanet:
    case EPaxCampaignCommandKind::Refit:
    case EPaxCampaignCommandKind::Retreat:
    case EPaxCampaignCommandKind::DefendOrbit:
        break;
    default:
        return;
    }

    for (auto& Fleet : State.Fleets)
    {
        if (Fleet.OwnerEmpireId != Command.EmpireId || Fleet.Route.Waypoints.empty()) continue;
        const bool Affected = Command.Kind == EPaxCampaignCommandKind::DefendOrbit && Command.DefinitionId != 0
            ? Fleet.Number == Command.DefinitionId
            : std::any_of(Fleet.ShipIds.begin(), Fleet.ShipIds.end(), [&](int32_t Id) {
                return Command.ShipIds.empty() ? Command.ShipId == Id : Contains(Command.ShipIds, Id);
            });
        if (Affected) Fleet.Route = {};
    }
}

void FPaxCampaign::CaptureFleetRouteContacts()
{
    for (auto& Fleet : State.Fleets)
    {
        if (Fleet.Route.Waypoints.empty()) continue;
        const bool Contact = std::any_of(Fleet.ShipIds.begin(), Fleet.ShipIds.end(), [&](int32_t Id) {
            const auto* Ship = FindShip(Id);
            return Ship && Ship->BattleId;
        });
        if (Contact) Fleet.Route.StopReason = EPaxFleetRouteStopReason::EnemyContact;
    }
}

void FPaxCampaign::AdvanceFleetRoutes()
{
    std::array<std::pair<int32_t, int32_t>, 18> Keys;
    size_t Count = 0;
    for (const auto& Fleet : State.Fleets)
        if (!Fleet.Route.Waypoints.empty()) Keys[Count++] = {Fleet.OwnerEmpireId, Fleet.Number};
    std::sort(Keys.begin(), Keys.begin() + Count);
    for (size_t Index = 0; Index < Count; ++Index)
    {
        const auto [EmpireId, Number] = Keys[Index];
        auto& Fleet = *FindFleet(State.Fleets, EmpireId, Number);
        auto& Route = Fleet.Route;
        if (Route.bLegInProgress)
        {
            const int32_t Destination = Route.Waypoints[Route.NextWaypointIndex].SystemId;
            bool AllArrived = true;
            for (const int32_t Id : Fleet.ShipIds)
            {
                const auto& Ship = *FindShip(Id);
                if (!IsFollowingRouteLeg(Ship, Route.LastRallySystemId, Destination) && Route.StopReason == EPaxFleetRouteStopReason::None)
                    Route.StopReason = EPaxFleetRouteStopReason::Interrupted;
                AllArrived &= IsShipPresent(Ship) && Ship.SystemId == Destination;
            }
            if (!AllArrived) continue;
            Route.LastRallySystemId = Destination;
            ++Route.NextWaypointIndex;
            Route.bLegInProgress = false;
        }
        if (Route.StopReason != EPaxFleetRouteStopReason::None) continue;
        if (static_cast<size_t>(Route.NextWaypointIndex) == Route.Waypoints.size())
        {
            Route = {};
            continue;
        }

        const auto Rally = CanRallyForRoute(*this, Fleet, Route.LastRallySystemId);
        if (!Rally)
        {
            Route.StopReason = Rally.Error == EPaxCampaignError::InCombat
                ? EPaxFleetRouteStopReason::EnemyContact : EPaxFleetRouteStopReason::Interrupted;
            continue;
        }
        const auto Move = FleetRouteMove(Fleet, Route.Waypoints[Route.NextWaypointIndex].SystemId);
        const auto Result = ApplyShipGroup(Move, this);
        // A successful group move replaces State, including all fleet storage.
        auto& UpdatedRoute = FindFleet(State.Fleets, EmpireId, Number)->Route;
        if (Result) UpdatedRoute.bLegInProgress = true;
        else UpdatedRoute.StopReason = Result.Error == EPaxCampaignError::InsufficientResources
            ? EPaxFleetRouteStopReason::InsufficientFuel : EPaxFleetRouteStopReason::Blocked;
    }
}

FPaxCampaignResult FPaxCampaign::ValidateFleetRoute(const FPaxCampaignFleet& Fleet) const
{
    const auto& Route = Fleet.Route;
    const auto Invalid = [] { return Fail(EPaxCampaignError::CorruptData, "Ungueltige gespeicherte Flottenroute."); };
    if (Route.Waypoints.empty())
    {
        if (Route.NextWaypointIndex || Route.LastRallySystemId || Route.bLegInProgress ||
            Route.StopReason != EPaxFleetRouteStopReason::None) return Invalid();
        return {};
    }
    if ((State.Setup.FleetRoutingVersion != 1 && State.Setup.FreeTravelVersion != 1)
        || Route.Waypoints.size() < 2 || Route.Waypoints.size() > MaxFleetRouteWaypoints ||
        Route.NextWaypointIndex < 0 || static_cast<size_t>(Route.NextWaypointIndex) > Route.Waypoints.size() ||
        !FindSystem(Route.LastRallySystemId) || Route.StopReason < EPaxFleetRouteStopReason::None ||
        Route.StopReason > EPaxFleetRouteStopReason::Blocked) return Invalid();

    int32_t Previous = Route.NextWaypointIndex == 0 ? Route.LastRallySystemId : 0;
    for (const auto& Waypoint : Route.Waypoints)
    {
        if (!FindSystem(Waypoint.SystemId) || Waypoint.SystemId == Previous) return Invalid();
        Previous = Waypoint.SystemId;
    }
    if (Route.NextWaypointIndex > 0 && Route.Waypoints[Route.NextWaypointIndex - 1].SystemId != Route.LastRallySystemId)
        return Invalid();
    if (static_cast<size_t>(Route.NextWaypointIndex) == Route.Waypoints.size())
    {
        if (Route.bLegInProgress || Route.StopReason == EPaxFleetRouteStopReason::None) return Invalid();
        return {};
    }
    if (Route.StopReason != EPaxFleetRouteStopReason::None) return {};
    if (Fleet.DefensePlanetId || FindEmpire(Fleet.OwnerEmpireId)->bAI) return Invalid();
    for (const int32_t Id : Fleet.ShipIds)
    {
        const auto* Ship = FindShip(Id);
        if (!Ship || Ship->BattleId || Ship->DefensePlanetId || Ship->OrderKind != EPaxCampaignOrderKind::None)
            return Invalid();
        const bool ExpectedPosition = Route.bLegInProgress
            ? IsFollowingRouteLeg(*Ship, Route.LastRallySystemId, Route.Waypoints[Route.NextWaypointIndex].SystemId)
            : IsShipPresent(*Ship) && Ship->SystemId == Route.LastRallySystemId;
        if (!ExpectedPosition) return Invalid();
    }
    return {};
}
FPaxCampaignFleetRoutePreview FPaxCampaign::PreviewFleetRoute(int32_t EmpireId, int32_t FleetNumber,
    const std::vector<int32_t>& WaypointSystemIds) const
{
    FPaxCampaignFleetRoutePreview Preview;
    FPaxCampaignCommand Route;
    Route.Kind = EPaxCampaignCommandKind::FleetRouteSet;
    Route.EmpireId = EmpireId;
    Route.DefinitionId = FleetNumber;
    Route.WaypointSystemIds = WaypointSystemIds;
    if (const auto* Fleet = GetFleet(EmpireId, FleetNumber)) Route.ShipIds = Fleet->ShipIds;
    Preview.Result = CanFleetRouteCommand(Route);
    if (!Preview.Result) return Preview;

    FPaxCampaign Candidate = *this;
    for (size_t Index = 0; Index < WaypointSystemIds.size(); ++Index)
    {
        auto* Fleet = FindFleet(Candidate.State.Fleets, EmpireId, FleetNumber);
        if (!Fleet) { Preview.StopAfterLeg = static_cast<int32_t>(Index) + 1; Preview.StopReason = EPaxFleetRouteStopReason::Interrupted; break; }
        const auto Leg = FleetRouteMove(*Fleet, WaypointSystemIds[Index]);
        const auto Travel = Candidate.PreviewTravel(Leg);
        if (!Travel.Result)
        {
            Preview.StopAfterLeg = static_cast<int32_t>(Index) + 1;
            Preview.StopReason = Travel.Result.Error == EPaxCampaignError::InsufficientResources
                ? EPaxFleetRouteStopReason::InsufficientFuel
                : Travel.Result.Error == EPaxCampaignError::InCombat
                    ? EPaxFleetRouteStopReason::EnemyContact : EPaxFleetRouteStopReason::Blocked;
            break;
        }
        FPaxCampaignFleetRouteLegPreview LegPreview;
        LegPreview.SystemId = WaypointSystemIds[Index];
        LegPreview.FuelCost = Travel.TotalFuelCost;
        LegPreview.TransitTicks = Travel.SlowestTransitTicks;
        LegPreview.MinimumFuelAfter = std::numeric_limits<int32_t>::max();
        LegPreview.bDestinationHasSupply = Candidate.IsSystemSupplied(EmpireId, WaypointSystemIds[Index]);
        for (const auto& Ship : Travel.Ships) LegPreview.MinimumFuelAfter = std::min(LegPreview.MinimumFuelAfter, Ship.FuelAfter);
        if (Travel.Ships.empty()) LegPreview.MinimumFuelAfter = 0;
        Preview.TotalFuelCost += LegPreview.FuelCost;
        Preview.TotalTransitTicks += LegPreview.TransitTicks;
        Preview.Legs.push_back(LegPreview);

        // Advance the copy exactly like the route loop: dispatch this leg, then
        // place the arrived ships at the waypoint for the next leg. No refuelling
        // happens between route legs, so the remaining preview is exact.
        if (!Candidate.ApplyCommand(Leg))
        {
            Preview.StopAfterLeg = static_cast<int32_t>(Index) + 1;
            Preview.StopReason = EPaxFleetRouteStopReason::Blocked;
            break;
        }
        for (const int32_t Id : Fleet->ShipIds)
        {
            auto* Ship = Find(Candidate.State.Ships, Id);
            if (!Ship) continue;
            Ship->SystemId = WaypointSystemIds[Index];
            Ship->DestinationSystemId = 0;
            Ship->TransitTicks = Ship->TransitTotalTicks = 0;
            Ship->DefensePlanetId = 0;
            Ship->bNavigationArrived = false;
            ClearNavigation(*Ship);
        }
    }
    return Preview;
}
