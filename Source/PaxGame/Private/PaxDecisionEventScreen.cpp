#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxGameAudioSubsystem.h"
#include "PaxShellActionButton.h"
#include "PaxUiTheme.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

namespace
{
FString DecisionEventUi(const char* Value)
{
    return FPaxLocalization::Translate(UTF8_TO_TCHAR(Value));
}

FString DecisionEventTimeText(uint64 Ticks)
{
    const int64 Seconds = static_cast<int64>((Ticks + 9) / 10);
    return FString::Printf(TEXT("%lld:%02lld"), Seconds / 60, Seconds % 60);
}

void SetDecisionText(UTextBlock* Label, const FString& RawValue)
{
    if (!Label) { return; }
    const FString Value = FPaxLocalization::Translate(RawValue);
    if (!Label->GetText().EqualTo(FText::FromString(Value))) { Label->SetText(FText::FromString(Value)); }
}

float DecisionEventCardMaxHeight(float ViewportHeight)
{
    return ViewportHeight > 240.f ? FMath::Clamp(ViewportHeight - 140.f, 280.f, 620.f) : 560.f;
}
}

void UPaxAppShellWidget::BuildDecisionEventPanel(UVerticalBox* Content)
{
    const auto* Domain = Campaign && Campaign->HasActiveGame() ? Campaign->GetCampaign() : nullptr;
    if (!Domain || Domain->GetState().Setup.DecisionEventsVersion != 1 || !Content) { return; }
    if (!DecisionEventSection)
    {
        DecisionEventSection = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("DecisionEventSection"));
        Text(DecisionEventSection, TEXT("Ereignisse & Entscheidungen"), 20);
        Text(DecisionEventSection, TEXT("Zwölf deterministische Ereignisse verlangen eine Antwort. Die Ereigniskarte zeigt jede Wirkung vor der Wahl; jede Antwort wirkt genau einmal."),
            12, true)->SetWrapTextAt(440);
        DecisionEventStatusText = Text(DecisionEventSection, TEXT(""), 15, false, TEXT("DecisionEventStatus"));
        DecisionEventStatusText->SetWrapTextAt(440);
        DecisionEventDetailText = Text(DecisionEventSection, TEXT(""), 12, true, TEXT("DecisionEventDetail"));
        DecisionEventDetailText->SetWrapTextAt(440);
        DecisionEventOpenButton = Button(DecisionEventSection, TEXT("Ereignis öffnen"), TEXT("DecisionEventOpen"), 0, 0,
            TEXT("DecisionEventOpen"), false, TEXT("Öffnet die Ereigniskarte mit allen Antworten und ihrer sichtbaren Wirkung."));
        CastChecked<USizeBox>(DecisionEventOpenButton->GetParent())->SetMinDesiredHeight(38);
    }
    else
    {
        DecisionEventSection->RemoveFromParent();
    }
    Content->AddChildToVerticalBox(DecisionEventSection);
    RefreshDecisionEventPanel();
}

