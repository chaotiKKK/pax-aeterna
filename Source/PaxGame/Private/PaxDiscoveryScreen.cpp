#include "PaxHullPanel.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxHoloSystemWidget.h"
#include "PaxShellActionButton.h"
#include "PaxTextBlock.h"
#include "PaxUiTheme.h"
#include "Blueprint/WidgetTree.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include <algorithm>

namespace
{
FPaxCampaignCommand DiscoveryCommand(int32 Player, int32 SystemId, int32 ShipId, EPaxDiscoveryChoice Choice)
{
    FPaxCampaignCommand Order;
    Order.Kind = EPaxCampaignCommandKind::Discovery;
    Order.EmpireId = Player;
    Order.DestinationSystemId = SystemId;
    Order.ShipId = ShipId;
    Order.DefinitionId = static_cast<int32>(Choice);
    return Order;
}

FPaxCampaignCommand DiscoveryNavigation(int32 Player, int32 SystemId, int32 ShipId)
{
    FPaxCampaignCommand Order;
    Order.Kind = EPaxCampaignCommandKind::Navigate;
    Order.EmpireId = Player;
    Order.DestinationSystemId = SystemId;
    Order.ShipId = ShipId;
    Order.X = 0;
    Order.Y = 0;
    return Order;
}

bool ShipCanObserveSite(const FPaxCampaignState& State, const FPaxCampaignShip& Ship)
{
    if (Ship.Hull <= 0 || Ship.TransitTicks || Ship.BattleId) { return false; }
    for (const auto& Job : State.Jobs)
        if (Job.Kind == EPaxCampaignJobKind::Refit && Job.ShipId == Ship.Id) { return false; }
    return true;
}

void ChangeText(UTextBlock* Label, const FString& Value)
{
    const FText Text = FText::FromString(Value);
    if (!Label->GetText().EqualTo(Text)) { Label->SetText(Text); }
}

void Show(UWidget* Widget, bool bVisible)
{
    if (!Widget || Widget->IsVisible() == bVisible) { return; }
    Widget->SetVisibility(bVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
}

void Enable(UPaxShellActionButton* Control, bool bEnabled, int32 SystemId = 0, int32 ShipId = 0)
{
    Control->Id = SystemId;
    Control->Aux = ShipId;
    if (Control->GetIsEnabled() != bEnabled) { Control->SetIsEnabled(bEnabled); }
}
}

void UPaxAppShellWidget::BuildDiscoverySignal(UVerticalBox* Content)
{
    if (!DiscoverySignal)
    {
        DiscoverySignal = Button(Content, TEXT("Entdeckungssignal"), TEXT("DiscoveryFocus"), 0, 0, TEXT("DiscoverySignal"), false);
        FPaxUiTheme::SetToolTipText(DiscoverySignal, FText::FromString(FPaxLocalization::Translate(TEXT("Entdeckungssignal auf der Galaxiekarte öffnen"))));
        DiscoverySignal->Activated.BindUObject(this, &UPaxAppShellWidget::HandleDiscoveryAction);
        CastChecked<USizeBox>(DiscoverySignal->GetParent())->SetMinDesiredHeight(40);
        DiscoverySignalHint = Text(Content, TEXT(""), 11, true, TEXT("DiscoverySignalHint"));
        DiscoverySignalHint->SetWrapTextAt(230.f);
        Show(DiscoverySignal->GetParent(), false);
        Show(DiscoverySignalHint, false);
        return;
    }

    auto* Size = DiscoverySignal->GetParent();
    Size->RemoveFromParent();
    Content->AddChildToVerticalBox(Size)->SetPadding(FMargin(0, 0, 0, 2));
    if (DiscoverySignalHint)
    {
        DiscoverySignalHint->RemoveFromParent();
        Content->AddChildToVerticalBox(DiscoverySignalHint)->SetPadding(FMargin(0, 0, 0, 3));
    }
}

void UPaxAppShellWidget::BuildDiscovery(UOverlay* View)
{
    if (Campaign->GetCampaign()->GetState().Setup.DiscoveryVersion != 1) { return; }
    if (!DiscoveryFrame)
    {
        DiscoveryFrame = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("DiscoveryPanel"));
        DiscoveryFrame->SetWidthOverride(248);
        auto* Frame = WidgetTree->ConstructWidget<UPaxHullPanel>();
        FPaxUiTheme::ApplyPanel(Frame);
        Frame->SetPadding(FMargin(10, 8));
        DiscoveryFrame->SetContent(Frame);
        auto* Content = WidgetTree->ConstructWidget<UVerticalBox>();
        Frame->SetContent(Content);

        auto* Heading = Text(Content, TEXT("Entdeckungssignal"), 16);
        FPaxUiTheme::ApplyText(Heading, 16, false, true);
        Heading->SetColorAndOpacity(FSlateColor(FPaxUiTheme::Amber()));
        DiscoveryStatus = WidgetTree->ConstructWidget<UPaxTextBlock>(UPaxTextBlock::StaticClass(), TEXT("DiscoveryStatus"));
        FPaxUiTheme::ApplyText(DiscoveryStatus, 12, true);
        DiscoveryStatus->SetWrapTextAt(228);
        Content->AddChildToVerticalBox(DiscoveryStatus)->SetPadding(FMargin(0, 0, 0, 5));
        DiscoveryOptions = WidgetTree->ConstructWidget<UVerticalBox>();
        Content->AddChildToVerticalBox(DiscoveryOptions);

        DiscoveryNavigate = Button(DiscoveryOptions, TEXT("Schiff zum Signal schicken"), TEXT("DiscoveryNavigate"), 0, 0,
            TEXT("DiscoveryNavigate"), false, TEXT("Setzt Kurs auf das Entdeckungssignal im Zielsystem."));
        CastChecked<USizeBox>(DiscoveryNavigate->GetParent())->SetMinDesiredHeight(40);
        DiscoveryNavigateHint = Text(DiscoveryOptions, TEXT(""), 11, true, TEXT("DiscoveryNavigateHint"));
        DiscoveryNavigateHint->SetWrapTextAt(228.f);
        auto* NavigateHintLayout = CastChecked<UVerticalBoxSlot>(DiscoveryNavigateHint->Slot);
        NavigateHintLayout->SetPadding(FMargin(0, 0, 0, 4));

        DiscoveryChoices = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("DiscoveryChoices"));
        DiscoveryOptions->AddChildToVerticalBox(DiscoveryChoices);
        Text(DiscoveryChoices, TEXT("Nur eine der beiden Optionen ist möglich."), 12, true, TEXT("DiscoveryChoiceNotice"));

