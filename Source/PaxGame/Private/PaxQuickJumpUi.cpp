#include "PaxAppShellWidget.h"
#include "PaxQuickJump.h"
#include "PaxUiTheme.h"
#include "PaxShellActionButton.h"
#include "PaxGameAudioSubsystem.h"
#include "PaxGalaxyPlayerController.h"
#include "PaxCampaignSubsystem.h"
#include "FPaxResearchCatalog.h"

#include <algorithm>

#include "Blueprint/WidgetTree.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/Spacer.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

namespace
{
    constexpr int32 QuickJumpMaxVisibleResults = 6;

    FString QuickUi(const FString& Value)
    {
        return FPaxLocalization::Translate(Value);
    }

    FString QuickKindCaption(PaxQuickJump::EPaxQuickJumpKind Kind)
    {
        switch (Kind)
        {
        case PaxQuickJump::EPaxQuickJumpKind::Screen: return TEXT("Bereich");
        case PaxQuickJump::EPaxQuickJumpKind::Planet: return TEXT("Kolonie");
        case PaxQuickJump::EPaxQuickJumpKind::Ship: return TEXT("Schiff");
        case PaxQuickJump::EPaxQuickJumpKind::System: return TEXT("System");
        case PaxQuickJump::EPaxQuickJumpKind::Research: return TEXT("Forschung");
        default: return FString();
        }
    }

    FString QuickJumpDetail(const PaxQuickJump::FPaxQuickJumpEntry& Entry)
    {
        const FString Caption = QuickUi(QuickKindCaption(Entry.Kind));
        const FString Detail = QuickUi(Entry.Detail);
        if (Detail.IsEmpty()) { return Caption; }
        if (Entry.Kind == PaxQuickJump::EPaxQuickJumpKind::Screen) { return Detail; }
        return FString::Printf(TEXT("%s · %s"), *Caption, *Detail);
    }
}

void UPaxAppShellWidget::OpenQuickJump()
{
    if (!ModalHost || !WidgetTree || !Campaign || !Campaign->HasActiveGame() || !Campaign->IsNetworkSynchronized()) { return; }
    if (CurrentScreen < EPaxAppScreen::Galaxy || IsCampaignOutcomeOpen() || IsGamepadModalOpen()) { return; }
    QuickJumpInput = nullptr;
    QuickJumpResults = nullptr;
    QuickJumpCount = nullptr;
    QuickJumpFeedback = nullptr;
    QuickJumpEntries.Reset();
    ModalHost->ClearChildren();
    Heading(ModalHost, TEXT("Schnellzugriff"),
        TEXT("Bereiche, Schiffe, Kolonien, Systeme und Forschung finden. Enter öffnet den ersten Treffer, Esc schließt."));
    QuickJumpInput = Input(ModalHost, FString(), TEXT("Suchen…"), TEXT("QuickJumpSearch"));
    if (QuickJumpInput)
    {
        QuickJumpInput->OnTextChanged.AddDynamic(this, &UPaxAppShellWidget::HandleQuickJumpChanged);
        QuickJumpInput->OnTextCommitted.AddDynamic(this, &UPaxAppShellWidget::HandleQuickJumpCommitted);
    }
    QuickJumpCount = Text(ModalHost, FString(), 11, true, TEXT("QuickJumpCount"));
    if (QuickJumpCount)
    {
        QuickJumpCount->SetAutoWrapText(false);
        QuickJumpCount->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
        QuickJumpCount->SetVisibility(ESlateVisibility::HitTestInvisible);
    }
    QuickJumpFeedback = Text(ModalHost, FString(), 12, false, TEXT("QuickJumpFeedback"));
    if (QuickJumpFeedback)
    {
        QuickJumpFeedback->SetColorAndOpacity(FSlateColor(FPaxUiTheme::Coral()));
        QuickJumpFeedback->SetAutoWrapText(true);
        QuickJumpFeedback->SetVisibility(ESlateVisibility::Collapsed);
    }
    QuickJumpResults = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("QuickJumpResults"));
    auto* ResultsScroll = WidgetTree->ConstructWidget<UScrollBox>();
    ResultsScroll->SetConsumeMouseWheel(EConsumeMouseWheel::Always);
    ResultsScroll->AddChild(QuickJumpResults);
    auto* ResultsSize = WidgetTree->ConstructWidget<USizeBox>();
    ResultsSize->SetMaxDesiredHeight(252);
    ResultsSize->SetContent(ResultsScroll);
    ModalHost->AddChildToVerticalBox(ResultsSize)->SetPadding(FMargin(0,4,0,4));
    Button(ModalHost, TEXT("Schließen"), TEXT("CloseModal"), 0, 0, TEXT("QuickJumpClose"));
    OpenModal(nullptr, QuickJumpInput);
    RefreshQuickJumpResults();
    if (auto* Audio = UPaxGameAudioSubsystem::Get(this)) { Audio->NotifyClick(TEXT("QuickJump")); }
}

