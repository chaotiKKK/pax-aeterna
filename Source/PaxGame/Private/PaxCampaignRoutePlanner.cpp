#include "PaxGalaxyPlayerController.h"
#include "PaxUiTheme.h"

#include <algorithm>

#include "Engine/World.h"
#include "FPaxCampaign.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxGalaxyMapActor.h"
#include "PaxGameAudioSubsystem.h"

namespace
{
FString SystemName(const FPaxCampaign& Domain, int32 SystemId)
{
    const auto* System = Domain.FindSystem(SystemId);
    return System ? UTF8_TO_TCHAR(System->Name.c_str()) : FString::FromInt(SystemId);
}
}

int32 APaxGalaxyPlayerController::ResolveCampaignRouteFleetNumber() const
{
    if (AppShell && AppShell->GetSelectedFleetNumber() > 0) { return AppShell->GetSelectedFleetNumber(); }
    const auto* Session = CampaignSession();
    const auto* Domain = Session && Session->HasActiveGame() ? Session->GetCampaign() : nullptr;
    if (!Domain || SelectedCampaignShipIds.IsEmpty()) { return 0; }
    for (const auto& Fleet : Domain->GetState().Fleets)
    {
        if (Fleet.OwnerEmpireId != Session->GetPlayerEmpireId() || Fleet.ShipIds.size() != static_cast<size_t>(SelectedCampaignShipIds.Num())) { continue; }
        bool bAll = true;
        for (const int32 Id : Fleet.ShipIds) { if (!SelectedCampaignShipIds.Contains(Id)) { bAll = false; break; } }
        if (bAll) { return Fleet.Number; }
    }
    return 0;
}

bool APaxGalaxyPlayerController::BeginCampaignRoutePlan(int32 FleetNumber)
{
    auto* Session = CampaignSession();
    const auto* Domain = Session && Session->HasActiveGame() ? Session->GetCampaign() : nullptr;
    if (!Domain || !AppShell) { return false; }
    if (Domain->GetState().Setup.FleetRoutingVersion != 1)
    {
        CampaignOrderFeedback(TEXT("Flottenrouten sind in diesem Kampagnenprofil nicht verfügbar."));
        return false;
    }
    if (!AllowsCampaignOrderInput() || AppShell->GetScreen() != EPaxAppScreen::Galaxy)
    {
        CampaignOrderFeedback(TEXT("Flottenrouten werden auf der Galaxiekarte geplant."));
        return false;
    }
    if (MapActor && MapActor->GetFocusedSystemId() != 0)
    {
        CampaignOrderFeedback(TEXT("Für Etappen zuerst zur Galaxieübersicht wechseln."));
        return false;
    }
    const int32 Empire = Session->GetPlayerEmpireId();
    if (FleetNumber <= 0) { FleetNumber = ResolveCampaignRouteFleetNumber(); }
    const auto* Fleet = Domain->GetFleet(Empire, FleetNumber);
    if (!Fleet || Fleet->ShipIds.empty())
    {
        CampaignOrderFeedback(TEXT("Zuerst eine komplette Flotte über ihren Flottenplatz auswählen."));
        return false;
    }
    for (const int32 Id : Fleet->ShipIds)
    {
        const auto* Ship = Domain->FindShip(Id);
        if (!Ship || Ship->Hull <= 0 || Ship->TransitTicks || Ship->BattleId || Ship->OrderKind != EPaxCampaignOrderKind::None)
        {
            CampaignOrderFeedback(TEXT("Die Flotte muss vollständig, unversehrt und im Orbit versammelt sein."));
            return false;
        }
    }

    TArray<int32> Ids;
    for (const int32 Id : Fleet->ShipIds) { Ids.Add(Id); }
    SelectCampaignShips(Ids);
    SelectedCampaignShipIds = Ids;
    CampaignRouteFleetNumber = FleetNumber;
    CampaignRouteWaypoints.Reset();
    bCampaignRoutePlanning = true;
    AppShell->SetSelectedFleetNumber(FleetNumber);
    CampaignOrderFeedback(TEXT("Route planen: Sterne anklicken · Rechtsklick startet · Esc verwirft."));
    RefreshCampaignRouteVisuals();
    return true;
}