        const auto& Reward = FPaxCampaign::DiscoveryMaterialsReward;
        auto* Rewards = WidgetTree->ConstructWidget<UVerticalBox>();
        DiscoveryChoices->AddChildToVerticalBox(Rewards)->SetPadding(FMargin(0, 0, 0, 4));
        const auto AddReward = [this, Rewards](const TCHAR* Label, EPaxUiMetric Metric, int32 Amount, FName CaptionName = NAME_None)
        {
            auto* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
            Rewards->AddChildToVerticalBox(Row);
            auto* Value = AddMetric(Row, Label, Metric, 13, false, NAME_None, CaptionName);
            Value->SetText(FText::FromString(FString::Printf(TEXT("+%d"), Amount)));
            auto* CellLayout = CastChecked<UHorizontalBoxSlot>(Value->GetParent()->Slot);
            CellLayout->SetPadding(FMargin(0.f));
            CellLayout->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
            auto* ValueLayout = CastChecked<UHorizontalBoxSlot>(Value->Slot);
            ValueLayout->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
            ValueLayout->SetHorizontalAlignment(HAlign_Right);
        };
        AddReward(TEXT("Energie"), EPaxUiMetric::Energy, Reward.Energy);
        AddReward(TEXT("Legierungen"), EPaxUiMetric::Alloys, Reward.Alloys);
        AddReward(CampaignCurrencyCaption(), EPaxUiMetric::Influence, Reward.Influence, TEXT("DiscoveryCurrencyLabel"));
        auto* SensorSummary = Text(DiscoveryChoices, TEXT("Sensordaten: Alle Schiffe im Zielsystem dauerhaft aufklären."), 12, true);
        SensorSummary->SetWrapTextAt(228.f);
        DiscoveryMaterials = Button(DiscoveryChoices, TEXT("Material sichern"), TEXT("DiscoveryMaterials"), 0, 0,
            TEXT("DiscoveryMaterials"), false,
            FPaxLocalization::Format(TEXT("Energie, Legierungen und %s sofort sichern."), *FPaxLocalization::Translate(CampaignCurrencyCaption())));
        DiscoverySensorData = Button(DiscoveryChoices, TEXT("Sensordaten sichern"), TEXT("DiscoverySensorData"), 0, 0,
            TEXT("DiscoverySensorData"), false,
            TEXT("Sensordaten liefern dauerhaft Aufklärung über alle Schiffe im Zielsystem."));
        DiscoverySensorData->Activated.BindUObject(this, &UPaxAppShellWidget::HandleDiscoveryAction);
        DiscoveryMaterials->Activated.BindUObject(this, &UPaxAppShellWidget::HandleDiscoveryAction);
        DiscoveryNavigate->Activated.BindUObject(this, &UPaxAppShellWidget::HandleDiscoveryAction);
        CastChecked<USizeBox>(DiscoveryMaterials->GetParent())->SetMinDesiredHeight(40);
        CastChecked<USizeBox>(DiscoverySensorData->GetParent())->SetMinDesiredHeight(40);
    }

    DiscoveryFrame->RemoveFromParent();
    auto* Dock = View->AddChildToOverlay(DiscoveryFrame);
    Dock->SetHorizontalAlignment(HAlign_Left);
    Dock->SetVerticalAlignment(VAlign_Top);
    Dock->SetPadding(FMargin(4, 74, 0, 0));
    RefreshDiscovery();
}

