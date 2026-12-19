#include "PaxHullPanel.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxGalaxyPlayerController.h"
#include "PaxShellActionButton.h"
#include "PaxTextBlock.h"
#include "PaxUiTheme.h"
#include "Blueprint/WidgetTree.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

namespace
{
void RouteShow(UWidget* Widget, bool bVisible)
{
    if (!Widget) { return; }
    const ESlateVisibility Wanted = bVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed;
    if (Widget->GetVisibility() != Wanted) { Widget->SetVisibility(Wanted); }
}

void RouteEnable(UPaxShellActionButton* Control, bool bEnabled)
{
    if (Control && Control->GetIsEnabled() != bEnabled) { Control->SetIsEnabled(bEnabled); }
}

void RouteText(UTextBlock* Label, const FString& Value)
{
    if (!Label) { return; }
    const FText Text = FText::FromString(Value);
    if (!Label->GetText().EqualTo(Text)) { Label->SetText(Text); }
}

FString RouteStopLabel(EPaxFleetRouteStopReason Reason)
{
    switch (Reason)
    {
    case EPaxFleetRouteStopReason::InsufficientFuel: return FPaxLocalization::Translate(TEXT("Treibstoff fehlt"));
    case EPaxFleetRouteStopReason::EnemyContact: return FPaxLocalization::Translate(TEXT("Feindkontakt"));
    case EPaxFleetRouteStopReason::Interrupted: return FPaxLocalization::Translate(TEXT("unterbrochen"));
    case EPaxFleetRouteStopReason::Blocked: return FPaxLocalization::Translate(TEXT("blockiert"));
    default: return FPaxLocalization::Translate(TEXT("bereit"));
    }
}
}

void UPaxAppShellWidget::BuildRoutePanel(UVerticalBox* Content)
{
    const auto* Domain = Campaign && Campaign->HasActiveGame() ? Campaign->GetCampaign() : nullptr;
    if (!Domain) { return; }
    const bool bCanPlan = Domain->GetState().Setup.FleetRoutingVersion == 1;
    const auto* SelectedFleet = Domain->GetFleet(Campaign->GetPlayerEmpireId(), SelectedFleetNumber);
    if (!bCanPlan && (!SelectedFleet || SelectedFleet->Route.Waypoints.empty())) { return; }

    RoutePanelSignature = 0;
    Text(Content, TEXT("Flottenroute"), 17);
    RouteStatusText = WidgetTree->ConstructWidget<UPaxTextBlock>(UPaxTextBlock::StaticClass(), TEXT("RouteStatus"));
    FPaxUiTheme::ApplyText(RouteStatusText, 12, true);
    RouteStatusText->SetWrapTextAt(256);
    Content->AddChildToVerticalBox(RouteStatusText)->SetPadding(FMargin(0, 1, 0, 2));
    RouteWaypointList = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("RouteWaypoints"));
    Content->AddChildToVerticalBox(RouteWaypointList)->SetPadding(FMargin(0, 2, 0, 3));
    if (bCanPlan)
    {
        RoutePlanButton = Button(Content, TEXT("Route planen"), TEXT("RoutePlan"), SelectedFleetNumber, 0, TEXT("RoutePlan"), false,
            TEXT("Mehrere Etappen für die ausgewählte Flotte vormerken."));
        RouteStartButton = Button(Content, TEXT("Route starten"), TEXT("RouteStart"), SelectedFleetNumber, 0, TEXT("RouteStart"), false,
            TEXT("Rechtsklick auf der Karte oder dieser Knopf startet die geplante Route."));
        RouteDiscardButton = Button(Content, TEXT("Route verwerfen"), TEXT("RouteDiscard"), 0, 0, TEXT("RouteDiscard"), false);
    }
    RouteResumeButton = Button(Content, TEXT("Route fortsetzen"), TEXT("RouteResume"), SelectedFleetNumber, 0, TEXT("RouteResume"), false);
    RouteCancelButton = Button(Content, TEXT("Route abbrechen"), TEXT("RouteCancel"), SelectedFleetNumber, 0, TEXT("RouteCancel"), false);
    RefreshRoutePanel();
}