void UPaxAppShellWidget::RefreshDecisionEventPanel()
{
    if (!Campaign || !Campaign->HasActiveGame() || !DecisionEventStatusText || !DecisionEventDetailText) { return; }
    const auto* Domain = Campaign->GetCampaign();
    if (!Domain || Domain->GetState().Setup.DecisionEventsVersion != 1) { return; }
    const auto& State = Domain->GetState();
    const bool bOwner = Campaign->GetPlayerEmpireId() == State.PlayerEmpireId;
    const auto* Open = bOwner ? Domain->FindOpenDecisionEvent() : nullptr;
    FString Status;
    FString Detail;
    FLinearColor Tint = FPaxUiTheme::Secondary();
    if (Open)
    {
        const auto* Definition = Domain->GetDecisionEventDefinition(Open->EventId);
        const FString Title = Definition ? DecisionEventUi(Definition->Title.c_str()) : FPaxLocalization::Format(TEXT("Ereignis #%d"), Open->EventId);
        Status = FPaxLocalization::Format(TEXT("Offen: %s"), *Title);
        Detail = FPaxLocalization::Translate(TEXT("Eine Antwort ist nötig. Die Ereigniskarte zeigt alle Optionen mit ihrer genauen Wirkung vor der Wahl."));
        Tint = FPaxUiTheme::Amber();
    }
    else if (State.DecisionEvents.size() >= FPaxCampaign::MaxDecisionEvents)
    {
        Status = FPaxLocalization::Translate(TEXT("Alle 12 Ereignisse entschieden."));
        Detail = FPaxLocalization::Format(TEXT("%d/%d Ereignisse bearbeitet. Die Ereigniskarte bleibt bis zum Partieende geschlossen."),
            static_cast<int32>(State.DecisionEvents.size()), static_cast<int32>(FPaxCampaign::MaxDecisionEvents));
    }
    else
    {
        const uint64 Remaining = State.NextDecisionEventTick > State.Tick ? State.NextDecisionEventTick - State.Tick : 0;
        Status = FPaxLocalization::Format(TEXT("Nächstes Ereignis in %s"), *DecisionEventTimeText(Remaining));
        Detail = FPaxLocalization::Format(TEXT("%d/%d Ereignisse bearbeitet. Der Zeitplan folgt fest aus dem Seed; zwischen zwei Ereignissen liegen mindestens %d Ticks Sperre."),
            static_cast<int32>(State.DecisionEvents.size()), static_cast<int32>(FPaxCampaign::MaxDecisionEvents),
            static_cast<int32>(FPaxCampaign::DecisionEventRepeatLockTicks));
        Tint = FPaxUiTheme::Secondary();
    }
    SetDecisionText(DecisionEventStatusText, Status);
    DecisionEventStatusText->SetColorAndOpacity(FSlateColor(Tint));
    SetDecisionText(DecisionEventDetailText, Detail);
    if (DecisionEventOpenButton)
    {
        const bool bEnabled = bOwner && Open != nullptr && !Campaign->HasEnded();
        if (DecisionEventOpenButton->GetIsEnabled() != bEnabled) { DecisionEventOpenButton->SetIsEnabled(bEnabled); }
    }
}

void UPaxAppShellWidget::OpenDecisionEventCard()
{
    if (!Campaign || !Campaign->HasActiveGame() || !ModalHost || !WidgetTree) { return; }
    const auto* Domain = Campaign->GetCampaign();
    const auto* Open = Domain ? Domain->FindOpenDecisionEvent() : nullptr;
    if (!Open || Campaign->GetPlayerEmpireId() != Domain->GetState().PlayerEmpireId) { return; }
    const auto* Definition = Domain->GetDecisionEventDefinition(Open->EventId);
    if (!Definition) { return; }
    bHelpOpen = false;
    ModalHost->ClearChildren();
    auto* Choices = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("DecisionEventChoices"));
    Heading(Choices, DecisionEventUi(Definition->Title.c_str()),
        TEXT("Ereignis · Eine Antwort wählen. Die angezeigte Wirkung gilt sofort und genau einmal."));
    auto* Narrative = Text(Choices, DecisionEventUi(Definition->Narrative.c_str()), 14, false, TEXT("DecisionEventNarrative"));
    if (Narrative) { Narrative->SetWrapTextAt(380.f); }
    UPaxShellActionButton* First = nullptr;
    const bool bPending = Campaign->IsCommandPending() || Campaign->HasEnded();
    for (const auto& Option : Definition->Options)
    {
        const auto Preview = Domain->PreviewDecisionOption(Open->EventId, Option.Id);
        const FString PreviewText = FPaxLocalization::Translate(UTF8_TO_TCHAR(FPaxCampaign::FormatDecisionEffect(Preview).c_str()));
        const FName TextName(*FString::Printf(TEXT("DecisionEventOptionText%d"), Option.Id));
        const FName ButtonName(*FString::Printf(TEXT("DecisionEventOption%d"), Option.Id));
        const FString OptionLine = FPaxLocalization::Format(TEXT("%s · Wirkung: %s\n%s"),
            *DecisionEventUi(Option.Label.c_str()), *PreviewText, *DecisionEventUi(Option.Hint.c_str()));
        auto* OptionText = Text(Choices, OptionLine, 13, false, TextName);
        if (OptionText) { OptionText->SetWrapTextAt(380.f); }
        auto* Control = Button(Choices, FPaxLocalization::Format(TEXT("Antwort %d wählen"), Option.Id),
            TEXT("DecisionEventOption"), Option.Id, 0, ButtonName, !bPending,
            TEXT("Wendet die angezeigte Wirkung genau einmal an."));
        FPaxUiTheme::SetToolTipText(Control, FText::FromString(FPaxLocalization::Format(TEXT("%s\nWirkung: %s"),
            *DecisionEventUi(Option.Hint.c_str()), *PreviewText)));
        if (!First) { First = Control; }
    }
    // The whole card scrolls inside a bounded height so a three-answer card stays operable
    // at 1280x720 and with larger text. Nothing is clipped without a scroll path.
    auto* Scroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("DecisionEventScroll"));
    Scroll->SetConsumeMouseWheel(EConsumeMouseWheel::WhenScrollingPossible);
    Scroll->SetAllowOverscroll(false);
    Scroll->SetClipping(EWidgetClipping::ClipToBounds);
    Scroll->AddChild(Choices);
    const float MaxCardHeight = DecisionEventCardMaxHeight(static_cast<float>(LastTickGeometry.GetLocalSize().Y));
    auto* ScrollSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("DecisionEventScrollSize"));
    ScrollSize->SetMaxDesiredHeight(MaxCardHeight);
    ScrollSize->SetContent(Scroll);
    ModalHost->AddChildToVerticalBox(ScrollSize);
    DecisionEventScrollSize = ScrollSize;
    DecisionEventScrollCap = MaxCardHeight;
    DecisionEventScrollOwner = Scroll;
    bDecisionModalOpen = true;
    DecisionModalEventId = Open->EventId;
    OpenModal(nullptr, First);
}