void UPaxAppShellWidget::RefreshDiscovery()
{
    const bool bGalaxy = CurrentScreen == EPaxAppScreen::Galaxy;
    DiscoveryContextSystem = bGalaxy && HoloSystemWidget ? HoloSystemWidget->GetContextSystemId() : 0;
    if (!DiscoveryFrame) { return; }
    if (auto* FrameSlot = Cast<UOverlaySlot>(DiscoveryFrame->Slot))
    {
        FrameSlot->SetPadding(FMargin(4.f, SalvageFrame && SalvageFrame->IsVisible() ? 330.f : 74.f, 0.f, 0.f));
    }

    const auto* Domain = bGalaxy && Campaign && Campaign->IsNetworkSynchronized() && Campaign->HasActiveGame()
        ? Campaign->GetCampaign() : nullptr;
    const int32 Player = Campaign ? Campaign->GetPlayerEmpireId() : 0;
    const auto Sites = Domain ? Domain->GetVisibleDiscoverySites(Player) : std::vector<FPaxCampaignDiscoverySite>();
    const auto Signal = std::find_if(Sites.begin(), Sites.end(), [](const auto& Site) { return Site.ResolvedByEmpireId < 0; });
    if (DiscoverySignal)
    {
        const auto* System = Domain && DiscoveryContextSystem == 0 && Signal != Sites.end() ? Domain->FindSystem(Signal->SystemId) : nullptr;
        Show(DiscoverySignal->GetParent(), System != nullptr);
        Show(DiscoverySignalHint, System != nullptr);
        Enable(DiscoverySignal, System != nullptr, System ? System->Id : 0);
        if (System)
        {
            ChangeText(CastChecked<UTextBlock>(DiscoverySignal->GetContent()),
                FPaxLocalization::Format(TEXT("Entdeckungssignal · %s"), UTF8_TO_TCHAR(System->Name.c_str())));
            const bool bCovered = (Signal->DiscoveredEmpiresMask & (1u << Player)) != 0;
            const bool bShipReady = std::any_of(Domain->GetState().Ships.begin(), Domain->GetState().Ships.end(),
                [&](const FPaxCampaignShip& Ship)
                {
                    return Ship.OwnerEmpireId == Player && Ship.SystemId == System->Id
                        && Domain->CanCommand(DiscoveryCommand(Player, System->Id, Ship.Id, EPaxDiscoveryChoice::SensorData)).Ok();
                });
            const TCHAR* RouteText = bShipReady ? TEXT("Schiff bereit: Ziel öffnen und Entscheidung wählen.")
                : bCovered ? TEXT("Ziel aufgedeckt: Schiff in Sensorreichweite bringen.")
                : TEXT("Signal empfangen: Schiff in Sensorreichweite bringen.");
            const auto& Reward = FPaxCampaign::DiscoveryMaterialsReward;
            FString Hint = FPaxLocalization::Translate(RouteText);
            Hint += TEXT("\n") + FPaxLocalization::Format(
                TEXT("Sofort %d Energie / %d Leg. / %d %s ODER dauerhafte Sensordaten."),
                Reward.Energy, Reward.Alloys, Reward.Influence, *FPaxLocalization::Translate(CampaignCurrencyCaption()));
            ChangeText(DiscoverySignalHint, Hint);
        }
    }

    const auto Local = std::find_if(Sites.begin(), Sites.end(), [this](const auto& Site) { return Site.SystemId == DiscoveryContextSystem; });
    Show(DiscoveryFrame, Local != Sites.end());
    if (Local == Sites.end())
    {
        Show(DiscoveryNavigate, false);
        Show(DiscoveryNavigateHint, false);
        Show(DiscoveryChoices, false);
        Enable(DiscoveryNavigate, false);
        Enable(DiscoveryMaterials, false);
        Enable(DiscoverySensorData, false);
        return;
    }

    if (Local->ResolvedByEmpireId >= 0)
    {
        Show(DiscoveryNavigate, false);
        Show(DiscoveryNavigateHint, false);
        Show(DiscoveryChoices, false);
        Enable(DiscoveryNavigate, false);
        Enable(DiscoveryMaterials, false);
        Enable(DiscoverySensorData, false);
        const bool bOwn = Local->ResolvedByEmpireId == Player;
        FString Status = bOwn
            ? (Local->Choice == EPaxDiscoveryChoice::SensorData ? TEXT("Entscheidung getroffen: Sensordaten dauerhaft aktiv.")
                : TEXT("Entscheidung getroffen: Material gesichert."))
            : TEXT("Dieses Entdeckungsziel wurde bereits von einem anderen Reich gelöst.");
        ChangeText(DiscoveryStatus, FPaxLocalization::Translate(Status));
        const FSlateColor Tint(bOwn ? FPaxUiTheme::Ready() : FPaxUiTheme::Secondary());
        if (DiscoveryStatus->GetColorAndOpacity() != Tint) { DiscoveryStatus->SetColorAndOpacity(Tint); }
        return;
    }

    const bool bCovered = (Local->DiscoveredEmpiresMask & (1u << Player)) != 0;
    if (!bCovered)
    {
        Show(DiscoveryChoices, false);
        Enable(DiscoveryMaterials, false);
        Enable(DiscoverySensorData, false);
        Show(DiscoveryNavigate, true);
        Show(DiscoveryNavigateHint, true);
        int32 ShipId = 0;
        const FPaxCampaignShip* Picked = nullptr;
        const auto CanSend = [&](const FPaxCampaignShip& Ship)
        {
            if (Ship.OwnerEmpireId != Player || !ShipCanObserveSite(Domain->GetState(), Ship)) { return false; }
            return Domain->CanCommand(DiscoveryNavigation(Player, Local->SystemId, Ship.Id)).Ok();
        };
        if (const auto* Selected = Domain->FindShip(SelectedShipId); Selected && CanSend(*Selected))
        {
            ShipId = Selected->Id;
            Picked = Selected;
        }
        else
        {
            for (const auto& Ship : Domain->GetState().Ships)
                if (CanSend(Ship)) { ShipId = Ship.Id; Picked = &Ship; break; }
        }
        const bool bWaiting = Campaign->IsCommandPending();
        const bool bCanSend = ShipId > 0 && !bWaiting && !Campaign->HasEnded();
        FString Status = Picked && Picked->SystemId == Local->SystemId
            ? TEXT("Schiff im Zielsystem, aber außerhalb der Sensorreichweite.")
            : ShipId > 0 ? TEXT("Signal empfangen · Schiff in Sensorreichweite bringen.")
            : TEXT("Signal empfangen · kein einsatzbereites Schiff verfügbar.");
        if (bWaiting) { Status = TEXT("Warte auf den Host …"); }
        ChangeText(DiscoveryStatus, FPaxLocalization::Translate(Status));
        const FSlateColor Tint(bCanSend ? FPaxUiTheme::Amber() : bWaiting ? FPaxUiTheme::Amber() : FPaxUiTheme::Secondary());
        if (DiscoveryStatus->GetColorAndOpacity() != Tint) { DiscoveryStatus->SetColorAndOpacity(Tint); }
        Enable(DiscoveryNavigate, bCanSend, Local->SystemId, ShipId);
        FString Hint = TEXT("Kein einsatzbereites Schiff kann das Signal erreichen.");
        if (Picked)
        {
            const auto* Design = Domain->FindDesign(Picked->DesignId, Picked->DesignRevision);
            const FString DesignName = Design ? UTF8_TO_TCHAR(Design->Name.c_str()) : *FPaxLocalization::Translate(TEXT("Schiff"));
            Hint = Picked->SystemId == Local->SystemId
                ? FPaxLocalization::Format(TEXT("#%d · %s · im System, außerhalb der Sensorreichweite."), Picked->Id, *DesignName)
                : FPaxLocalization::Format(TEXT("#%d · %s · Kurs auf das Signal setzen."), Picked->Id, *DesignName);
        }
        else { Hint = FPaxLocalization::Translate(Hint); }
        ChangeText(DiscoveryNavigateHint, Hint);
        return;
    }

    Show(DiscoveryNavigate, false);
    Show(DiscoveryNavigateHint, false);
    Enable(DiscoveryNavigate, false);
    Show(DiscoveryChoices, true);
    if (auto* Currency = Cast<UTextBlock>(WidgetTree->FindWidget(TEXT("DiscoveryCurrencyLabel"))))
    {
        ChangeText(Currency, CampaignCurrencyCaption());
    }

    int32 ShipId = 0;
    FString Status = FPaxLocalization::Translate(TEXT("Ein eigenes, einsatzbereites Schiff in Sensorreichweite bringen."));
    const auto TryShip = [&](const FPaxCampaignShip& Ship)
    {
        if (Ship.OwnerEmpireId != Player || Ship.SystemId != DiscoveryContextSystem) { return false; }
        const auto Result = Domain->CanCommand(DiscoveryCommand(Player, DiscoveryContextSystem, Ship.Id, EPaxDiscoveryChoice::Materials));
        if (!Result)
        {
            if (Ship.Hull > 0) { Status = Availability(Result); }
            return false;
        }
        ShipId = Ship.Id;
        const auto* Design = Domain->FindDesign(Ship.DesignId, Ship.DesignRevision);
        Status = FPaxLocalization::Format(TEXT("#%d · %s bereit"), Ship.Id, Design ? UTF8_TO_TCHAR(Design->Name.c_str()) : *FPaxLocalization::Translate(TEXT("Schiff")));
        return true;
    };
    const auto* Selected = Domain->FindShip(SelectedShipId);
    if (!Selected || !TryShip(*Selected))
    {
        for (const auto& Ship : Domain->GetState().Ships)
            if (TryShip(Ship)) { break; }
    }

    const bool bWaiting = Campaign->IsCommandPending();
    const bool bReady = ShipId > 0 && !bWaiting && !Campaign->HasEnded();
    const bool bSensorReady = bReady && Domain->CanCommand(DiscoveryCommand(Player, DiscoveryContextSystem, ShipId, EPaxDiscoveryChoice::SensorData)).Ok();
    ChangeText(DiscoveryStatus, bWaiting ? FPaxLocalization::Translate(TEXT("Warte auf den Host …")) : Status);
    const FSlateColor Tint(bReady ? FPaxUiTheme::Ready() : bWaiting ? FPaxUiTheme::Amber() : FPaxUiTheme::Secondary());
    if (DiscoveryStatus->GetColorAndOpacity() != Tint) { DiscoveryStatus->SetColorAndOpacity(Tint); }
    Enable(DiscoveryMaterials, bReady, DiscoveryContextSystem, ShipId);
    Enable(DiscoverySensorData, bSensorReady, DiscoveryContextSystem, ShipId);
}