void UPaxAppShellWidget::RefreshRoutePanel()
{
    if (!RouteStatusText || !RouteWaypointList || !Campaign || !Campaign->HasActiveGame()) { return; }
    auto* PC = Cast<APaxGalaxyPlayerController>(GetOwningPlayer());
    const auto* Domain = Campaign->GetCampaign();
    const int32 Player = Campaign->GetPlayerEmpireId();
    const bool bPlanning = PC && PC->IsCampaignRoutePlanning();
    const int32 Number = bPlanning && PC ? PC->GetCampaignRouteFleetNumber() : SelectedFleetNumber;
    const auto* Fleet = Domain->GetFleet(Player, Number);
    TArray<int32> Waypoints;
    if (bPlanning && PC) { Waypoints = PC->GetCampaignRouteWaypoints(); }
    else if (Fleet) { for (const auto& Waypoint : Fleet->Route.Waypoints) { Waypoints.Add(Waypoint.SystemId); } }
    const bool bRouteActive = Fleet && !Fleet->Route.Waypoints.empty();
    const bool bPaused = bRouteActive && Fleet->Route.StopReason != EPaxFleetRouteStopReason::None;

    uint64 Signature = 1469598103934665603ull;
    const auto Mix = [&Signature](uint64 Value) { Signature = (Signature ^ Value) * 1099511628211ull; };
    Mix(static_cast<uint64>(bPlanning ? 1 : 0));
    Mix(static_cast<uint64>(Number));
    Mix(static_cast<uint64>(bRouteActive ? Fleet->Route.NextWaypointIndex : 0));
    Mix(static_cast<uint64>(bRouteActive ? static_cast<int32>(Fleet->Route.StopReason) : 0));
    Mix(static_cast<uint64>(SelectedFleetNumber));
    for (const int32 Id : Waypoints) { Mix(static_cast<uint64>(Id)); }
    if (Signature == RoutePanelSignature) { return; }
    RoutePanelSignature = Signature;

    FPaxCampaignFleetRoutePreview Preview;
    const bool bHasPreview = bPlanning && Waypoints.Num() >= 2 && Number > 0;
    if (bHasPreview)
    {
        std::vector<int32> Std;
        for (const int32 Id : Waypoints) { Std.push_back(Id); }
        Preview = Domain->PreviewFleetRoute(Player, Number, Std);
    }

    FString Status;
    if (!Fleet)
    {
        Status = FPaxLocalization::Translate(TEXT("Keine Flotte gewählt · Flottenplatz 1–9 wählen."));
    }
    else if (bPlanning)
    {
        Status = FPaxLocalization::Format(TEXT("Planung · %d/%d Etappen · Sterne anklicken"), Waypoints.Num(), int32(FPaxCampaign::MaxFleetRouteWaypoints));
        if (bHasPreview && !Preview.Result) { Status += TEXT(" · "); Status += UTF8_TO_TCHAR(Preview.Result.Message.c_str()); }
        else if (bHasPreview && Preview.StopReason != EPaxFleetRouteStopReason::None)
        {
            Status += FPaxLocalization::Format(TEXT(" · Pause nach Etappe %d: %s"), Preview.StopAfterLeg, *RouteStopLabel(Preview.StopReason));
        }
        else if (bHasPreview && Preview.TotalTransitTicks > 0)
        {
            Status += FPaxLocalization::Format(TEXT(" · %d s gesamt"), FMath::RoundToInt(Preview.TotalTransitTicks * FPaxCampaign::TickSeconds));
        }
    }
    else if (bRouteActive)
    {
        const int32 Next = FMath::Clamp(Fleet->Route.NextWaypointIndex, 0, Waypoints.Num() - 1);
        FString Target;
        if (const auto* System = Domain->FindSystem(Waypoints[Next])) { Target = UTF8_TO_TCHAR(System->Name.c_str()); }
        Status = bPaused
            ? FPaxLocalization::Format(TEXT("Pausiert · %s · Etappe %d/%d"), *RouteStopLabel(Fleet->Route.StopReason), Fleet->Route.NextWaypointIndex + 1, Waypoints.Num())
            : FPaxLocalization::Format(TEXT("Route läuft · Etappe %d/%d · %s"), Fleet->Route.NextWaypointIndex + 1, Waypoints.Num(), *Target);
    }
    else
    {
        Status = FPaxLocalization::Translate(TEXT("Keine Route · Etappen planen"));
    }
    RouteText(RouteStatusText, Status);
    const FSlateColor Tint(bPaused ? FPaxUiTheme::Amber() : bPlanning ? FPaxUiTheme::Violet() : FPaxUiTheme::Secondary());
    if (RouteStatusText->GetColorAndOpacity() != Tint) { RouteStatusText->SetColorAndOpacity(Tint); }

    RouteShow(RoutePlanButton ? RoutePlanButton->GetParent() : nullptr, Fleet && !bPlanning);
    RouteShow(RouteStartButton ? RouteStartButton->GetParent() : nullptr, bPlanning);
    RouteShow(RouteDiscardButton ? RouteDiscardButton->GetParent() : nullptr, bPlanning);
    RouteShow(RouteResumeButton ? RouteResumeButton->GetParent() : nullptr, bRouteActive && bPaused);
    RouteShow(RouteCancelButton ? RouteCancelButton->GetParent() : nullptr, bRouteActive && !bPlanning);
    RouteEnable(RoutePlanButton, Fleet && !bPlanning);
    RouteEnable(RouteStartButton, bPlanning && bHasPreview && Preview.Result.Ok());
    RouteEnable(RouteResumeButton, bRouteActive && bPaused && !Fleet->Route.bLegInProgress);
    RouteEnable(RouteCancelButton, bRouteActive && !bPlanning);

    RouteWaypointList->ClearChildren();
    if (bPlanning)
    {
        if (Waypoints.IsEmpty())
        {
            Text(RouteWaypointList, FPaxLocalization::Translate(TEXT("Noch keine Etappe · Stern anklicken")), 12, true);
        }
        for (int32 Index = 0; Index < Waypoints.Num(); ++Index)
        {
            FString Line = FString::Printf(TEXT("%d · %s"), Index + 1,
                Domain->FindSystem(Waypoints[Index]) ? UTF8_TO_TCHAR(Domain->FindSystem(Waypoints[Index])->Name.c_str()) : TEXT("?"));
            if (bHasPreview && Preview.Legs.size() == static_cast<size_t>(Waypoints.Num()))
            {
                const auto& Leg = Preview.Legs[Index];
                Line += FString::Printf(TEXT(" · %d s"), FMath::RoundToInt(Leg.TransitTicks * FPaxCampaign::TickSeconds));
                if (Leg.FuelCost > 0) { Line += FPaxLocalization::Format(TEXT(" · -%d Treibstoff"), Leg.FuelCost); }
                Line += FPaxLocalization::Translate(Leg.bDestinationHasSupply ? TEXT(" · versorgt") : TEXT(" · ohne Versorgung"));
            }
            if (bHasPreview && Preview.StopAfterLeg == Index + 1) { Line += FPaxLocalization::Translate(TEXT(" · Pause")); }
            Text(RouteWaypointList, Line, 12, true);
        }
    }
    else if (bRouteActive)
    {
        for (int32 Index = 0; Index < Waypoints.Num(); ++Index)
        {
            const auto* System = Domain->FindSystem(Waypoints[Index]);
            FString Line = FString::Printf(TEXT("%d · %s"), Index + 1, System ? UTF8_TO_TCHAR(System->Name.c_str()) : TEXT("?"));
            if (Index < Fleet->Route.NextWaypointIndex) { Line += FPaxLocalization::Translate(TEXT(" · erledigt")); }
            else if (Index == Fleet->Route.NextWaypointIndex) { Line += FPaxLocalization::Translate(TEXT(" · nächste")); }
            Text(RouteWaypointList, Line, 12, true);
        }
    }
}
