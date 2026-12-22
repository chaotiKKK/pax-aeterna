#include "PaxHullPanel.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxHoloSystemWidget.h"
#include "PaxShellActionButton.h"
#include "PaxTextBlock.h"
#include "PaxUiTheme.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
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
FPaxCampaignCommand SalvageCommand(int32 Player, int32 SystemId, int32 ShipId, EPaxSalvageChoice Choice)
{
    FPaxCampaignCommand Order;
    Order.Kind = EPaxCampaignCommandKind::Salvage;
    Order.EmpireId = Player;
    Order.DestinationSystemId = SystemId;
    Order.ShipId = ShipId;
    Order.DefinitionId = static_cast<int32>(Choice);
    return Order;
}

FString ResearchBoostText(int64 Ticks)
{
    const int64 Seconds = FMath::CeilToInt64(Ticks * FPaxCampaign::TickSeconds);
    return FPaxLocalization::Format(TEXT("+%d FP/Min · %lld:%02lld Spielzeit"), static_cast<int32>(FPaxCampaign::SalvageResearchRateBonus / 100),
        Seconds / 60, Seconds % 60);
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

void UPaxAppShellWidget::BuildSalvageSignal(UVerticalBox* Content)
{
    if (!SalvageSignal)
    {
        SalvageSignal = Button(Content, TEXT("Bergungssignal"), TEXT("SalvageFocus"), 0, 0, TEXT("SalvageSignal"), false);
        FPaxUiTheme::SetToolTipText(SalvageSignal, FText::FromString(FPaxLocalization::Translate(TEXT("Bekannten Fundort auf der Galaxiekarte öffnen"))));
        SalvageSignal->Activated.BindUObject(this, &UPaxAppShellWidget::HandleSalvageAction);
        CastChecked<USizeBox>(SalvageSignal->GetParent())->SetMinDesiredHeight(40);
        SalvageSignalHint=Text(Content,TEXT(""),11,true,TEXT("SalvageSignalHint"));
        SalvageSignalHint->SetWrapTextAt(230.f);
        Show(SalvageSignal->GetParent(), false);
        Show(SalvageSignalHint,false);
        return;
    }

    auto* Size = SalvageSignal->GetParent();
    Size->RemoveFromParent();
    Content->AddChildToVerticalBox(Size)->SetPadding(FMargin(0, 0, 0, 2));
    if (SalvageSignalHint)
    {
        SalvageSignalHint->RemoveFromParent();
        Content->AddChildToVerticalBox(SalvageSignalHint)->SetPadding(FMargin(0,0,0,3));
    }
}

void UPaxAppShellWidget::BuildSalvage(UOverlay* View)
{
    if (Campaign->GetCampaign()->GetState().Setup.SalvageVersion != 1) { return; }
    if (!SalvageFrame)
    {
        SalvageFrame = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SalvagePanel"));
        SalvageFrame->SetWidthOverride(248);
        auto* Frame = WidgetTree->ConstructWidget<UPaxHullPanel>();
        FPaxUiTheme::ApplyPanel(Frame);
        Frame->SetPadding(FMargin(10, 8));
        SalvageFrame->SetContent(Frame);
        auto* Content = WidgetTree->ConstructWidget<UVerticalBox>();
        Frame->SetContent(Content);

        auto* SalvageHeading = Text(Content, TEXT("Trümmerfeld"), 16);
        FPaxUiTheme::ApplyText(SalvageHeading, 16, false, true);
        SalvageHeading->SetColorAndOpacity(FSlateColor(FPaxUiTheme::Violet()));
        SalvageStatus = WidgetTree->ConstructWidget<UPaxTextBlock>(UPaxTextBlock::StaticClass(), TEXT("SalvageStatus"));
        FPaxUiTheme::ApplyText(SalvageStatus, 12, true);
        SalvageStatus->SetWrapTextAt(228);
        Content->AddChildToVerticalBox(SalvageStatus)->SetPadding(FMargin(0, 0, 0, 5));
        SalvageOptions = WidgetTree->ConstructWidget<UVerticalBox>();
        Content->AddChildToVerticalBox(SalvageOptions);
        Text(SalvageOptions,TEXT("Nur eine der beiden Optionen ist möglich."),12,true,TEXT("SalvageChoiceNotice"));

        const auto& Reward = FPaxCampaign::SalvageMaterialsReward;
        auto* Rewards = WidgetTree->ConstructWidget<UVerticalBox>();
        SalvageOptions->AddChildToVerticalBox(Rewards)->SetPadding(FMargin(0, 0, 0, 4));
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
        AddReward(CampaignCurrencyCaption(), EPaxUiMetric::Influence, Reward.Influence, TEXT("SalvageCurrencyLabel"));
        SalvageMaterials = Button(SalvageOptions, TEXT("Sofort bergen"), TEXT("SalvageMaterials"), 0, 0, TEXT("SalvageMaterials"), false,
            FPaxLocalization::Format(TEXT("Energie, Legierungen und %s sofort sichern."), *FPaxLocalization::Translate(CampaignCurrencyCaption())));
        Text(SalvageOptions, ResearchBoostText(FPaxCampaign::SalvageResearchDurationTicks), 12, true);
        SalvageResearch = Button(SalvageOptions, TEXT("Fund analysieren"), TEXT("SalvageResearch"), 0, 0, TEXT("SalvageResearch"), false,
            TEXT("Verstärkt ein aktives Forschungsprojekt. Die Dauer läuft ab dem Auftrag."));
        SalvageResearchHint=Text(SalvageOptions,TEXT(""),11,true,TEXT("SalvageResearchHint"));
        SalvageResearchHint->SetWrapTextAt(228.f);
        for (auto* Control : {SalvageMaterials.Get(), SalvageResearch.Get()})
        {
            Control->Activated.BindUObject(this, &UPaxAppShellWidget::HandleSalvageAction);
            CastChecked<USizeBox>(Control->GetParent())->SetMinDesiredHeight(40);
        }
    }

    SalvageFrame->RemoveFromParent();
    auto* Dock = View->AddChildToOverlay(SalvageFrame);
    Dock->SetHorizontalAlignment(HAlign_Left);
    Dock->SetVerticalAlignment(VAlign_Top);
    Dock->SetPadding(FMargin(4, 74, 0, 0));
    RefreshSalvage();
}

void UPaxAppShellWidget::RefreshSalvage()
{
    const bool bGalaxy = CurrentScreen == EPaxAppScreen::Galaxy;
    SalvageContextSystem = bGalaxy && HoloSystemWidget ? HoloSystemWidget->GetContextSystemId() : 0;
    if (!SalvageFrame) { return; }

    const auto* Domain = bGalaxy && Campaign && Campaign->IsNetworkSynchronized() && Campaign->HasActiveGame()
        ? Campaign->GetCampaign() : nullptr;
    const int32 Player = Campaign ? Campaign->GetPlayerEmpireId() : 0;
    const auto Sites = Domain ? Domain->GetVisibleSalvageSites(Player) : std::vector<FPaxCampaignSalvageSite>();
    const auto Signal = std::find_if(Sites.begin(), Sites.end(), [](const auto& Site) { return Site.Choice == EPaxSalvageChoice::None; });
    if (SalvageSignal)
    {
        const auto* System = Domain && SalvageContextSystem == 0 && Signal != Sites.end() ? Domain->FindSystem(Signal->SystemId) : nullptr;
        Show(SalvageSignal->GetParent(), System != nullptr);
        Show(SalvageSignalHint,System != nullptr);
        Enable(SalvageSignal, System != nullptr, System ? System->Id : 0);
        if (System)
        {
            ChangeText(CastChecked<UTextBlock>(SalvageSignal->GetContent()),
                FPaxLocalization::Format(TEXT("Bergungssignal · %s"), UTF8_TO_TCHAR(System->Name.c_str())));
            const auto& Reward=FPaxCampaign::SalvageMaterialsReward;
            const bool bShipReady=std::any_of(Domain->GetState().Ships.begin(),Domain->GetState().Ships.end(),
                [&](const FPaxCampaignShip& Ship)
                {
                    return Ship.OwnerEmpireId==Player && Ship.Hull>0 && Ship.SystemId==System->Id
                        && Domain->CanCommand(SalvageCommand(Player,System->Id,Ship.Id,EPaxSalvageChoice::Materials)).Ok();
                });
            const TCHAR* RouteText=bShipReady ? TEXT("Schiff bereit: System öffnen und Bergung wählen.")
                : Domain->IsSystemDiscovered(Player,System->Id) ? TEXT("Schiff zum Fund schicken; Lage prüfen.")
                : TEXT("Unerkundet: Schiff zum Signal schicken.");
            const FString Route=FPaxLocalization::Translate(RouteText);
            ChangeText(SalvageSignalHint,Route+TEXT("\n")+FPaxLocalization::Format(
                TEXT("Sofort %d Energie / %d Leg. / %d %s ODER +%d FP/Min · 3 Min. Spielzeit."),
                Reward.Energy,Reward.Alloys,Reward.Influence,*FPaxLocalization::Translate(CampaignCurrencyCaption()),
                static_cast<int32>(FPaxCampaign::SalvageResearchRateBonus/100)));
        }
    }

    const auto Local = std::find_if(Sites.begin(), Sites.end(), [this](const auto& Site) { return Site.SystemId == SalvageContextSystem; });
    const bool bOpen = Local != Sites.end() && Local->Choice == EPaxSalvageChoice::None;
    const int64 AnalysisTicks = Local != Sites.end() && Local->ClaimedByEmpireId == Player && Local->Choice == EPaxSalvageChoice::Research
        ? Domain->GetSalvageResearchTicksRemaining(Player) : 0;
    Show(SalvageFrame, bOpen || AnalysisTicks > 0);
    Show(SalvageOptions, bOpen);
    if (bOpen)
    {
        const auto* Empire=Domain->FindEmpire(Player);
        const bool bActiveResearch=Empire && Empire->ResearchTechId!=0 && !Domain->IsResearchPaused(Player);
        ChangeText(SalvageResearchHint,FPaxLocalization::Translate(bActiveResearch
            ? TEXT("Bonus läuft sofort und wirkt nur bei laufender Forschung.")
            : TEXT("Keine Forschung aktiv: Die Bonuszeit läuft trotzdem sofort.")));
        if (auto* Currency = Cast<UTextBlock>(WidgetTree->FindWidget(TEXT("SalvageCurrencyLabel"))))
        {
            ChangeText(Currency, CampaignCurrencyCaption());
        }
        const FText RewardHint = FText::FromString(FPaxLocalization::Format(TEXT("Energie, Legierungen und %s sofort sichern."), *FPaxLocalization::Translate(CampaignCurrencyCaption())));
        if (!SalvageMaterials->GetToolTipText().EqualTo(RewardHint)) { FPaxUiTheme::SetToolTipText(SalvageMaterials, RewardHint); }
    }
    if (!bOpen)
    {
        Enable(SalvageMaterials, false);
        Enable(SalvageResearch, false);
        if (AnalysisTicks > 0)
        {
            ChangeText(SalvageStatus, FPaxLocalization::Translate(TEXT("Analyse läuft · ")) + ResearchBoostText(AnalysisTicks));
            const FSlateColor Tint(FPaxUiTheme::MetricColor(EPaxUiMetric::Research));
            if (SalvageStatus->GetColorAndOpacity()!=Tint) { SalvageStatus->SetColorAndOpacity(Tint); }
        }
        return;
    }

    int32 ShipId = 0;
    FString Status = FPaxLocalization::Translate(TEXT("Ein eigenes, einsatzbereites Schiff in dieses System bringen."));
    const auto TryShip = [&](const FPaxCampaignShip& Ship)
    {
        if (Ship.OwnerEmpireId != Player || Ship.Hull <= 0 || Ship.SystemId != SalvageContextSystem) { return false; }
        const auto Result = Domain->CanCommand(SalvageCommand(Player, SalvageContextSystem, Ship.Id, EPaxSalvageChoice::Materials));
        if (!Result)
        {
            Status = Availability(Result);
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
        {
            if (TryShip(Ship)) { break; }
        }
    }

    const bool bWaiting = Campaign->IsCommandPending();
    const bool bReady = ShipId > 0 && !bWaiting && !Campaign->HasEnded();
    const bool bResearchReady = bReady && Domain->CanCommand(SalvageCommand(Player, SalvageContextSystem, ShipId, EPaxSalvageChoice::Research));
    ChangeText(SalvageStatus, bWaiting ? FPaxLocalization::Translate(TEXT("Warte auf den Host …")) : Status);
    const FSlateColor Tint(bReady ? FPaxUiTheme::Ready() : bWaiting ? FPaxUiTheme::Amber() : FPaxUiTheme::Secondary());
    if (SalvageStatus->GetColorAndOpacity()!=Tint) { SalvageStatus->SetColorAndOpacity(Tint); }
    Enable(SalvageMaterials, bReady, SalvageContextSystem, ShipId);
    Enable(SalvageResearch, bResearchReady, SalvageContextSystem, ShipId);
}

void UPaxAppShellWidget::HandleSalvageAction(UPaxShellActionButton* Control)
{
    if (!Control->GetIsEnabled() || CurrentScreen != EPaxAppScreen::Galaxy || !AllowsOrderInput() || !Campaign
        || !Campaign->IsNetworkSynchronized() || !Campaign->HasActiveGame()) { return; }
    const auto* Domain = Campaign->GetCampaign();
    const int32 Player = Campaign->GetPlayerEmpireId();
    const int32 SystemId = Control->Id;
    const int32 Focused = HoloSystemWidget ? HoloSystemWidget->GetContextSystemId() : 0;
    if (Control == SalvageSignal)
    {
        const auto Sites = Domain->GetVisibleSalvageSites(Player);
        const bool bKnown = std::any_of(Sites.begin(), Sites.end(), [SystemId](const auto& Site)
            { return Site.SystemId == SystemId && Site.Choice == EPaxSalvageChoice::None; });
        if (Focused == 0 && bKnown) { OnSystemFocusRequested.Broadcast(SystemId); }
        return;
    }
    if (Focused <= 0 || Focused != SystemId || Campaign->IsCommandPending()) { return; }

    const auto Choice = Control == SalvageResearch ? EPaxSalvageChoice::Research : EPaxSalvageChoice::Materials;
    const auto Order = SalvageCommand(Player, SystemId, Control->Aux, Choice);
    if (Submit(Order) && !Campaign->IsCommandPending())
    {
        NotifyResult(true, Choice == EPaxSalvageChoice::Research ? TEXT("Fundanalyse gestartet.") : TEXT("Rohstoffe geborgen."));
    }
}