void UPaxAppShellWidget::MaybeOpenDecisionEventCard()
{
    if (!Campaign || !Campaign->HasActiveGame() || !ModalFrame || !ModalHost || !WidgetTree) { return; }
    const auto* Domain = Campaign->GetCampaign();
    if (!Domain) { return; }
    const bool bOwner = Campaign->GetPlayerEmpireId() == Domain->GetState().PlayerEmpireId;
    const auto* Open = bOwner ? Domain->FindOpenDecisionEvent() : nullptr;
    const int32 OpenId = Open ? Open->EventId : 0;
    if (bDecisionModalOpen)
    {
        if (OpenId && DecisionModalEventId == OpenId) { return; }
        bDecisionModalOpen = false;
        DecisionModalEventId = 0;
        DecisionEventScrollSize = nullptr;
        DecisionEventScrollCap = -1.f;
        DecisionEventScrollOwner.Reset();
        CloseModal(false);
        if (!OpenId) { return; }
    }
    if (!OpenId)
    {
        DecisionEventScrollSize = nullptr;
        DecisionEventScrollCap = -1.f;
        DecisionEventScrollOwner.Reset();
        return;
    }
    // On the empire screen the decision panel is the event surface: it shows the open
    // state and its "Ereignis öffnen" button opens the card. Every other game screen
    // still opens the card automatically.
    if (CurrentScreen == EPaxAppScreen::Empire) { return; }
    if (CurrentScreen < EPaxAppScreen::Galaxy || IsCampaignOutcomeOpen()
        || ModalFrame->GetVisibility() != ESlateVisibility::Collapsed || bHelpOpen) { return; }
    OpenDecisionEventCard();
}

void UPaxAppShellWidget::RefreshDecisionEventCardBounds()
{
    if (!DecisionEventScrollSize) { return; }
    const float Cap = DecisionEventCardMaxHeight(static_cast<float>(LastTickGeometry.GetLocalSize().Y));
    if (FMath::IsNearlyEqual(Cap, DecisionEventScrollCap, 0.5f)) { return; }
    DecisionEventScrollCap = Cap;
    DecisionEventScrollSize->SetMaxDesiredHeight(Cap);
}
