#include "PaxHullPanel.h"
#include "PaxAppShellWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateColorBrush.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "PaxCampaignSubsystem.h"
#include "PaxTextBlock.h"
#include "PaxUiTheme.h"
#include "PaxShellActionButton.h"

void UPaxAppShellWidget::BuildCampaignOutcomeOverlay(UOverlay* Root)
{
    OutcomeBackdrop = WidgetTree->ConstructWidget<UPaxHullPanel>(UPaxHullPanel::StaticClass(), TEXT("CampaignOutcome"));
    OutcomeBackdrop->SetBrush(FSlateColorBrush(FLinearColor::White));
    OutcomeBackdrop->SetBrushColor(FLinearColor(0.015f, 0.025f, 0.045f, 0.82f));
    OutcomeBackdrop->SetVerticalAlignment(VAlign_Center);
    OutcomeBackdrop->SetHorizontalAlignment(HAlign_Fill);
    OutcomeBackdrop->SetPadding(FMargin(20));
    OutcomeBackdrop->SetVisibility(ESlateVisibility::Collapsed);
    UOverlaySlot* BackdropSlot = Root->AddChildToOverlay(OutcomeBackdrop);
    BackdropSlot->SetHorizontalAlignment(HAlign_Fill);
    BackdropSlot->SetVerticalAlignment(VAlign_Fill);

    UScaleBox* Fit = WidgetTree->ConstructWidget<UScaleBox>();
    Fit->SetStretch(EStretch::ScaleToFit);
    Fit->SetStretchDirection(EStretchDirection::DownOnly);
    OutcomeBackdrop->SetContent(Fit);
    USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>();
    Size->SetWidthOverride(480);
    Fit->AddChild(Size);

    UBorder* Card = WidgetTree->ConstructWidget<UPaxHullPanel>();
    FPaxUiTheme::ApplyPanel(Card, true);
    Card->SetPadding(FMargin(30, 24));
    Size->SetContent(Card);
    UVerticalBox* Body = WidgetTree->ConstructWidget<UVerticalBox>();
    Card->SetContent(Body);

    UTextBlock* Eyebrow = Text(Body, TEXT("KAMPAGNENABSCHLUSS"), 11, true);
    Eyebrow->SetJustification(ETextJustify::Center);
    OutcomeTitle = WidgetTree->ConstructWidget<UPaxTextBlock>(UPaxTextBlock::StaticClass(), TEXT("CampaignOutcomeTitle"));
    OutcomeTitle->SetFont(FPaxUiTheme::Font(42, true, true));
    OutcomeTitle->SetJustification(ETextJustify::Center);
    Body->AddChildToVerticalBox(OutcomeTitle)->SetPadding(FMargin(0, 6, 0, 8));
    OutcomeSummary = Text(Body, FString(), 16);
    OutcomeSummary->SetJustification(ETextJustify::Center);
    OutcomeStatistics = Text(Body, FString(), 13, true);
    OutcomeStatistics->SetJustification(ETextJustify::Center);
    OutcomeHighlights = Text(Body, FString(), 13, true, TEXT("CampaignOutcomeHighlights"));
    OutcomeHighlights->SetJustification(ETextJustify::Center);
    if (auto* HighlightSlot = Cast<UVerticalBoxSlot>(OutcomeHighlights->Slot)) { HighlightSlot->SetPadding(FMargin(0, 4, 0, 0)); }

    UHorizontalBox* Actions = WidgetTree->ConstructWidget<UHorizontalBox>();
    auto* ActionsSlot = Body->AddChildToVerticalBox(Actions);
    ActionsSlot->SetPadding(FMargin(0, 20, 0, 0));
    ActionsSlot->SetHorizontalAlignment(HAlign_Center);
    auto AddAction = [this, Actions](FName Name, const TCHAR* Caption, EPaxUiTone Tone)
    {
        auto* Control = WidgetTree->ConstructWidget<UPaxShellActionButton>(UPaxShellActionButton::StaticClass(), Name);
        Control->InitializeAction(Name);
        FPaxUiTheme::ApplyButton(Control, Tone);
        UTextBlock* Label = WidgetTree->ConstructWidget<UPaxTextBlock>();
        FPaxUiTheme::ApplyText(Label, 13, false, true);
        Label->SetText(FText::FromString(FPaxLocalization::Translate(Caption)));
        Label->SetJustification(ETextJustify::Center);
        Label->SetColorAndOpacity(FSlateColor::UseForeground());
        Label->SetVisibility(ESlateVisibility::HitTestInvisible);
        Control->SetContent(Label);
        if (auto* Slot = Cast<UButtonSlot>(Label->Slot)) { Slot->SetPadding(FMargin(16, 11)); }
        Actions->AddChildToHorizontalBox(Control)->SetPadding(FMargin(4, 0));
        return Control;
    };
    OutcomeReviewButton = AddAction(TEXT("CampaignOutcomeReview"), TEXT("Karte ansehen"), EPaxUiTone::Action);
    OutcomeReviewButton->OnClicked.AddDynamic(this, &UPaxAppShellWidget::DismissCampaignOutcome);
    UButton* Leave = AddAction(TEXT("CampaignOutcomeLeave"), TEXT("Hauptmenü"), EPaxUiTone::Navigation);
    Leave->OnClicked.AddDynamic(this, &UPaxAppShellWidget::LeaveFinishedCampaign);
}