void UPaxAppShellWidget::AddQuickJumpResult(UVerticalBox* Parent, const PaxQuickJump::FPaxQuickJumpEntry& Entry, int32 Index)
{
    if (!Parent) { return; }
    const FName Name(*FString::Printf(TEXT("QuickJumpResult%d"), Index));
    auto* Control = Button(Parent, FString(), TEXT("QuickJumpGo"), Entry.EntityId, static_cast<int32>(Entry.Kind), Name);
    if (!Control) { return; }
    FPaxUiTheme::ApplyButton(Control, EPaxUiTone::Navigation);
    auto* Cell = WidgetTree->ConstructWidget<UVerticalBox>();
    Cell->SetVisibility(ESlateVisibility::HitTestInvisible);
    auto* Title = Text(nullptr, Entry.Title, 13, false, NAME_None);
    if (Title)
    {
        Title->SetVisibility(ESlateVisibility::HitTestInvisible);
        Title->SetAutoWrapText(false);
        Title->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
        Title->SetColorAndOpacity(FSlateColor::UseForeground());
        Cell->AddChildToVerticalBox(Title);
    }
    auto* Detail = Text(nullptr, QuickJumpDetail(Entry), 10, true, NAME_None);
    if (Detail)
    {
        Detail->SetVisibility(ESlateVisibility::HitTestInvisible);
        Detail->SetAutoWrapText(false);
        Detail->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
        Cell->AddChildToVerticalBox(Detail);
    }
    Control->SetContent(Cell);
    FPaxUiTheme::SetToolTipText(Control, FText::FromString(QuickJumpDetail(Entry)));
    const auto* Domain = Campaign ? Campaign->GetCampaign() : nullptr;
    if (Entry.Kind == PaxQuickJump::EPaxQuickJumpKind::Research && Domain && Domain->GetState().Setup.bExpandedCatalog
        && FPaxResearchCatalog::Tech(Entry.EntityId))
    {
        const auto* Empire = Domain->FindEmpire(Campaign->GetPlayerEmpireId());
        const bool bIsHead = Empire && Empire->ResearchGoalTechId == Entry.EntityId;
        const bool bInQueue = bIsHead || (Empire && std::find(Empire->ResearchGoalQueue.begin(), Empire->ResearchGoalQueue.end(), Entry.EntityId) != Empire->ResearchGoalQueue.end());
        const bool bHasQueue = Empire && (Empire->ResearchGoalTechId != 0 || !Empire->ResearchGoalQueue.empty());
        const FString GoalLabel = bIsHead ? TEXT("Forschungsziel entfernen")
            : bInQueue ? TEXT("Aus Warteschlange entfernen")
            : bHasQueue ? TEXT("Zur Warteschlange hinzufügen")
            : TEXT("Als Forschungsziel setzen");
        const FName GoalName(*FString::Printf(TEXT("QuickJumpGoal%d"), Index));
        auto* GoalControl = Button(Parent, GoalLabel, TEXT("QuickJumpGoal"), Entry.EntityId, static_cast<int32>(Entry.Kind), GoalName);
        if (GoalControl)
        {
            FPaxUiTheme::ApplyButton(GoalControl, EPaxUiTone::Navigation, bIsHead || bInQueue);
            auto* GoalCell = WidgetTree->ConstructWidget<UHorizontalBox>();
            GoalCell->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
            auto* Spacer = WidgetTree->ConstructWidget<USpacer>();
            GoalCell->AddChildToHorizontalBox(Spacer)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
            GoalControl->SetContent(GoalCell);
            auto* GoalText = Text(nullptr, GoalLabel, 12, true, NAME_None);
            if (GoalText)
            {
                GoalText->SetVisibility(ESlateVisibility::HitTestInvisible);
                GoalText->SetColorAndOpacity(FSlateColor::UseForeground());
                GoalCell->AddChildToHorizontalBox(GoalText);
            }
        }
    }
}

