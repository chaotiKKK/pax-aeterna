#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "Engine/GameInstance.h"
#include "Engine/Engine.h"
#include "HAL/FileManager.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "UObject/StrongObjectPtr.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Layout/ArrangedChildren.h"
#include "Layout/Geometry.h"
#include "Widgets/SWidget.h"
#include "Widgets/SVirtualWindow.h"
#include "Framework/Application/SlateApplication.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignBriefing.h"
#include "PaxCampaignNetCommand.h"
#include "PaxCampaignSubsystem.h"
#include "PaxGameUserSettings.h"
#include "PaxShellActionButton.h"
#include "PaxUiTestSettings.h"
#include "PaxUiTheme.h"
#include "PaxUiMotion.h"

#include <cstring>

namespace
{
FPaxCampaignSetup DecisionEventsSetup(int32 Seed = 1, int32 Version = 1)
{
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog = true;
    if (const auto* Race = FPaxCampaignCatalog::RacePreset(2)) { Setup.PlayerRace = *Race; }
    Setup.PhysicalWorldVersion = 1;
    Setup.CombatFeedbackVersion = 1;
    Setup.ResearchPacingVersion = 1;
    Setup.SalvageVersion = 1;
    Setup.AstronomicalDaysPerSimSecondMillionths = FPaxCampaignSetup::CurrentAstronomicalDaysPerSimSecondMillionths;
    Setup.FreeTravelVersion = 1;
    Setup.RangeTacticsVersion = 1;
    Setup.EscortVersion = 1;
    Setup.CombatBalanceVersion = 1;
    Setup.FreePortVersion = 1;
    Setup.DecisionEventsVersion = Version;
    Setup.GalaxyFogOfWarVersion = 1;
    Setup.Seed = Seed;
    Setup.SystemCount = 8;
    Setup.CampaignGoal = 0;
    Setup.AiDifficulty = 1;
    return Setup;
}

int32 StoredFormatVersion(const std::vector<uint8_t>& Bytes)
{
    int32 Version = 0;
    if (Bytes.size() >= 12) { std::memcpy(&Version, Bytes.data() + 8, sizeof(Version)); }
    return Version;
}

int32 CountDecisionEvents(const FPaxCampaign& Game, EPaxCampaignEventKind Kind)
{
    int32 Count = 0;
    for (const auto& Event : Game.GetState().Events) if (Event.Kind == Kind) { ++Count; }
    return Count;
}

const FPaxCampaignPlanet* DecisionHomePlanet(const FPaxCampaign& Game)
{
    const FPaxCampaignPlanet* Home = nullptr;
    for (const auto& Planet : Game.GetState().Planets)
    {
        if (Planet.OwnerEmpireId != 0 || Planet.bDestroyed) { continue; }
        if (!Home || Planet.Id < Home->Id) { Home = &Planet; }
    }
    return Home;
}

struct FDecisionUiSnapshot
{
    int32 Energy = 0, Alloys = 0, Influence = 0, Relation = 0, Population = 0, Unrest = 0;
    int64 HullSum = 0, JobRemainingSum = 0;
};

FDecisionUiSnapshot TakeDecisionUiSnapshot(const FPaxCampaign& Game)
{
    FDecisionUiSnapshot Result;
    const auto* Empire = Game.FindEmpire(0);
    const auto* Home = DecisionHomePlanet(Game);
    if (Empire) { Result.Energy = Empire->Stock.Energy; Result.Alloys = Empire->Stock.Alloys; Result.Influence = Empire->Stock.Influence; }
    Result.Relation = Game.GetRelationValue(0, 1);
    if (Home) { Result.Population = Home->Population; Result.Unrest = Home->Unrest; }
    for (const auto& Ship : Game.GetState().Ships) if (Ship.OwnerEmpireId == 0) { Result.HullSum += Ship.Hull; }
    for (const auto& Job : Game.GetState().Jobs) if (Job.OwnerEmpireId == 0) { Result.JobRemainingSum += Job.RemainingTicks; }
    return Result;
}

bool FindDecisionArranged(const TSharedRef<SWidget>& Root, const FGeometry& Geometry,
    const TSharedRef<SWidget>& Target, FGeometry& Out, int32 Depth = 0)
{
    if (Depth > 80) { return false; }
    if (Root == Target) { Out = Geometry; return true; }
    FArrangedChildren Children(EVisibility::Visible);
    Root->ArrangeChildren(Geometry, Children);
    for (int32 Index = 0; Index < Children.Num(); ++Index)
    {
        const FArrangedWidget& Child = Children[Index];
        if (FindDecisionArranged(Child.Widget, Child.Geometry, Target, Out, Depth + 1)) { return true; }
    }
    return false;
}

bool DecisionWidgetArranged(UPaxAppShellWidget* Shell, UWidget* Widget, const FVector2D& Viewport, FGeometry& Out)
{
    if (!Widget || !Widget->GetCachedWidget().IsValid()) { return false; }
    const TSharedRef<SWidget> Root = Shell->TakeWidget();
    Root->SlatePrepass(1.f);
    return FindDecisionArranged(Root, FGeometry::MakeRoot(Viewport, FSlateLayoutTransform()), Widget->GetCachedWidget().ToSharedRef(), Out);
}

FPaxCampaignCommand DecisionCommand(int32 EventId, int32 OptionId)
{
    FPaxCampaignCommand Command;
    Command.Kind = EPaxCampaignCommandKind::DecisionEvent;
    Command.EmpireId = 0;
    Command.DefinitionId = EventId;
    Command.Revision = OptionId;
    return Command;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxDecisionEventsRulesTest, "Pax.Campaign.Rules.DecisionEvents",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxDecisionEventsRulesTest::RunTest(const FString&)
{
    const auto& Definitions = FPaxCampaign::DecisionEventDefinitions();
    TestEqual(TEXT("Twelve decision events exist"), static_cast<int32>(Definitions.size()), 12);
    for (int32 Index = 0; Index < static_cast<int32>(Definitions.size()); ++Index)
    {
        const auto& Event = Definitions[static_cast<size_t>(Index)];
        TestEqual(TEXT("Event ids run in order"), Event.Id, Index + 1);
        TestTrue(TEXT("Each event has a title and narrative"), !Event.Title.empty() && !Event.Narrative.empty());
        TestTrue(TEXT("Each event has two or three answers"), Event.Options.size() >= 2 && Event.Options.size() <= 3);
        for (size_t OptionIndex = 0; OptionIndex < Event.Options.size(); ++OptionIndex)
        {
            const auto& Option = Event.Options[OptionIndex];
            TestEqual(TEXT("Option ids run in order"), Option.Id, static_cast<int32>(OptionIndex) + 1);
            TestTrue(TEXT("Each answer names its label, hint and visible effect"), !Option.Label.empty() && !Option.Hint.empty() && !Option.Effect.IsZero());
        }
    }

    // Profile off: no events, no cursor, legacy save format.
    FPaxCampaign Legacy;
    if (!TestTrue(TEXT("Legacy campaign starts"), Legacy.NewGame(DecisionEventsSetup(7, 0)).Ok())) { return false; }
    Legacy.AdvanceTicks(2000);
    TestTrue(TEXT("Without the profile no event is scheduled or stored"), Legacy.GetState().DecisionEvents.empty() && Legacy.GetState().NextDecisionEventTick == 0);
    TestTrue(TEXT("The legacy profile keeps an older save format"), StoredFormatVersion(Legacy.Serialize()) < FPaxCampaign::DecisionEventsFormatVersion);

    FPaxCampaign Game;
    if (!TestTrue(TEXT("Decision events campaign starts"), Game.NewGame(DecisionEventsSetup(7)).Ok())) { return false; }
    TestTrue(TEXT("The rival AI stays off for the fixed rule check"), Game.SetEmpireAI(1, false).Ok());
    const int32 ExpectedFirst = FPaxCampaign::FirstDecisionEventTickFor(7);
    TestTrue(TEXT("The first event lies in its deterministic seed window"), ExpectedFirst >= 300 && ExpectedFirst < 500);
    TestEqual(TEXT("New game stores the first event tick"), Game.GetState().NextDecisionEventTick, static_cast<uint64>(ExpectedFirst));
    Game.AdvanceTicks(static_cast<uint32>(ExpectedFirst - 1));
    TestNull(TEXT("No event opens before its tick"), Game.FindOpenDecisionEvent());
    Game.AdvanceTicks(1);
    const auto* Open = Game.FindOpenDecisionEvent();
    if (!TestNotNull(TEXT("The first event opens at the expected tick"), Open)) { return false; }
    TestTrue(TEXT("The first event is event 1 at its tick"), Open->EventId == 1 && Open->AppearedTick == static_cast<uint64>(ExpectedFirst) && Open->ChosenOption == 0);
    TestEqual(TEXT("Opening emits one decision event"), CountDecisionEvents(Game, EPaxCampaignEventKind::DecisionEventOpened), 1);
    TestEqual(TEXT("Nothing is resolved before the answer"), CountDecisionEvents(Game, EPaxCampaignEventKind::DecisionEventResolved), 0);

    // Preview equals the applied effect; each answer works exactly once.
    const auto Preview = Game.PreviewDecisionOption(1, 1);
    TestFalse(TEXT("The preview is not empty"), Preview.IsZero());
    const auto PreviewText = FPaxCampaign::FormatDecisionEffect(Preview);
    TestTrue(TEXT("The preview has readable text"), !PreviewText.empty() && PreviewText != "Keine Wirkung");
    const auto* EmpireBefore = Game.FindEmpire(0);
    const auto* RelationBefore = Game.FindRelation(0, 1);
    const auto* HomeBefore = DecisionHomePlanet(Game);
    if (!TestNotNull(TEXT("The player empire exists"), EmpireBefore) || !TestNotNull(TEXT("The relation exists"), RelationBefore)
        || !TestNotNull(TEXT("The home planet exists"), HomeBefore)) { return false; }
    const int32 EnergyBefore = EmpireBefore->Stock.Energy;
    const int32 AlloysBefore = EmpireBefore->Stock.Alloys;
    const int32 InfluenceBefore = EmpireBefore->Stock.Influence;
    const int32 RelationValueBefore = RelationBefore->Value;
    const int32 PopulationBefore = HomeBefore->Population;
    const int32 UnrestBefore = HomeBefore->Unrest;

    const auto ChoiceCommand = DecisionCommand(1, 1);
    TestTrue(TEXT("The open event accepts option 1"), Game.CanCommand(ChoiceCommand).Ok());
    TestEqual(TEXT("A wrong event id is rejected"), static_cast<int32>(Game.CanCommand(DecisionCommand(2, 1)).Error), static_cast<int32>(EPaxCampaignError::InvalidTarget));
    TestEqual(TEXT("An unknown option is rejected"), static_cast<int32>(Game.CanCommand(DecisionCommand(1, 4)).Error), static_cast<int32>(EPaxCampaignError::InvalidTarget));
    TestEqual(TEXT("The rival cannot answer"), static_cast<int32>(Game.CanCommand([&] { auto C = ChoiceCommand; C.EmpireId = 1; return C; }()).Error), static_cast<int32>(EPaxCampaignError::NotOwner));

    // Network wire shape accepts a well-formed answer and rejects malformed ones.
    TestTrue(TEXT("A decision answer is a well-formed network command"), FPaxCampaignNetCommand::FromDomain(ChoiceCommand).IsWellFormed());
    TestFalse(TEXT("Option 4 is not well-formed on the wire"), FPaxCampaignNetCommand::FromDomain(DecisionCommand(1, 4)).IsWellFormed());
    TestFalse(TEXT("Event 13 is not well-formed on the wire"), FPaxCampaignNetCommand::FromDomain(DecisionCommand(13, 1)).IsWellFormed());

    if (!TestTrue(TEXT("Answer option 1 applies"), Game.ApplyCommand(ChoiceCommand).Ok())) { return false; }
    TestEqual(TEXT("Energy matches the preview"), Game.FindEmpire(0)->Stock.Energy - EnergyBefore, Preview.Energy);
    TestEqual(TEXT("Alloys match the preview"), Game.FindEmpire(0)->Stock.Alloys - AlloysBefore, Preview.Alloys);
    TestEqual(TEXT("Influence matches the preview"), Game.FindEmpire(0)->Stock.Influence - InfluenceBefore, Preview.Influence);
    TestEqual(TEXT("Relation matches the preview"), Game.FindRelation(0, 1)->Value - RelationValueBefore, Preview.Relation);
    TestEqual(TEXT("Population matches the preview"), DecisionHomePlanet(Game)->Population - PopulationBefore, Preview.Population);
    TestEqual(TEXT("Unrest matches the preview"), DecisionHomePlanet(Game)->Unrest - UnrestBefore, Preview.Unrest);
    const auto* Entry = Game.FindDecisionEvent(1);
    if (!TestNotNull(TEXT("The answered event is stored"), Entry)) { return false; }
    TestTrue(TEXT("The chosen option and tick are recorded"), Entry->ChosenOption == 1 && Entry->ChosenTick == Game.GetState().Tick && Entry->ChosenTick >= Entry->AppearedTick);
    TestNull(TEXT("No open event remains"), Game.FindOpenDecisionEvent());
    TestEqual(TEXT("Resolving emits one resolved event"), CountDecisionEvents(Game, EPaxCampaignEventKind::DecisionEventResolved), 1);
    TestTrue(TEXT("The repeat lock is scheduled after the answer"), Game.GetState().NextDecisionEventTick >= Game.GetState().Tick + 20);

    const uint64 HashAfterAnswer = Game.StateHash();
    TestFalse(TEXT("A duplicate answer is rejected"), Game.ApplyCommand(ChoiceCommand).Ok());
    TestEqual(TEXT("A duplicate answer changes nothing"), Game.StateHash(), HashAfterAnswer);
    TestEqual(TEXT("No second resolved event is emitted"), CountDecisionEvents(Game, EPaxCampaignEventKind::DecisionEventResolved), 1);

    // Format 21 roundtrip keeps the answer and the schedule; legacy setups stay on older formats.
    const auto Bytes = Game.Serialize();
    TestEqual(TEXT("Decision events use save format 21"), StoredFormatVersion(Bytes), static_cast<int32>(FPaxCampaign::DecisionEventsFormatVersion));
    FPaxCampaign Loaded;
    if (!TestTrue(TEXT("Format 21 loads"), FPaxCampaign::Deserialize(Bytes, Loaded).Ok())) { return false; }
    TestEqual(TEXT("Roundtrip keeps the exact state"), Loaded.StateHash(), HashAfterAnswer);
    const auto* LoadedEntry = Loaded.FindDecisionEvent(1);
    TestTrue(TEXT("Roundtrip keeps the chosen option"), LoadedEntry && LoadedEntry->ChosenOption == 1 && LoadedEntry->ChosenTick == Entry->ChosenTick);
    TestTrue(TEXT("Roundtrip keeps the schedule cursor"), Loaded.GetState().NextDecisionEventTick == Game.GetState().NextDecisionEventTick);
    TestTrue(TEXT("Roundtrip reproduces the same bytes"), Loaded.Serialize() == Bytes);

    // The 20 tick lock blocks an earlier schedule cursor.
    auto& MutableState = const_cast<FPaxCampaignState&>(Game.GetState());
    const uint64 AnswerTick = MutableState.Tick;
    MutableState.NextDecisionEventTick = AnswerTick + 1;
    Game.AdvanceTicks(19);
    TestNull(TEXT("No second event opens inside the 20 tick lock"), Game.FindOpenDecisionEvent());
    Game.AdvanceTicks(1);
    const auto* Second = Game.FindOpenDecisionEvent();
    TestTrue(TEXT("The second event opens exactly when the lock ends"), Second && Second->EventId == 2 && Second->AppearedTick == AnswerTick + 20);

    // Tampered state is rejected.
    const_cast<FPaxCampaignState&>(Game.GetState()).DecisionEvents.back().ChosenOption = 7;
    TestEqual(TEXT("A tampered option is corrupt"), static_cast<int32>(Game.ValidateState().Error), static_cast<int32>(EPaxCampaignError::CorruptData));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxDecisionEventCardUiTest, "Pax.Campaign.UI.DecisionEventCard",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxDecisionEventCardUiTest::RunTest(const FString&)
{
    TStrongObjectPtr<UPaxUiTestSettings> Settings(NewObject<UPaxUiTestSettings>());
    Settings->SetToDefaults();
    Settings->IsolatedFile = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"),
        FGuid::NewGuid().ToString() + TEXT("-DecisionEventCard.ini"));
    UPaxGameUserSettings* Previous = GEngine ? Cast<UPaxGameUserSettings>(GEngine->GameUserSettings) : nullptr;
    if (GEngine) { GEngine->GameUserSettings = Settings.Get(); }
    ON_SCOPE_EXIT
    {
        if (GEngine) { GEngine->GameUserSettings = Previous; }
        IFileManager::Get().Delete(*Settings->IsolatedFile, false, true);
    };
    if (!TestTrue(TEXT("Isolated settings are active"), UPaxGameUserSettings::GetPaxSettings() == Settings.Get())) { return false; }

    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(), UPaxAppShellWidget::StaticClass()));
    if (!TestNotNull(TEXT("The campaign shell exists"), Shell.Get())) { return false; }
    Shell->BindCampaign(Session.Get());
    const TSharedRef<SWidget> SlateRoot = Shell->TakeWidget();
    SlateRoot->SlatePrepass(1.f);
    const FGeometry Layout = FGeometry::MakeRoot(FVector2D(1920, 1080), FSlateLayoutTransform());