void UPaxAppShellWidget::HandleDiscoveryAction(UPaxShellActionButton* Control)
{
    if (!Control->GetIsEnabled() || CurrentScreen != EPaxAppScreen::Galaxy || !AllowsOrderInput() || !Campaign
        || !Campaign->IsNetworkSynchronized() || !Campaign->HasActiveGame()) { return; }
    const auto* Domain = Campaign->GetCampaign();
    const int32 Player = Campaign->GetPlayerEmpireId();
    const int32 SystemId = Control->Id;
    const int32 Focused = HoloSystemWidget ? HoloSystemWidget->GetContextSystemId() : 0;
    if (Control == DiscoverySignal)
    {
        const auto Sites = Domain->GetVisibleDiscoverySites(Player);
        const bool bKnown = std::any_of(Sites.begin(), Sites.end(), [SystemId](const auto& Site)
            { return Site.SystemId == SystemId && Site.ResolvedByEmpireId < 0; });
        if (Focused == 0 && bKnown) { OnSystemFocusRequested.Broadcast(SystemId); }
        return;
    }
    if (Focused <= 0 || Focused != SystemId || Campaign->IsCommandPending()) { return; }

    if (Control == DiscoveryNavigate)
    {
        const auto Order = DiscoveryNavigation(Player, SystemId, Control->Aux);
        if (Submit(Order) && !Campaign->IsCommandPending())
        {
            NotifyResult(true, TEXT("Schiff zum Entdeckungssignal geschickt."));
        }
        return;
    }

    const auto Choice = Control == DiscoverySensorData ? EPaxDiscoveryChoice::SensorData : EPaxDiscoveryChoice::Materials;
    const auto Order = DiscoveryCommand(Player, SystemId, Control->Aux, Choice);
    if (Submit(Order) && !Campaign->IsCommandPending())
    {
        NotifyResult(true, Choice == EPaxDiscoveryChoice::SensorData ? TEXT("Sensordaten gesichert.") : TEXT("Material gesichert."));
    }
}
