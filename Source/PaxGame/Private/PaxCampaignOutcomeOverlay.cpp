#include "PaxHullPanel.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignGoal.h"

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
#include "PaxShipIdentity.h"
#include "PaxTextBlock.h"
#include "PaxUiTheme.h"
#include "PaxShellActionButton.h"

namespace
{
    FString OutcomeSystemName(const FPaxCampaign& Domain, const int32 SystemId)
    {
        const auto* System = Domain.FindSystem(SystemId);
        return System ? UTF8_TO_TCHAR(System->Name.c_str()) : FPaxLocalization::Translate(TEXT("Unbekannter Ort"));
    }

    FString OutcomeBestHighlight(const FPaxCampaign& Domain, const int32 Player, const int32 Founded,
        const int32 FirstFoundedPlanet, const FString& TimeText)
    {
        // The best own veteran first: it turns the final statistics into a story.
        int32 BestShipId = 0, BestWins = 0, BestKills = 0, BestBattles = 0;
        uint64 BestDamage = 0;
        for (const auto& Ship : Domain.GetState().Ships)
        {
            if (Ship.OwnerEmpireId != Player) { continue; }
            const FPaxShipVeteranRecord Record = FPaxShipIdentity::VeteranRecord(Domain, Ship.Id);
            if (Record.Battles <= 0) { continue; }
            if (BestShipId == 0 || Record.Wins > BestWins
                || (Record.Wins == BestWins && (Record.Kills > BestKills
                    || (Record.Kills == BestKills && Record.DamageDealt > BestDamage))))
            {
                BestShipId = Ship.Id; BestWins = Record.Wins; BestKills = Record.Kills;
                BestBattles = Record.Battles; BestDamage = Record.DamageDealt;
            }
        }
        if (BestShipId > 0)
        {
            const FString Detail = FPaxLocalization::Format(TEXT("„%s“ · %d Einsätze · %d Siege · %d Abschüsse"),
                *FPaxShipIdentity::CallsignFor(Domain, BestShipId), BestBattles, BestWins, BestKills);
            return FPaxLocalization::Format(TEXT("Höhepunkt: %s"), *Detail);
        }
        // Otherwise the defining battle of the campaign.
        const FPaxCampaignBattleReport* FeaturedBattle = nullptr;
        for (const auto& Report : Domain.GetState().BattleReports)
        {
            bool bInvolved = false;
            for (const auto& Participant : Report.Participants)
            {
                if (Participant.OwnerEmpireId == Player) { bInvolved = true; break; }
            }
            if (!bInvolved) { continue; }
            if (!FeaturedBattle || Report.WinnerEmpireId == Player) { FeaturedBattle = &Report; }
            if (Report.WinnerEmpireId == Player) { break; }
        }
        if (FeaturedBattle)
        {
            const TCHAR* ResultWord = FeaturedBattle->WinnerEmpireId == Player ? TEXT("Sieg")
                : FeaturedBattle->WinnerEmpireId < 0 ? TEXT("Unentschieden") : TEXT("Niederlage");
            const double Seconds = FeaturedBattle->EndedTick >= FeaturedBattle->StartedTick
                ? static_cast<double>(FeaturedBattle->EndedTick - FeaturedBattle->StartedTick) * FPaxCampaign::TickSeconds : 0.0;
            const FString Detail = FPaxLocalization::Format(TEXT("Gefecht bei %s · %s · %.1f s"),
                *OutcomeSystemName(Domain, FeaturedBattle->SystemId), *FPaxLocalization::Translate(ResultWord), Seconds);
            return FPaxLocalization::Format(TEXT("Höhepunkt: %s"), *Detail);
        }
        // Otherwise the first founded colony or the campaign duration itself.
        if (Founded > 0)
        {
            FString ColonyLabel = FPaxLocalization::Translate(TEXT("neue Kolonie"));
            if (const auto* Planet = Domain.FindPlanet(FirstFoundedPlanet))
            {
                const auto* System = Domain.FindSystem(Planet->SystemId);
                if (System)
                {
                    ColonyLabel = FString::Printf(TEXT("%s %d"), UTF8_TO_TCHAR(System->Name.c_str()), Planet->OrbitIndex + 1);
                }
            }
            const FString Detail = FPaxLocalization::Format(TEXT("Kolonie %s gegründet"), *ColonyLabel);
            return FPaxLocalization::Format(TEXT("Höhepunkt: %s"), *Detail);
        }
        return FPaxLocalization::Format(TEXT("Höhepunkt: %s"),
            *FPaxLocalization::Format(TEXT("Kampagne in %s abgeschlossen"), *TimeText));
    }
}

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
    Size->SetWidthOverride(560);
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
    OutcomeTitle->SetFont(FPaxUiTheme::Font(44, true, true));
    OutcomeTitle->SetJustification(ETextJustify::Center);
    Body->AddChildToVerticalBox(OutcomeTitle)->SetPadding(FMargin(0, 4, 0, 4));
    OutcomeSummary = Text(Body, FString(), 16, false, TEXT("CampaignOutcomeSummary"));
    OutcomeSummary->SetJustification(ETextJustify::Center);
    if (auto* SummarySlot = Cast<UVerticalBoxSlot>(OutcomeSummary->Slot)) { SummarySlot->SetPadding(FMargin(0, 0, 0, 6)); }
    OutcomeStatistics = Text(Body, FString(), 13, true, TEXT("CampaignOutcomeStatistics"));
    OutcomeStatistics->SetJustification(ETextJustify::Center);

    // The highlights sit in their own solid panel so the closing screen reads
    // as a earned summary instead of one dense statistics sentence.
    auto* HighlightsCard = WidgetTree->ConstructWidget<UPaxHullPanel>(UPaxHullPanel::StaticClass(), TEXT("CampaignOutcomeHighlightsPanel"));
    FPaxUiTheme::ApplyPanel(HighlightsCard, true);
    HighlightsCard->SetPadding(FMargin(16, 11));
    auto* HighlightsLayout = Body->AddChildToVerticalBox(HighlightsCard);
    HighlightsLayout->SetPadding(FMargin(0, 14, 0, 0));
    auto* HighlightsBody = WidgetTree->ConstructWidget<UVerticalBox>();
    HighlightsCard->SetContent(HighlightsBody);
    UTextBlock* HighlightsHeading = Text(HighlightsBody, TEXT("HÖHEPUNKTE"), 11, false);
    FPaxUiTheme::ApplyText(HighlightsHeading, 11, false, true);
    HighlightsHeading->SetColorAndOpacity(FPaxUiTheme::Cyan());
    HighlightsHeading->SetAutoWrapText(false);
    OutcomeHighlights = Text(HighlightsBody, FString(), 13, false, TEXT("CampaignOutcomeHighlights"));
    OutcomeHighlights->SetJustification(ETextJustify::Left);
    if (auto* HighlightSlot = Cast<UVerticalBoxSlot>(OutcomeHighlights->Slot)) { HighlightSlot->SetPadding(FMargin(0, 5, 0, 0)); }

    UHorizontalBox* Actions = WidgetTree->ConstructWidget<UHorizontalBox>();
    auto* ActionsSlot = Body->AddChildToVerticalBox(Actions);
    ActionsSlot->SetPadding(FMargin(0, 18, 0, 0));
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
        if (auto* Slot = Cast<UButtonSlot>(Label->Slot)) { Slot->SetPadding(FMargin(18, 11)); }
        Actions->AddChildToHorizontalBox(Control)->SetPadding(FMargin(4, 0));
        return Control;
    };
    OutcomeReviewButton = AddAction(TEXT("CampaignOutcomeReview"), TEXT("Karte ansehen"), EPaxUiTone::Action);
    OutcomeReviewButton->OnClicked.AddDynamic(this, &UPaxAppShellWidget::DismissCampaignOutcome);
    UButton* Leave = AddAction(TEXT("CampaignOutcomeLeave"), TEXT("Hauptmenü"), EPaxUiTone::Navigation);
    Leave->OnClicked.AddDynamic(this, &UPaxAppShellWidget::LeaveFinishedCampaign);

    UTextBlock* ActionHint = Text(Body, TEXT("Karte ansehen öffnet den Rückblick; Befehle sind gesperrt."), 11, true, TEXT("CampaignOutcomeActionHint"));
    ActionHint->SetJustification(ETextJustify::Center);
    if (auto* HintSlot = Cast<UVerticalBoxSlot>(ActionHint->Slot)) { HintSlot->SetPadding(FMargin(0, 9, 0, 0)); }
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
            const EPaxCampaignOutcomeReason Reason = Domain.GetOutcomeReason(Player);
            FString Summary;
            if (!bDraw && Reason == EPaxCampaignOutcomeReason::Goal)
            {
                // A goal defeat shows the winner's reached goal, not the player's own progress.
                int32 GoalOwner = Player;
                if (!bVictory)
                {
                    int32 BestProgress = -1;
                    for (const auto& Empire : Domain.GetState().Empires)
                    {
                        const FPaxCampaignGoalProgress Candidate = Domain.GetGoalProgress(Empire.Id);
                        if (Empire.Id != Player && Candidate.bReached && Candidate.Current > BestProgress) { BestProgress = Candidate.Current; GoalOwner = Empire.Id; }
                    }
                }
                const FPaxCampaignGoalProgress GoalProgress = Domain.GetGoalProgress(GoalOwner);
                Summary = FPaxLocalization::Format(bVictory
                    ? TEXT("Urteil: Sieg. Partieziel erreicht: %s (%s).")
                    : TEXT("Urteil: Niederlage. Das gegnerische Reich hat sein Partieziel erreicht: %s (%s)."),
                    *FPaxCampaignGoalTracker::GoalName(GoalProgress.Goal), *FPaxCampaignGoalTracker::SummaryText(GoalProgress));
            }
            else
            {
                Summary = FPaxLocalization::Translate(bVictory
                    ? TEXT("Urteil: Sieg. Das gegnerische Reich hat keine bewohnte Kolonie und kein einsatzfähiges Schiff mehr.")
                    : bDraw ? TEXT("Urteil: Unentschieden. Beide Reiche haben ihre letzte Kolonie und ihr letztes Schiff verloren.")
                    : TEXT("Urteil: Niederlage. Dein Reich hat seine letzte Kolonie und sein letztes Schiff verloren."));
            }
            OutcomeSummary->SetText(FText::FromString(Summary));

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
            // research unlocks, founded colonies, fought battles and losses.
            const auto* Empire = Domain.FindEmpire(Player);
            const int32 ResearchDone = Empire ? static_cast<int32>(Empire->CompletedTechIds.size()) : 0;
            int32 Founded = 0, FirstFoundedPlanet = 0, ShipsLost = 0, BattlesWon = 0, BattlesLost = 0;
            for (const auto& Event : Domain.GetState().Events)
            {
                if (Event.EmpireId != Player) { continue; }
                if (Event.Kind == EPaxCampaignEventKind::Colonized)
                {
                    if (Founded == 0) { FirstFoundedPlanet = Event.EntityId; }
                    ++Founded;
                }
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
            TArray<FString> Lines;
            Lines.Add(FPaxLocalization::Format(TEXT("Forschung: %d Technologien freigeschaltet"), ResearchDone));
            Lines.Add(FPaxLocalization::Format(TEXT("Kolonien gegründet: %d · noch gehalten: %d"), Founded, Colonies));
            Lines.Add(FPaxLocalization::Format(TEXT("Gefechte: %d gewonnen / %d verloren"), BattlesWon, BattlesLost));
            Lines.Add(FPaxLocalization::Format(TEXT("Flotte: %d Schiffe verloren · %d einsatzbereit"), ShipsLost, Ships));
            Lines.Add(OutcomeBestHighlight(Domain, Player, Founded, FirstFoundedPlanet, Campaign->GetTimeText()));
            OutcomeHighlights->SetText(FText::FromString(FString::Join(Lines, TEXT("\n"))));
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