void UPaxAppShellWidget::ShowQuickJumpFeedback(const FString& Message)
{
    if (!QuickJumpFeedback) { return; }
    if (!Message.IsEmpty()) { QuickJumpFeedback->SetText(FText::FromString(Message)); }
    QuickJumpFeedback->SetVisibility(Message.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
}

void UPaxAppShellWidget::RefreshQuickJumpResults()
{
    if (!QuickJumpResults || !Campaign || !Campaign->GetCampaign()) { return; }
    ShowQuickJumpFeedback(FString());
    QuickJumpResults->ClearChildren();
    const FString Query = QuickJumpInput ? QuickJumpInput->GetText().ToString() : FString();
    QuickJumpEntries = PaxQuickJump::Build(*Campaign->GetCampaign(), Campaign->GetPlayerEmpireId(), Query, QuickJumpMaxVisibleResults);
    for (int32 Index = 0; Index < QuickJumpEntries.Num(); ++Index)
    {
        AddQuickJumpResult(QuickJumpResults, QuickJumpEntries[Index], Index);
    }
    if (QuickJumpEntries.IsEmpty())
    {
        auto* Empty = Text(QuickJumpResults, TEXT("Keine Treffer."), 12, true, TEXT("QuickJumpEmpty"));
        if (Empty) { Empty->SetAutoWrapText(false); }
    }
    if (QuickJumpCount)
    {
        const FString Caption = QuickJumpEntries.IsEmpty()
            ? QuickUi(TEXT("Keine Treffer."))
            : FPaxLocalization::Format(TEXT("%d Treffer · Enter öffnet den ersten · Esc schließt"), QuickJumpEntries.Num());
        if (!QuickJumpCount->GetText().ToString().Equals(Caption)) { QuickJumpCount->SetText(FText::FromString(Caption)); }
    }
}

void UPaxAppShellWidget::HandleQuickJumpChanged(const FText& Value)
{
    RefreshQuickJumpResults();
}

void UPaxAppShellWidget::HandleQuickJumpCommitted(const FText& Value, ETextCommit::Type CommitMethod)
{
    if (CommitMethod != ETextCommit::OnEnter || QuickJumpEntries.IsEmpty()) { return; }
    const PaxQuickJump::FPaxQuickJumpEntry First = QuickJumpEntries[0];
    ExecuteQuickJump(First.Kind, First.EntityId);
}

void UPaxAppShellWidget::ExecuteQuickJumpGoal(int32 TechId)
{
    const auto* Domain = Campaign ? Campaign->GetCampaign() : nullptr;
    auto* Empire = Domain ? Domain->FindEmpire(Campaign->GetPlayerEmpireId()) : nullptr;
    if (!Domain || !Empire || !Domain->GetState().Setup.bExpandedCatalog) { return; }
    const auto* Tech = FPaxResearchCatalog::Tech(TechId);
    if (!Tech) { ShowQuickJumpFeedback(FPaxLocalization::Translate(TEXT("Technologie nicht gefunden."))); return; }
    const bool bIsHead = Empire->ResearchGoalTechId == TechId;
    const bool bInQueue = bIsHead || std::find(Empire->ResearchGoalQueue.begin(), Empire->ResearchGoalQueue.end(), TechId) != Empire->ResearchGoalQueue.end();
    const bool bHasQueue = Empire->ResearchGoalTechId != 0 || !Empire->ResearchGoalQueue.empty();
    const bool bEndsGoal = bIsHead && Empire->ResearchGoalQueue.size() <= 1;
    FPaxCampaignCommand Cmd = Command(EPaxCampaignCommandKind::ResearchControl);
    Cmd.DefinitionId = TechId;
    Cmd.X = bIsHead ? 4 : (bInQueue ? 6 : (bHasQueue ? 5 : 3));
    const FPaxCampaignResult Allowed = Domain->CanCommand(Cmd);
    if (!Allowed.Ok())
    {
        ShowQuickJumpFeedback(Availability(Allowed));
        if (auto* Audio = UPaxGameAudioSubsystem::Get(this)) { Audio->NotifyError(TEXT("Result")); }
        return;
    }
    if (!Submit(Cmd))
    {
        ShowQuickJumpFeedback(FPaxLocalization::Translate(Campaign->GetLastError()));
        return;
    }
    if (!Campaign->IsCommandPending())
    {
        const FString GoalName = UTF8_TO_TCHAR(Tech->Name.c_str());
        FString Message;
        if (bIsHead) { Message = FPaxLocalization::Format(bEndsGoal ? TEXT("Forschungsziel abgebrochen: %s") : TEXT("Forschungsziel entfernt: %s"), *GoalName); }
        else if (bInQueue) { Message = FPaxLocalization::Format(TEXT("Aus Warteschlange entfernt: %s"), *GoalName); }
        else if (bHasQueue) { Message = FPaxLocalization::Format(TEXT("Zur Warteschlange hinzugefügt: %s"), *GoalName); }
        else { Message = FPaxLocalization::Format(TEXT("Forschungsziel gesetzt: %s"), *GoalName); }
        LastShellFeedback = Message;
        if (StatusText) { StatusText->SetText(FText::FromString(Message)); FPaxUiTheme::SetToolTipText(StatusText, FText::FromString(Message)); }
    }
    CloseModal(false);
}

void UPaxAppShellWidget::ExecuteQuickJump(PaxQuickJump::EPaxQuickJumpKind Kind, int32 EntityId)
{
    const auto* Domain = Campaign ? Campaign->GetCampaign() : nullptr;
    if (!Domain || !Domain->GetState().bActive) { return; }
    CloseModal(false);
    switch (Kind)
    {
    case PaxQuickJump::EPaxQuickJumpKind::Screen:
        if (EntityId >= static_cast<int32>(EPaxAppScreen::Title) && EntityId <= static_cast<int32>(EPaxAppScreen::Empire))
        {
            const auto Target = static_cast<EPaxAppScreen>(EntityId);
            ShowScreen(Target);
            if (Target == EPaxAppScreen::Galaxy)
            {
                if (auto* PC = Cast<APaxGalaxyPlayerController>(GetOwningPlayer())) { PC->ShowGalaxyOverview(); }
            }
        }
        break;
    case PaxQuickJump::EPaxQuickJumpKind::Planet:
        if (const auto* Planet = Domain->FindPlanet(EntityId); Planet && !Planet->bDestroyed
            && Planet->OwnerEmpireId == Campaign->GetPlayerEmpireId()) { ShowPlanet(Planet->Id); }
        break;
    case PaxQuickJump::EPaxQuickJumpKind::Ship:
        if (const auto* Ship = Domain->FindShip(EntityId); Ship && Ship->Hull > 0
            && Ship->OwnerEmpireId == Campaign->GetPlayerEmpireId())
        {
            ShowScreen(EPaxAppScreen::Galaxy);
            SetSelectedShipContext(Ship->Id);
        }
        break;
    case PaxQuickJump::EPaxQuickJumpKind::System:
        if (Domain->FindSystem(EntityId) && Domain->IsSystemDiscovered(Campaign->GetPlayerEmpireId(), EntityId))
        {
            SelectSystem(EntityId);
            ShowScreen(EPaxAppScreen::Galaxy);
            OnSystemFocusRequested.Broadcast(EntityId);
        }
        break;
    case PaxQuickJump::EPaxQuickJumpKind::Research:
        if (Domain->GetState().Setup.bExpandedCatalog)
        {
            if (const auto* Tech = FPaxResearchCatalog::Tech(EntityId))
            {
                ShowScreen(EPaxAppScreen::Research);
                SelectResearch(Tech->Id);
            }
        }
        else if (FPaxCampaignCatalog::Tech(EntityId))
        {
            ShowScreen(EPaxAppScreen::Research);
        }
        break;
    }
}