    auto FindBlock = [&Shell](const TCHAR* Name) { return Cast<UTextBlock>(Shell->WidgetTree->FindWidget(Name)); };
    auto FindButton = [&Shell](const TCHAR* Name) { return Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(Name)); };
    auto FindModal = [&Shell]() { return Cast<UBorder>(Shell->WidgetTree->FindWidget(TEXT("ShellConfirmation"))); };

    // Legacy profile: the empire screen shows no decision panel and no card opens.
    if (!TestTrue(TEXT("Legacy campaign starts"), Session->NewCampaign(DecisionEventsSetup(1, 0)))) { return false; }
    Session->SetAutoPauseMaskForTesting(0);
    Shell->ShowScreen(EPaxAppScreen::Empire);
    Shell->Refresh();
    TestNull(TEXT("Without the profile the empire screen has no decision panel"), Shell->WidgetTree->FindWidget(TEXT("DecisionEventSection")));

    // Expanded profile with decision events.
    if (!TestTrue(TEXT("Decision events campaign starts"), Session->NewCampaign(DecisionEventsSetup(1, 1)))) { return false; }
    Session->SetAutoPauseMaskForTesting(0);
    Session->SetSpeed(1);
    Shell->ShowScreen(EPaxAppScreen::Galaxy);
    Shell->Refresh();
    Shell->NativeTick(Layout, 0.f);
    const auto* Domain = Session->GetCampaign();
    if (!TestNotNull(TEXT("The campaign domain exists"), Domain)) { return false; }
    const uint64 FirstTick = Domain->GetState().NextDecisionEventTick;
    Session->AdvanceForTesting(static_cast<double>(FirstTick) / 10.0 + 0.15);
    Domain = Session->GetCampaign();

    const auto* Open = Domain ? Domain->FindOpenDecisionEvent() : nullptr;
    if (!TestNotNull(TEXT("The first event is open after real clock advance"), Open)) { return false; }
    TestTrue(TEXT("The open event pauses the clock even without an autopause bit"),
        Session->IsPaused() && Session->GetPauseReason() == TEXT("Ereignis: Entscheidung nötig"));
    Session->SetAuthorityPause(false);
    Session->AcknowledgeEventPause();
    TestTrue(TEXT("A pause clear cannot dismiss the mandatory event pause"),
        Session->IsPaused() && Session->GetPauseReason() == TEXT("Ereignis: Entscheidung nötig"));
    const auto* Definition = Domain->GetDecisionEventDefinition(Open->EventId);
    if (!TestNotNull(TEXT("The open event has a definition"), Definition)) { return false; }
    TestEqual(TEXT("The event card opened automatically"), FindModal() != nullptr && FindModal()->GetVisibility() != ESlateVisibility::Collapsed, true);

    // Briefing prioritises the open event for the player and hides it from the rival.
    const TArray<PaxBriefing::FPaxBriefingItem> Briefing = PaxBriefing::BuildBriefing(*Domain, 0, 8);
    if (!TestTrue(TEXT("The briefing lists the open event first"), Briefing.Num() > 0))
    {
        return false;
    }
    TestTrue(TEXT("The first briefing item is the open decision event"),
        Briefing[0].Kind == PaxBriefing::EPaxBriefingKind::DecisionEvent && Briefing[0].EntityId == Open->EventId
        && Briefing[0].Severity == PaxBriefing::EPaxBriefingSeverity::Critical
        && Briefing[0].Title.Contains(TEXT("Der Forscherkongress")));
    bool bRivalSeesEvent = false;
    for (const auto& Item : PaxBriefing::BuildBriefing(*Domain, 1, 8))
    {
        bRivalSeesEvent |= Item.Kind == PaxBriefing::EPaxBriefingKind::DecisionEvent;
    }
    TestFalse(TEXT("The rival briefing does not list the player event"), bRivalSeesEvent);

    // Every answer is shown with its exact visible effect before the choice.
    for (const auto& Option : Definition->Options)
    {
        const FString TextName = FString::Printf(TEXT("DecisionEventOptionText%d"), Option.Id);
        auto* OptionText = FindBlock(*TextName);
        const FString PreviewText = FPaxLocalization::Translate(UTF8_TO_TCHAR(FPaxCampaign::FormatDecisionEffect(
            Domain->PreviewDecisionOption(Open->EventId, Option.Id)).c_str()));
        if (!TestNotNull(TEXT("The card shows every answer with its effect"), OptionText)) { return false; }
        TestTrue(TEXT("The answer text names its effect before the choice"),
            OptionText->GetText().ToString().Contains(TEXT("Wirkung:")) && OptionText->GetText().ToString().Contains(PreviewText)
            && OptionText->GetText().ToString().Contains(UTF8_TO_TCHAR(Option.Hint.c_str())));
        const FString ButtonName = FString::Printf(TEXT("DecisionEventOption%d"), Option.Id);
        auto* AnswerButton = FindButton(*ButtonName);
        if (!TestNotNull(TEXT("Every answer has its own button"), AnswerButton)) { return false; }
        TestTrue(TEXT("The answer button targets the option and is enabled"),
            AnswerButton->Action == FName(TEXT("DecisionEventOption")) && AnswerButton->Id == Option.Id && AnswerButton->GetIsEnabled());
    }
    auto* OptionOneText = FindBlock(TEXT("DecisionEventOptionText1"));
    TestTrue(TEXT("The first answer shows its energy cost visibly"), OptionOneText && OptionOneText->GetText().ToString().Contains(TEXT("Energie -60")));

    // Escape cannot dismiss the card without an answer.
    const FKeyEvent Escape(EKeys::Escape, FModifierKeysState(), 0, false, 0, 0);
    Shell->TakeWidget()->OnPreviewKeyDown(FGeometry(), Escape);
    Shell->NativeTick(Layout, 0.06f);
    TestTrue(TEXT("Escape leaves the decision card open"), FindModal() && FindModal()->GetVisibility() != ESlateVisibility::Collapsed);
    TestTrue(TEXT("Escape leaves the event unanswered"), Session->GetCampaign()->FindOpenDecisionEvent() != nullptr);

    // Answering applies exactly the previewed effect once, closes the card and resumes the clock.
    const auto Preview = Domain->PreviewDecisionOption(1, 1);
    const FDecisionUiSnapshot BeforeAnswer = TakeDecisionUiSnapshot(*Domain);
    auto* AnswerOne = FindButton(TEXT("DecisionEventOption1"));
    if (!TestNotNull(TEXT("The first answer button exists"), AnswerOne)) { return false; }
    AnswerOne->OnClicked.Broadcast();
    Shell->NativeTick(Layout, 0.06f);
    const auto* AnsweredDomain = Session->GetCampaign();
    const FDecisionUiSnapshot AfterAnswer = TakeDecisionUiSnapshot(*AnsweredDomain);
    TestNull(TEXT("The answered event is closed"), AnsweredDomain->FindOpenDecisionEvent());
    TestEqual(TEXT("The answer applies the previewed energy change"), AfterAnswer.Energy - BeforeAnswer.Energy, Preview.Energy);
    TestEqual(TEXT("The answer applies the previewed alloy change"), AfterAnswer.Alloys - BeforeAnswer.Alloys, Preview.Alloys);
    TestEqual(TEXT("The answer applies the previewed influence change"), AfterAnswer.Influence - BeforeAnswer.Influence, Preview.Influence);
    TestEqual(TEXT("The answer applies the previewed relation change"), AfterAnswer.Relation - BeforeAnswer.Relation, Preview.Relation);
    TestEqual(TEXT("The answer applies the previewed population change"), AfterAnswer.Population - BeforeAnswer.Population, Preview.Population);
    TestEqual(TEXT("The answer applies the previewed unrest change"), AfterAnswer.Unrest - BeforeAnswer.Unrest, Preview.Unrest);
    TestEqual(TEXT("The answer applies the previewed hull repair"), static_cast<int32>(AfterAnswer.HullSum - BeforeAnswer.HullSum), Preview.RepairHull);
    TestEqual(TEXT("The answer applies the previewed job progress"), static_cast<int32>(BeforeAnswer.JobRemainingSum - AfterAnswer.JobRemainingSum), Preview.BuildTicks);
    TestFalse(TEXT("Answering resumes the campaign clock"), Session->IsPaused());
    TestEqual(TEXT("The answer pause reason is cleared"), Session->GetPauseReason(), FString(TEXT("Echtzeit")));
    for (int32 Frame = 0; Frame < 12; ++Frame) { Shell->NativeTick(Layout, 0.06f); }
    TestTrue(TEXT("The card collapses after the answer"), FindModal() && FindModal()->GetVisibility() == ESlateVisibility::Collapsed);

    // Chronicle and briefing record the resolved choice.
    const TArray<PaxChronicle::FPaxChronicleEntry> Chronicle = PaxChronicle::Build(*AnsweredDomain, 0, PaxChronicle::EPaxChronicleFilter::All, 16);
    bool bResolvedEntry = false;
    bool bOpenedEntry = false;
    for (const auto& EntryRow : Chronicle)
    {
        if (EntryRow.Kind == EPaxCampaignEventKind::DecisionEventResolved)
        {
            bResolvedEntry = EntryRow.Title == TEXT("Ereignis entschieden") && EntryRow.Category == PaxChronicle::EPaxChronicleFilter::Empire
                && EntryRow.Detail.Contains(TEXT("Der Forscherkongress")) && EntryRow.Detail.Contains(TEXT("Stipendien finanzieren"));
        }
        if (EntryRow.Kind == EPaxCampaignEventKind::DecisionEventOpened)
        {
            bOpenedEntry = EntryRow.Title == TEXT("Ereignis: Entscheidung nötig") && EntryRow.Category == PaxChronicle::EPaxChronicleFilter::Empire
                && EntryRow.Detail.Contains(TEXT("Der Forscherkongress"));
        }
    }
    TestTrue(TEXT("The chronicle keeps the opened event"), bOpenedEntry);
    TestTrue(TEXT("The chronicle names the event and the chosen answer"), bResolvedEntry);
    bool bBriefingHasEvent = false;
    for (const auto& Item : PaxBriefing::BuildBriefing(*AnsweredDomain, 0, 8))
    {
        bBriefingHasEvent |= Item.Kind == PaxBriefing::EPaxBriefingKind::DecisionEvent;
    }
    TestFalse(TEXT("The resolved event leaves the briefing"), bBriefingHasEvent);

    // Empire panel shows progress and the next event window.
    Shell->ShowScreen(EPaxAppScreen::Empire);
    Shell->Refresh();
    auto* Status = FindBlock(TEXT("DecisionEventStatus"));
    auto* Detail = FindBlock(TEXT("DecisionEventDetail"));
    auto* OpenButton = FindButton(TEXT("DecisionEventOpen"));
    if (!TestNotNull(TEXT("The empire screen has the decision panel status"), Status)
        || !TestNotNull(TEXT("The empire screen has the decision panel detail"), Detail)
        || !TestNotNull(TEXT("The empire screen has the event open button"), OpenButton)) { return false; }
    TestTrue(TEXT("The panel names the next event countdown"), Status->GetText().ToString().Contains(TEXT("Nächstes Ereignis in")));
    TestTrue(TEXT("The panel shows one of twelve events processed and the lock"), Detail->GetText().ToString().Contains(TEXT("1/12")) && Detail->GetText().ToString().Contains(TEXT("20 Ticks")));
    TestFalse(TEXT("The open button is disabled without an open event"), OpenButton->GetIsEnabled());

    // The next event opens while the player is on the empire screen. The card stays closed
    // there; the panel button is the path to the card and opens it.
    const uint64 NextTick = AnsweredDomain->GetState().NextDecisionEventTick;
    const uint64 CurrentTick = AnsweredDomain->GetState().Tick;
    Session->AdvanceForTesting(static_cast<double>(NextTick - CurrentTick) / 10.0 + 0.15);
    Shell->NativeTick(Layout, 0.06f);
    Shell->Refresh();
    const auto* SecondOpen = Session->GetCampaign()->FindOpenDecisionEvent();
    if (!TestNotNull(TEXT("The second event opens after its gap"), SecondOpen)) { return false; }
    TestEqual(TEXT("The second event is event 2"), SecondOpen->EventId, 2);
    TestTrue(TEXT("On the empire screen the card waits for the panel button"),
        FindModal() && FindModal()->GetVisibility() == ESlateVisibility::Collapsed && Session->IsPaused());
    Status = FindBlock(TEXT("DecisionEventStatus"));
    OpenButton = FindButton(TEXT("DecisionEventOpen"));
    if (!TestNotNull(TEXT("The open panel keeps its status line"), Status)
        || !TestNotNull(TEXT("The open panel keeps its event button"), OpenButton)) { return false; }
    TestTrue(TEXT("The panel names the open event"), Status->GetText().ToString().Contains(TEXT("Offen:")) && Status->GetText().ToString().Contains(TEXT("Energiespitze im Orbit")));
    TestTrue(TEXT("The panel button is enabled for the open event"), OpenButton->GetIsEnabled());
    OpenButton->OnClicked.Broadcast();
    Shell->NativeTick(Layout, 0.06f);
    TestTrue(TEXT("The panel button opens the event card"),
        FindModal() && FindModal()->GetVisibility() != ESlateVisibility::Collapsed && Session->IsPaused());
    for (int32 OptionId = 1; OptionId <= 3; ++OptionId)
    {
        const FString OptionButtonName = FString::Printf(TEXT("DecisionEventOption%d"), OptionId);
        auto* OptionButton = FindButton(*OptionButtonName);
        if (!TestNotNull(TEXT("A three-answer card shows every answer button"), OptionButton)) { return false; }
        TestTrue(TEXT("Every answer button of the three-answer card is enabled"), OptionButton->GetIsEnabled());
    }
    auto* AnswerTwo = FindButton(TEXT("DecisionEventOption2"));
    if (!TestNotNull(TEXT("The second event offers its second answer"), AnswerTwo)) { return false; }
    AnswerTwo->OnClicked.Broadcast();
    for (int32 Frame = 0; Frame < 12; ++Frame) { Shell->NativeTick(Layout, 0.06f); }
    TestNull(TEXT("The second event is answered too"), Session->GetCampaign()->FindOpenDecisionEvent());
    TestFalse(TEXT("The clock runs again after the second answer"), Session->IsPaused());

    // Panel end state after all twelve events are resolved.
    {
        auto& FinalState = const_cast<FPaxCampaignState&>(Session->GetCampaign()->GetState());
        for (int32 EventId = 3; EventId <= 12; ++EventId)
        {
            FPaxCampaignDecisionEvent Resolved;
            Resolved.EventId = EventId;
            Resolved.AppearedTick = FinalState.Tick + static_cast<uint64>(EventId);
            Resolved.ChosenOption = 1;
            Resolved.ChosenTick = FinalState.Tick + static_cast<uint64>(EventId);
            FinalState.DecisionEvents.push_back(Resolved);
        }
        Shell->ShowScreen(EPaxAppScreen::Empire);
        Shell->Refresh();
        Status = FindBlock(TEXT("DecisionEventStatus"));
        Detail = FindBlock(TEXT("DecisionEventDetail"));
        OpenButton = FindButton(TEXT("DecisionEventOpen"));
        TestTrue(TEXT("The panel reports that all twelve events are decided"),
            Status && Status->GetText().ToString().Contains(TEXT("Alle 12 Ereignisse entschieden")));
        TestTrue(TEXT("The panel detail shows twelve of twelve events"),
            Detail && Detail->GetText().ToString().Contains(TEXT("12/12")));
        TestTrue(TEXT("The panel open button is disabled after all twelve events"),
            OpenButton && !OpenButton->GetIsEnabled());
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxDecisionEventThreeAnswersUiTest, "Pax.Campaign.UI.DecisionEventThreeAnswers",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxDecisionEventThreeAnswersUiTest::RunTest(const FString&)
{
    TStrongObjectPtr<UPaxUiTestSettings> Settings(NewObject<UPaxUiTestSettings>());
    Settings->SetToDefaults();
    Settings->IsolatedFile = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"),
        FGuid::NewGuid().ToString() + TEXT("-DecisionEventThreeAnswers.ini"));
    UPaxGameUserSettings* Previous = GEngine ? Cast<UPaxGameUserSettings>(GEngine->GameUserSettings) : nullptr;
    if (GEngine) { GEngine->GameUserSettings = Settings.Get(); }
    ON_SCOPE_EXIT
    {
        if (GEngine) { GEngine->GameUserSettings = Previous; }
        IFileManager::Get().Delete(*Settings->IsolatedFile, false, true);
    };
    const FGeometry Layout = FGeometry::MakeRoot(FVector2D(1920, 1080), FSlateLayoutTransform());

    for (int32 OptionId = 1; OptionId <= 3; ++OptionId)
    {
        TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
        TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
        TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(), UPaxAppShellWidget::StaticClass()));
        if (!TestNotNull(TEXT("The campaign shell exists"), Shell.Get())) { return false; }
        Shell->BindCampaign(Session.Get());
        const TSharedRef<SWidget> SlateRoot = Shell->TakeWidget();
        SlateRoot->SlatePrepass(1.f);
        if (!TestTrue(TEXT("Three-answer campaign starts"), Session->NewCampaign(DecisionEventsSetup(1, 1)))) { return false; }
        Session->SetAutoPauseMaskForTesting(0);
        Session->SetSpeed(1);
        Shell->ShowScreen(EPaxAppScreen::Galaxy);
        Shell->Refresh();
        Shell->NativeTick(Layout, 0.f);
        const uint64 FirstTick = Session->GetCampaign()->GetState().NextDecisionEventTick;
        Session->AdvanceForTesting(static_cast<double>(FirstTick) / 10.0 + 0.15);
        Shell->NativeTick(Layout, 0.06f);
        if (!TestNotNull(TEXT("The first card is open"), Session->GetCampaign()->FindOpenDecisionEvent())) { return false; }
        // Answer event 1 directly so the UI path below lands on the three-answer event 2.
        if (!TestTrue(TEXT("The first event accepts its answer"), Session->SubmitCommand(DecisionCommand(1, 1)))) { return false; }
        for (int32 Frame = 0; Frame < 12; ++Frame) { Shell->NativeTick(Layout, 0.06f); }
        auto& MutableState = const_cast<FPaxCampaignState&>(Session->GetCampaign()->GetState());
        // Guarantee a real repair target so option 3 shows and applies a non-zero hull repair.
        for (auto& Ship : MutableState.Ships)
        {
            if (Ship.OwnerEmpireId == 0 && Ship.Hull > 1)
            {
                Ship.Hull = FMath::Max(1, Ship.MaxHull - 60);
                break;
            }
        }
        const uint64 NextTick = MutableState.NextDecisionEventTick;
        const uint64 CurrentTick = MutableState.Tick;
        Session->AdvanceForTesting(static_cast<double>(NextTick - CurrentTick) / 10.0 + 0.15);
        Shell->NativeTick(Layout, 0.06f);
        const FPaxCampaign* Domain = Session->GetCampaign();
        const auto* Open = Domain->FindOpenDecisionEvent();
        if (!TestNotNull(TEXT("Event 2 opens with three answers"), Open) || !TestEqual(TEXT("The card belongs to event 2"), Open->EventId, 2)) { return false; }
        const auto* Definition = Domain->GetDecisionEventDefinition(Open->EventId);
        if (!TestNotNull(TEXT("Event 2 has its definition"), Definition) || !TestEqual(TEXT("Event 2 offers three answers"), static_cast<int32>(Definition->Options.size()), 3)) { return false; }
        const FPaxCampaignDecisionOption* Option = nullptr;
        for (const auto& Candidate : Definition->Options) if (Candidate.Id == OptionId) { Option = &Candidate; break; }
        if (!TestNotNull(TEXT("The selected option exists"), Option)) { return false; }

        const FPaxCampaignDecisionPlan Plan = Domain->BuildDecisionPlan(0, Option->Effect);
        const FPaxCampaignDecisionEffect Preview = Domain->PreviewDecisionOption(Open->EventId, OptionId);
        TestTrue(TEXT("The preview is the plan effect"), Plan.Effect == Preview);
        int32 PlannedRepair = 0, PlannedBuild = 0;
        for (const auto& Repair : Plan.Repairs) { PlannedRepair += Repair.Amount; }
        for (const auto& Step : Plan.JobSteps) { PlannedBuild += Step.Ticks; }
        TestEqual(TEXT("The plan sums repairs into the stated hull effect"), PlannedRepair, Preview.RepairHull);
        TestEqual(TEXT("The plan sums job steps into the stated build effect"), PlannedBuild, Preview.BuildTicks);
        if (OptionId == 3)
        {
            TestTrue(TEXT("The damaged hull gives the repair answer a visible effect"), Preview.RepairHull > 0 && !Plan.Repairs.empty());
        }

        const FString OptionTextName = FString::Printf(TEXT("DecisionEventOptionText%d"), OptionId);
        const auto* OptionText = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(*OptionTextName));
        const FString PreviewText = FPaxLocalization::Translate(UTF8_TO_TCHAR(FPaxCampaign::FormatDecisionEffect(Preview).c_str()));
        if (!TestNotNull(TEXT("The card shows the option text"), OptionText)) { return false; }
        TestTrue(TEXT("The card announces exactly the computed effect before the click"),
            OptionText->GetText().ToString().Contains(TEXT("Wirkung:")) && OptionText->GetText().ToString().Contains(PreviewText));
        const FString ButtonName = FString::Printf(TEXT("DecisionEventOption%d"), OptionId);
        auto* Answer = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(*ButtonName));
        if (!TestNotNull(TEXT("The selected answer button exists"), Answer) || !TestTrue(TEXT("The selected answer button is enabled"), Answer->GetIsEnabled())) { return false; }

        const FDecisionUiSnapshot Before = TakeDecisionUiSnapshot(*Domain);
        Answer->OnClicked.Broadcast();
        Shell->NativeTick(Layout, 0.06f);
        Domain = Session->GetCampaign();
        const FDecisionUiSnapshot After = TakeDecisionUiSnapshot(*Domain);
        TestNull(TEXT("The answered event closes"), Domain->FindOpenDecisionEvent());
        const auto* Entry = Domain->FindDecisionEvent(2);
        if (!TestNotNull(TEXT("The answer is stored on event 2"), Entry)) { return false; }
        TestEqual(TEXT("The clicked answer is the stored option"), Entry->ChosenOption, OptionId);
        TestEqual(TEXT("Energy changes exactly as announced"), After.Energy - Before.Energy, Preview.Energy);
        TestEqual(TEXT("Alloys change exactly as announced"), After.Alloys - Before.Alloys, Preview.Alloys);
        TestEqual(TEXT("Influence changes exactly as announced"), After.Influence - Before.Influence, Preview.Influence);
        TestEqual(TEXT("Relation changes exactly as announced"), After.Relation - Before.Relation, Preview.Relation);
        TestEqual(TEXT("Population changes exactly as announced"), After.Population - Before.Population, Preview.Population);
        TestEqual(TEXT("Unrest changes exactly as announced"), After.Unrest - Before.Unrest, Preview.Unrest);
        TestEqual(TEXT("Hull repair equals the planned repair steps"), static_cast<int32>(After.HullSum - Before.HullSum), PlannedRepair);
        TestEqual(TEXT("Job progress equals the planned job steps"), static_cast<int32>(Before.JobRemainingSum - After.JobRemainingSum), PlannedBuild);
        TestFalse(TEXT("The clock runs after the answer"), Session->IsPaused());
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxDecisionEventLayoutUiTest, "Pax.Campaign.UI.DecisionEventLayout",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxDecisionEventLayoutUiTest::RunTest(const FString&)
{
    TStrongObjectPtr<UPaxUiTestSettings> Settings(NewObject<UPaxUiTestSettings>());
    Settings->SetToDefaults();
    Settings->IsolatedFile = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"),
        FGuid::NewGuid().ToString() + TEXT("-DecisionEventLayout.ini"));
    UPaxGameUserSettings* Previous = GEngine ? Cast<UPaxGameUserSettings>(GEngine->GameUserSettings) : nullptr;
    if (GEngine) { GEngine->GameUserSettings = Settings.Get(); }
    ON_SCOPE_EXIT
    {
        if (GEngine) { GEngine->GameUserSettings = Previous; }
        IFileManager::Get().Delete(*Settings->IsolatedFile, false, true);
    };
    const FVector2D Viewport(1280.f, 720.f);
    const FGeometry Layout = FGeometry::MakeRoot(Viewport, FSlateLayoutTransform());
    const FGeometry LargeLayout = FGeometry::MakeRoot(FVector2D(1920.f, 1080.f), FSlateLayoutTransform());
    Settings->SetReducedMenuMotion(true);

    for (int32 ScaleIndex : {0, 2})
    {
        Settings->SetTextScaleIndex(ScaleIndex);
        TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
        TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
        TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(), UPaxAppShellWidget::StaticClass()));
        if (!TestNotNull(TEXT("The layout shell exists"), Shell.Get())) { return false; }
        Shell->BindCampaign(Session.Get());
        const TSharedRef<SWidget> SlateRoot = Shell->TakeWidget();
        SlateRoot->SlatePrepass(1.f);
        // A virtual window lets real Slate navigation focus reach the card buttons.
        auto Window = SNew(SVirtualWindow).Size(Viewport);
        Window->SetIsFocusable(true);
        Window->SetContent(SlateRoot);
        FSlateApplication& App = FSlateApplication::Get();
        App.RegisterVirtualWindow(Window);
        ON_SCOPE_EXIT
        {
            App.ClearKeyboardFocus();
            App.UnregisterVirtualWindow(Window);
        };
        if (!TestTrue(TEXT("Layout campaign starts"), Session->NewCampaign(DecisionEventsSetup(1, 1)))) { return false; }
        Session->SetAutoPauseMaskForTesting(0);
        Session->SetSpeed(1);
        Shell->ShowScreen(EPaxAppScreen::Galaxy);
        Shell->Refresh();
        Shell->NativeTick(LargeLayout, 0.f);
        const uint64 FirstTick = Session->GetCampaign()->GetState().NextDecisionEventTick;
        Session->AdvanceForTesting(static_cast<double>(FirstTick) / 10.0 + 0.15);
        Shell->NativeTick(LargeLayout, 0.06f);
        if (!TestTrue(TEXT("Event 1 is answered for the layout fixture"), Session->SubmitCommand(DecisionCommand(1, 1)))) { return false; }
        for (int32 Frame = 0; Frame < 12; ++Frame) { Shell->NativeTick(LargeLayout, 0.06f); }
        const uint64 NextTick = Session->GetCampaign()->GetState().NextDecisionEventTick;
        const uint64 CurrentTick = Session->GetCampaign()->GetState().Tick;
        Session->AdvanceForTesting(static_cast<double>(NextTick - CurrentTick) / 10.0 + 0.15);
        Shell->NativeTick(LargeLayout, 0.06f);
        // The card opened at 1920x1080; the window now shrinks while the card is open.
        Shell->NativeTick(Layout, 0.06f);
        if (!TestNotNull(TEXT("The three-answer event card is open"), Session->GetCampaign()->FindOpenDecisionEvent())) { return false; }

        auto* Modal = Cast<UBorder>(Shell->WidgetTree->FindWidget(TEXT("ShellConfirmation")));
        auto* Scroll = Cast<UScrollBox>(Shell->WidgetTree->FindWidget(TEXT("DecisionEventScroll")));
        auto* ScrollSize = Cast<USizeBox>(Shell->WidgetTree->FindWidget(TEXT("DecisionEventScrollSize")));
        if (!TestNotNull(TEXT("The event card has a scrollable body"), Modal) || !TestNotNull(TEXT("The event card scroll exists"), Scroll)
            || !TestNotNull(TEXT("The event scroll has a bounded height"), ScrollSize)) { return false; }
        SlateRoot->SlatePrepass(1.f);
        FGeometry ModalGeometry, ScrollGeometry;
        if (!TestTrue(TEXT("The modal keeps real arranged geometry"), DecisionWidgetArranged(Shell.Get(), Modal, Viewport, ModalGeometry))
            || !TestTrue(TEXT("The scroll keeps real arranged geometry"), DecisionWidgetArranged(Shell.Get(), Scroll, Viewport, ScrollGeometry))) { return false; }
        const FVector2D ModalMin = ModalGeometry.GetAbsolutePosition();
        const FVector2D ModalMax = ModalMin + ModalGeometry.GetAbsoluteSize();
        AddInfo(FString::Printf(TEXT("DecisionEventLayout scale=%d modal %.1f,%.1f..%.1f,%.1f scrollHeight=%.1f scrollEnd=%.1f"),
            ScaleIndex, ModalMin.X, ModalMin.Y, ModalMax.X, ModalMax.Y, ScrollGeometry.GetLocalSize().Y, Scroll->GetScrollOffsetOfEnd()));
        TestTrue(TEXT("The modal stays fully inside the 1280x720 viewport"), ModalMin.X >= -0.5f && ModalMin.Y >= -0.5f && ModalMax.X <= Viewport.X + 0.5f && ModalMax.Y <= Viewport.Y + 0.5f);
        TestTrue(TEXT("The scroll viewport is bounded and visible"), ScrollGeometry.GetLocalSize().Y > 40.f && ScrollGeometry.GetLocalSize().Y <= 580.5f);

        for (int32 OptionId = 1; OptionId <= 3; ++OptionId)
        {
            const FString ButtonName = FString::Printf(TEXT("DecisionEventOption%d"), OptionId);
            auto* Button = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(*ButtonName));
            const FString TextName = FString::Printf(TEXT("DecisionEventOptionText%d"), OptionId);
            auto* TextWidget = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(*TextName));
            if (!TestNotNull(TEXT("Every answer button exists in the layout"), Button) || !TestNotNull(TEXT("Every answer text exists in the layout"), TextWidget)) { return false; }
            bool bInsideScroll = false;
            for (UWidget* Parent = Button->GetParent(); Parent; Parent = Parent->GetParent()) { if (Parent == Scroll) { bInsideScroll = true; break; } }
            TestTrue(TEXT("Every answer button lives inside the scroll body"), bInsideScroll);
            const float DesiredWidth = TextWidget->GetCachedWidget()->GetDesiredSize().X;
            TestTrue(*FString::Printf(TEXT("Every wrapped answer text fits the scroll width (desired %.1f scroll %.1f)"), DesiredWidth, ScrollGeometry.GetLocalSize().X),
                DesiredWidth <= ScrollGeometry.GetLocalSize().X + 1.f);
        }

        for (int32 OptionId = 1; OptionId <= 3; ++OptionId)
        {
            const FString ButtonName = FString::Printf(TEXT("DecisionEventOption%d"), OptionId);
            auto* Button = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(*ButtonName));
            if (!TestNotNull(TEXT("The answer button is present for reachability"), Button)) { return false; }
            bool bReachable = false;
            for (int32 Attempt = 0; Attempt < 4 && !bReachable; ++Attempt)
            {
                SlateRoot->SlatePrepass(1.f);
                FGeometry ScrollNow, ButtonNow;
                if (!TestTrue(TEXT("The scroll stays arranged"), DecisionWidgetArranged(Shell.Get(), Scroll, Viewport, ScrollNow))
                    || !TestTrue(TEXT("The answer button keeps arranged geometry"), DecisionWidgetArranged(Shell.Get(), Button, Viewport, ButtonNow))) { return false; }
                const FVector2D Shift(0.f, Scroll->GetScrollOffset());
                const float Top = ScrollNow.AbsoluteToLocal(ButtonNow.GetAbsolutePosition() - Shift).Y;
                const float Bottom = ScrollNow.AbsoluteToLocal(ButtonNow.GetAbsolutePosition() + ButtonNow.GetAbsoluteSize() - Shift).Y;
                const float ViewHeight = ScrollNow.GetLocalSize().Y;
                if (Top >= -1.f && Bottom <= ViewHeight + 1.f) { bReachable = true; break; }
                float NextOffset = Scroll->GetScrollOffset();
                if (Top < 0.f) { NextOffset += Top; } else { NextOffset += Bottom - ViewHeight; }
                Scroll->SetScrollOffset(FMath::Clamp(NextOffset, 0.f, Scroll->GetScrollOffsetOfEnd()));
            }
            TestTrue(*FString::Printf(TEXT("Answer %d can be fully scrolled into view at scale index %d"), OptionId, ScaleIndex), bReachable);
        }

        auto* AnswerThree = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("DecisionEventOption3")));
        if (!TestNotNull(TEXT("The last answer button is present"), AnswerThree) || !TestTrue(TEXT("The last answer button is enabled"), AnswerThree->GetIsEnabled())) { return false; }
        // Real Slate navigation focus on the last answer must scroll it fully into view.
        Scroll->SetScrollOffset(0.f);
        SlateRoot->SlatePrepass(1.f);
        Shell->NativeTick(Layout, 0.016f);
        App.ClearKeyboardFocus();
        const int32 RevealBaseline = Shell->GetFocusRevealCountForTesting();
        if (!TestTrue(TEXT("The last answer takes real navigation focus"), App.SetKeyboardFocus(AnswerThree->TakeWidget(), EFocusCause::Navigation))) { return false; }
        Shell->NativeTick(Layout, 0.016f);
        TestTrue(TEXT("Keyboard/gamepad focus reveals the scrolled last answer"), Shell->GetFocusRevealCountForTesting() > RevealBaseline);
        FGeometry FocusScroll, FocusButton;
        if (!TestTrue(TEXT("The focused scroll stays arranged"), DecisionWidgetArranged(Shell.Get(), Scroll, Viewport, FocusScroll))
            || !TestTrue(TEXT("The focused answer stays arranged"), DecisionWidgetArranged(Shell.Get(), AnswerThree, Viewport, FocusButton))) { return false; }
        {
            const FVector2D Shift(0.f, Scroll->GetScrollOffset());
            const float Top = FocusScroll.AbsoluteToLocal(FocusButton.GetAbsolutePosition() - Shift).Y;
            const float Bottom = FocusScroll.AbsoluteToLocal(FocusButton.GetAbsolutePosition() + FocusButton.GetAbsoluteSize() - Shift).Y;
            const float Margin = PaxUiMotion::FocusRevealPadding();
            TestTrue(TEXT("The revealed last answer clears the top edge"), Top >= Margin - 2.f);
            TestTrue(TEXT("The revealed last answer clears the bottom edge"), Bottom <= FocusScroll.GetLocalSize().Y - Margin + 2.f);
        }
        App.ClearKeyboardFocus();
        Scroll->SetScrollOffset(0.f);
        SlateRoot->SlatePrepass(1.f);
        // The last answer is clicked after scrolling it into view, so the smallest layout is operable.
        AnswerThree->OnClicked.Broadcast();
        Shell->NativeTick(Layout, 0.06f);
        const auto* Entry = Session->GetCampaign()->FindDecisionEvent(2);
        TestTrue(TEXT("The scrolled last answer is stored and closes the card"),
            Session->GetCampaign()->FindOpenDecisionEvent() == nullptr && Entry && Entry->ChosenOption == 3);
    }
    return true;
}