void UPaxAppShellWidget::RefreshCampaignOutcomeOverlay()
{
    if (!OutcomeBackdrop) { return; }
    const EPaxCampaignOutcome Outcome = Campaign && Campaign->IsNetworkSynchronized()
        ? Campaign->GetOutcome() : EPaxCampaignOutcome::Ongoing;
    const uint64 Generation = Campaign ? Campaign->GetPresentationGeneration() : 0;
    if (Generation != OutcomeGeneration || Outcome != LastDisplayedOutcome)
    {
        OutcomeGeneration = Generation;
        LastDisplayedOutcome = Outcome;
        bOutcomeDismissed = false;
        if (Outcome != EPaxCampaignOutcome::Ongoing)
        {
            const FPaxCampaign& Domain = *Campaign->GetCampaign();
            const int32 Player = Campaign->GetPlayerEmpireId();
            const bool bVictory = Outcome == EPaxCampaignOutcome::Victory;
            const bool bDraw = Outcome == EPaxCampaignOutcome::Draw;
            OutcomeTitle->SetText(FText::FromString(FPaxLocalization::Translate(bVictory ? TEXT("Sieg") : bDraw ? TEXT("Unentschieden") : TEXT("Niederlage"))));
            OutcomeSummary->SetText(FText::FromString(FPaxLocalization::Translate(bVictory ? TEXT("Du hast das gegnerische Reich ausgeschaltet.")
                : bDraw ? TEXT("Beide Reiche wurden ausgeschaltet.")
                : TEXT("Dein Reich hat seine letzte Kolonie und sein letztes Schiff verloren."))));

            int32 Colonies = 0;
            int32 Ships = 0;
            for (const auto& Planet : Domain.GetState().Planets)
            {
                if (Planet.OwnerEmpireId == Player && !Planet.bDestroyed && Planet.Population > 0) { ++Colonies; }
            }
            for (const auto& Ship : Domain.GetState().Ships)
            {
                if (Ship.OwnerEmpireId == Player && Ship.Hull > 0) { ++Ships; }
            }
            OutcomeStatistics->SetText(FText::FromString(FPaxLocalization::Format(
                TEXT("%s   ·   Kolonien %d   ·   Schiffe %d"), *Campaign->GetTimeText(), Colonies, Ships)));

            // Final overview adds campaign progress from the recorded history:
            // completed research, founded colonies, fought battles and losses.
            const auto* Empire = Domain.FindEmpire(Player);
            const int32 ResearchDone = Empire ? static_cast<int32>(Empire->CompletedTechIds.size()) : 0;
            int32 Founded = 0, ShipsLost = 0, BattlesWon = 0, BattlesLost = 0;
            for (const auto& Event : Domain.GetState().Events)
            {
                if (Event.EmpireId != Player) { continue; }
                if (Event.Kind == EPaxCampaignEventKind::Colonized) { ++Founded; }
                else if (Event.Kind == EPaxCampaignEventKind::ShipDestroyed) { ++ShipsLost; }
            }
            for (const auto& Report : Domain.GetState().BattleReports)
            {
                bool bPlayerInvolved = false;
                for (const auto& Participant : Report.Participants)
                {
                    if (Participant.OwnerEmpireId == Player) { bPlayerInvolved = true; break; }
                }
                if (!bPlayerInvolved) { continue; }
                if (Report.WinnerEmpireId == Player) { ++BattlesWon; }
                else if (Report.WinnerEmpireId >= 0) { ++BattlesLost; }
            }
            OutcomeHighlights->SetText(FText::FromString(FPaxLocalization::Format(
                TEXT("Forschung %d   ·   Kolonien gegründet %d   ·   Gefechte %d gewonnen / %d verloren   ·   Schiffe verloren %d"),
                ResearchDone, Founded, BattlesWon, BattlesLost, ShipsLost)));
        }
    }

    const FSlateColor Tone(Outcome == EPaxCampaignOutcome::Victory ? FPaxUiTheme::Ready()
        : Outcome == EPaxCampaignOutcome::Defeat ? FPaxUiTheme::Coral() : FPaxUiTheme::Amber());
    if (!(OutcomeTitle->GetColorAndOpacity() == Tone)) { OutcomeTitle->SetColorAndOpacity(Tone); }
    const bool bShow = Outcome != EPaxCampaignOutcome::Ongoing && !bOutcomeDismissed
        && CurrentScreen >= EPaxAppScreen::Galaxy;
    if (bShow == IsCampaignOutcomeOpen()) { return; }
    OutcomeBackdrop->SetVisibility(bShow ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    if (bShow)
    {
        CloseModal();
        FadeWorkspace(OutcomeBackdrop);
        if (GetOwningPlayer() && IsInViewport()) { OutcomeReviewButton->SetUserFocus(GetOwningPlayer()); }
    }
}

bool UPaxAppShellWidget::IsCampaignOutcomeOpen() const
{
    return OutcomeBackdrop && OutcomeBackdrop->IsVisible();
}

bool UPaxAppShellWidget::DismissCampaignOutcomeIfOpen()
{
    if (!IsCampaignOutcomeOpen()) { return false; }
    DismissCampaignOutcome();
    return true;
}

void UPaxAppShellWidget::DismissCampaignOutcome()
{
    bOutcomeDismissed = true;
    RefreshCampaignOutcomeOverlay();
    if (CurrentScreen != EPaxAppScreen::Galaxy) { ShowScreen(EPaxAppScreen::Galaxy); }
    else { FocusStrategyInput(); }
}

void UPaxAppShellWidget::LeaveFinishedCampaign()
{
    bOutcomeDismissed = true;
    ShowScreen(EPaxAppScreen::Title);
}