void APaxGalaxyPlayerController::CancelCampaignRoutePlan(bool bFeedback)
{
    if (!bCampaignRoutePlanning) { return; }
    bCampaignRoutePlanning = false;
    CampaignRouteFleetNumber = 0;
    CampaignRouteWaypoints.Reset();
    if (AppShell) { AppShell->RefreshFleetRoutePanel(); }
    RefreshCampaignRouteVisuals();
    if (bFeedback) { CampaignOrderFeedback(TEXT("Routenplanung verworfen.")); }
}

bool APaxGalaxyPlayerController::AddCampaignRouteWaypoint(int32 SystemId)
{
    if (!bCampaignRoutePlanning) { return false; }
    auto* Session = CampaignSession();
    const auto* Domain = Session && Session->HasActiveGame() ? Session->GetCampaign() : nullptr;
    if (!Domain) { CancelCampaignRoutePlan(false); return false; }
    const auto* Fleet = Domain->GetFleet(Session->GetPlayerEmpireId(), CampaignRouteFleetNumber);
    if (!Fleet || Fleet->ShipIds.empty()) { CancelCampaignRoutePlan(); return false; }
    if (!Domain->FindSystem(SystemId) || !MapActor || MapActor->FindStarPositionById(SystemId).IsZero())
    {
        CampaignOrderFeedback(TEXT("Route: einen Stern der Galaxiekarte anwählen."));
        return false;
    }
    if (CampaignRouteWaypoints.Num() >= FPaxCampaign::MaxFleetRouteWaypoints)
    {
        CampaignOrderFeedback(FPaxLocalization::Format(TEXT("Höchstens %d Etappen pro Route."), FPaxCampaign::MaxFleetRouteWaypoints));
        return false;
    }
    if (!CampaignRouteWaypoints.IsEmpty() && CampaignRouteWaypoints.Last() == SystemId) { return false; }
    const auto* Lead = Domain->FindShip(Fleet->ShipIds.front());
    const int32 Origin = CampaignRouteWaypoints.IsEmpty() ? (Lead ? Lead->SystemId : 0) : CampaignRouteWaypoints.Last();
    int32 Check = Origin;
    const auto Reachable = Domain->GetReachableSystemIds(Session->GetPlayerEmpireId(), Check);
    if (std::find(Reachable.begin(), Reachable.end(), SystemId) == Reachable.end())
    {
        CampaignOrderFeedback(TEXT("Diese Etappe liegt außerhalb der aktuellen Sprungweite."));
        return false;
    }
    CampaignRouteWaypoints.Add(SystemId);
    if (AppShell) { AppShell->RefreshFleetRoutePanel(); }
    RefreshCampaignRouteVisuals();
    CampaignOrderFeedback(FPaxLocalization::Format(TEXT("Etappe %d · %s"), CampaignRouteWaypoints.Num(), *SystemName(*Domain, SystemId)));
    if (auto* Audio = UPaxGameAudioSubsystem::Get(this)) { Audio->NotifySelection(); }
    return true;
}

bool APaxGalaxyPlayerController::ConfirmCampaignRoutePlan()
{
    if (!bCampaignRoutePlanning) { return false; }
    auto* Session = CampaignSession();
    const auto* Domain = Session && Session->HasActiveGame() ? Session->GetCampaign() : nullptr;
    if (!Domain || !Session) { CancelCampaignRoutePlan(false); return false; }
    const int32 Empire = Session->GetPlayerEmpireId();
    const auto* Fleet = Domain->GetFleet(Empire, CampaignRouteFleetNumber);
    if (!Fleet || CampaignRouteWaypoints.Num() < 2)
    {
        CampaignOrderFeedback(TEXT("Mindestens zwei Etappen planen."));
        return false;
    }
    FPaxCampaignCommand Command;
    Command.Kind = EPaxCampaignCommandKind::FleetRouteSet;
    Command.EmpireId = Empire;
    Command.DefinitionId = CampaignRouteFleetNumber;
    for (const int32 Id : Fleet->ShipIds) { Command.ShipIds.push_back(Id); }
    for (const int32 Id : CampaignRouteWaypoints) { Command.WaypointSystemIds.push_back(Id); }
    const auto Gate = Domain->CanCommand(Command);
    if (!Gate)
    {
        CampaignOrderFeedback(UTF8_TO_TCHAR(Gate.Message.c_str()));
        return false;
    }
    std::vector<int32> Waypoints;
    for (const int32 Id : CampaignRouteWaypoints) { Waypoints.push_back(Id); }
    const auto Preview = Domain->PreviewFleetRoute(Empire, CampaignRouteFleetNumber, Waypoints);
    const bool bAccepted = Session->SubmitCommand(Command);
    if (!bAccepted)
    {
        CampaignOrderFeedback(Session->GetLastError());
        return false;
    }
    const int32 Stops = Preview.StopAfterLeg;
    const int32 Seconds = FMath::RoundToInt(Preview.TotalTransitTicks * FPaxCampaign::TickSeconds);
    bCampaignRoutePlanning = false;
    CampaignRouteWaypoints.Reset();
    const int32 Number = CampaignRouteFleetNumber;
    CampaignRouteFleetNumber = 0;
    if (AppShell) { AppShell->SetSelectedFleetNumber(Number); AppShell->RefreshFleetRoutePanel(); }
    RefreshCampaignRouteVisuals();
    PublishOrderResult(true);
    FString StopHint;
    switch (Preview.StopReason)
    {
    case EPaxFleetRouteStopReason::InsufficientFuel: StopHint = FPaxLocalization::Translate(TEXT(" · Pause: Treibstoff")); break;
    case EPaxFleetRouteStopReason::EnemyContact: StopHint = FPaxLocalization::Translate(TEXT(" · Pause: Feindkontakt")); break;
    case EPaxFleetRouteStopReason::Interrupted: StopHint = FPaxLocalization::Translate(TEXT(" · Pause: unterbrochen")); break;
    case EPaxFleetRouteStopReason::Blocked: StopHint = FPaxLocalization::Translate(TEXT(" · Pause: blockiert")); break;
    default: break;
    }
    CampaignOrderFeedback(Stops > 0
        ? FPaxLocalization::Format(TEXT("Route gestartet · %d Etappen · Pause nach Etappe %d%s"), Command.WaypointSystemIds.size(), Stops, *StopHint)
        : FPaxLocalization::Format(TEXT("Route gestartet · %d Etappen · %d s"), Command.WaypointSystemIds.size(), Seconds));
    return true;
}

void APaxGalaxyPlayerController::RefreshCampaignRouteVisuals()
{
    if (!MapActor) { return; }
    TArray<int32> Waypoints;
    int32 Origin = 0, Next = 0;
    const auto* Session = CampaignSession();
    const auto* Domain = Session && Session->HasActiveGame() ? Session->GetCampaign() : nullptr;
    if (!Domain) { MapActor->SetRoutePlan(Waypoints, 0, 0, false); return; }

    if (bCampaignRoutePlanning)
    {
        Waypoints = CampaignRouteWaypoints;
        if (const auto* Fleet = Domain->GetFleet(Session->GetPlayerEmpireId(), CampaignRouteFleetNumber))
        {
            if (const auto* Lead = Domain->FindShip(Fleet->ShipIds.front())) { Origin = Lead->SystemId; }
        }
        Next = FMath::Max(0, Waypoints.Num() - 1);
    }
    else
    {
        const int32 Number = AppShell ? AppShell->GetSelectedFleetNumber() : 0;
        const auto* Fleet = Domain->GetFleet(Session->GetPlayerEmpireId(), Number);
        if (Fleet && !Fleet->Route.Waypoints.empty())
        {
            for (const auto& Waypoint : Fleet->Route.Waypoints) { Waypoints.Add(Waypoint.SystemId); }
            Origin = Fleet->Route.LastRallySystemId;
            Next = Fleet->Route.NextWaypointIndex;
        }
    }
    MapActor->SetRoutePlan(Waypoints, Origin, Next, bCampaignRoutePlanning);
}
