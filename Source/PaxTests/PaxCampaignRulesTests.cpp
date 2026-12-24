#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "Engine/GameInstance.h"
#include "Engine/Engine.h"
#include "Engine/UserInterfaceSettings.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "Layout/ArrangedChildren.h"
#include "Layout/Geometry.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "UObject/StrongObjectPtr.h"

#include "Blueprint/WidgetTree.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignBriefing.h"
#include "PaxCampaignGoal.h"
#include "PaxCampaignSubsystem.h"
#include "PaxGameUserSettings.h"
#include "PaxShellActionButton.h"
#include "PaxUiTestSettings.h"
#include "PaxUiTheme.h"
#include "FPaxResearchCatalog.h"

namespace
{
FPaxCampaignSetup GoalRulesSetup(int32 Goal, int32 Difficulty, int32 Seed = 7)
{
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog = true;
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
    Setup.GalaxyFogOfWarVersion = 1;
    Setup.Seed = Seed;
    Setup.SystemCount = 8;
    Setup.CampaignGoal = Goal;
    Setup.AiDifficulty = Difficulty;
    return Setup;
}

int32 CountGoalWarnings(const FPaxCampaignState& State, int32 Level)
{
    int32 Count = 0;
    for (const auto& Event : State.Events)
    {
        if (Event.Kind == EPaxCampaignEventKind::CampaignGoalWarning && Event.EntityId == Level) { ++Count; }
    }
    return Count;
}

TArray<int32> DistinctTechIds(int32 Count, bool& bEnough)
{
    TArray<int32> Ids;
    for (const auto& Tech : FPaxResearchCatalog::Technologies())
    {
        if (Ids.Num() >= Count) { break; }
        if (!Ids.Contains(Tech.Id)) { Ids.Add(Tech.Id); }
    }
    bEnough = Ids.Num() == Count;
    return Ids;
}

UPaxShellActionButton* FindShellAction(UUserWidget* Shell, FName Action, int32 Id = INDEX_NONE)
{
    UPaxShellActionButton* Found = nullptr;
    TArray<UWidget*> Widgets;
    Shell->WidgetTree->GetAllWidgets(Widgets);
    for (UWidget* Widget : Widgets)
    {
        auto* Button = Cast<UPaxShellActionButton>(Widget);
        if (Button && Button->Action == Action && (Id == INDEX_NONE || Button->Id == Id)) { Found = Button; break; }
    }
    return Found;
}

FLinearColor LabelColor(const UTextBlock* Label)
{
    return Label ? Label->GetColorAndOpacity().GetSpecifiedColor() : FLinearColor::Black;
}

bool GoalStripFind(const TSharedRef<SWidget>& Branch, const FGeometry& Geometry,
    const SWidget* Target, FGeometry& Out, int32 Depth = 0)
{
    if (&Branch.Get() == Target) { Out = Geometry; return true; }
    if (Depth > 100) { return false; }
    FArrangedChildren Children(EVisibility::Visible);
    Branch->ArrangeChildren(Geometry, Children);
    for (int32 Index = 0; Index < Children.Num(); ++Index)
    {
        const FArrangedWidget& Child = Children[Index];
        if (GoalStripFind(Child.Widget, Child.Geometry, Target, Out, Depth + 1)) { return true; }
    }
    return false;
}

bool GoalStripBounds(const TSharedRef<SWidget>& Root, const FGeometry& Geometry, const UWidget* Widget, FBox2D& Out)
{
    if (!Widget || !Widget->GetCachedWidget().IsValid()) { return false; }
    FGeometry Arranged;
    if (!GoalStripFind(Root, Geometry, Widget->GetCachedWidget().Get(), Arranged)) { return false; }
    if (Arranged.GetLocalSize().IsNearlyZero()) { return false; }
    Out = FBox2D(Arranged.LocalToAbsolute(FVector2D::ZeroVector),
        Arranged.LocalToAbsolute(Arranged.GetLocalSize()));
    return true;
}

bool GoalStripOverlap(const FBox2D& A, const FBox2D& B, double Tolerance = .5)
{
    return A.Min.X < B.Max.X - Tolerance && A.Max.X > B.Min.X + Tolerance
        && A.Min.Y < B.Max.Y - Tolerance && A.Max.Y > B.Min.Y + Tolerance;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignGoalRulesTest, "Pax.Campaign.Rules.CampaignGoal",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCampaignGoalRulesTest::RunTest(const FString&)
{
    bool bEnoughTechs = false;
    const TArray<int32> Techs = DistinctTechIds(48, bEnoughTechs);
    if (!TestTrue(TEXT("Research catalog holds at least 48 distinct technologies"), bEnoughTechs)) { return false; }

    // Research goal: stored in the setup, warning at 75 % and 90 %, victory at 100 %.
    FPaxCampaign Game;
    if (!TestTrue(TEXT("Research campaign with recruit difficulty starts"), Game.NewGame(GoalRulesSetup(2, 0)).Ok())) { return false; }
    auto& State = const_cast<FPaxCampaignState&>(Game.GetState());
    auto& Player = const_cast<FPaxCampaignEmpire&>(*Game.FindEmpire(0));
    TestEqual(TEXT("The difficulty is stored in the campaign setup"), State.Setup.AiDifficulty, 0);
    TestEqual(TEXT("The rival AI reads the stored difficulty"), Game.GetAiDifficultyFor(1), 0);
    TestEqual(TEXT("An AI-run player empire uses the neutral level"), Game.GetAiDifficultyFor(0), 1);
    TestEqual(TEXT("The research goal is stored in the campaign setup"), State.Setup.CampaignGoal, 2);
    TestEqual(TEXT("Research target counts 48 technologies"), Game.GetGoalProgress(0).Target, 48);
    TestEqual(TEXT("Campaign starts ongoing"), static_cast<int32>(Game.GetOutcome(0)), static_cast<int32>(EPaxCampaignOutcome::Ongoing));
    TestEqual(TEXT("No outcome reason before the end"), static_cast<int32>(Game.GetOutcomeReason(0)), static_cast<int32>(EPaxCampaignOutcomeReason::None));

    Player.CompletedTechIds.assign(Techs.GetData(), Techs.GetData() + 35);
    Game.AdvanceTicks(1);
    TestEqual(TEXT("35 of 48 technologies stay below the first warning"), Game.GetGoalWarningLevel(), 0);
    TestEqual(TEXT("No warning event below 75 percent"), CountGoalWarnings(Game.GetState(), 1), 0);

    Player.CompletedTechIds.push_back(Techs[35]); // 36 of 48 = 75 %
    Game.AdvanceTicks(1);
    TestEqual(TEXT("36 of 48 technologies raise warning level 1"), Game.GetGoalWarningLevel(), 1);
    TestEqual(TEXT("Exactly one 75 percent warning event"), CountGoalWarnings(Game.GetState(), 1), 1);
    Game.AdvanceTicks(5);
    TestEqual(TEXT("Warning level 1 is never repeated"), CountGoalWarnings(Game.GetState(), 1), 1);

    Player.CompletedTechIds.assign(Techs.GetData(), Techs.GetData() + 43); // 43 of 48 = 89.6 %
    Game.AdvanceTicks(1);
    TestEqual(TEXT("43 of 48 technologies still stay below 90 percent"), Game.GetGoalWarningLevel(), 1);
    Player.CompletedTechIds.push_back(Techs[43]); // 44 of 48 = 91.7 %
    Game.AdvanceTicks(1);
    TestEqual(TEXT("44 of 48 technologies raise warning level 2"), Game.GetGoalWarningLevel(), 2);
    TestEqual(TEXT("Exactly one 90 percent warning event"), CountGoalWarnings(Game.GetState(), 2), 1);
    TestEqual(TEXT("The 90 percent event belongs to the player"), Game.GetState().Events.back().Kind == EPaxCampaignEventKind::CampaignGoalWarning ? Game.GetState().Events.back().EntityId : 0, 2);
    Game.AdvanceTicks(5);
    TestEqual(TEXT("Warning level 2 is never repeated"), CountGoalWarnings(Game.GetState(), 2), 1);
    TestEqual(TEXT("47 technologies do not end the campaign"), static_cast<int32>(Game.GetOutcome(0)), static_cast<int32>(EPaxCampaignOutcome::Ongoing));

    Player.CompletedTechIds.assign(Techs.GetData(), Techs.GetData() + 47); // 47 of 48
    Game.AdvanceTicks(1);
    TestEqual(TEXT("47 of 48 technologies keep the campaign ongoing"), static_cast<int32>(Game.GetOutcome(0)), static_cast<int32>(EPaxCampaignOutcome::Ongoing));
    Player.CompletedTechIds.push_back(Techs[47]); // 48 of 48
    Game.AdvanceTicks(1);
    TestEqual(TEXT("The reached research goal ends the campaign"), static_cast<int32>(Game.GetOutcome(0)), static_cast<int32>(EPaxCampaignOutcome::Victory));
    TestEqual(TEXT("The outcome reason is the campaign goal"), static_cast<int32>(Game.GetOutcomeReason(0)), static_cast<int32>(EPaxCampaignOutcomeReason::Goal));
    TestEqual(TEXT("The rival loses to the player goal"), static_cast<int32>(Game.GetOutcome(1)), static_cast<int32>(EPaxCampaignOutcome::Defeat));
    TestEqual(TEXT("The rival outcome reason is also the goal"), static_cast<int32>(Game.GetOutcomeReason(1)), static_cast<int32>(EPaxCampaignOutcomeReason::Goal));
    TestTrue(TEXT("Reached goal reports full progress"), Game.GetGoalProgress(0).bReached && Game.GetGoalProgress(0).Fraction() >= 1.f);
    TestEqual(TEXT("No warning fires after victory"), CountGoalWarnings(Game.GetState(), 2), 1);
    Game.AdvanceTicks(1);
    TestEqual(TEXT("Victory stays stable after the end"), static_cast<int32>(Game.GetOutcome(0)), static_cast<int32>(EPaxCampaignOutcome::Victory));

    // Elimination keeps priority over a reached goal.
    FPaxCampaign Eliminated;
    if (!TestTrue(TEXT("Elimination campaign starts"), Eliminated.NewGame(GoalRulesSetup(2, 1)).Ok())) { return false; }
    auto& ElimState = const_cast<FPaxCampaignState&>(Eliminated.GetState());
    auto& ElimPlayer = const_cast<FPaxCampaignEmpire&>(*Eliminated.FindEmpire(0));
    ElimPlayer.CompletedTechIds.assign(Techs.GetData(), Techs.GetData() + 48);
    for (auto& Planet : ElimState.Planets)
    {
        if (Planet.OwnerEmpireId == 1) { Planet.OwnerEmpireId = -1; Planet.Population = 0; Planet.Buildings.clear(); }
    }
    for (auto& Ship : ElimState.Ships)
    {
        if (Ship.OwnerEmpireId == 1) { Ship.Hull = 0; }
    }
    Eliminated.AdvanceTicks(1);
    TestEqual(TEXT("Elimination still ends the campaign"), static_cast<int32>(Eliminated.GetOutcome(0)), static_cast<int32>(EPaxCampaignOutcome::Victory));
    TestEqual(TEXT("Elimination wins the outcome reason over the goal"), static_cast<int32>(Eliminated.GetOutcomeReason(0)), static_cast<int32>(EPaxCampaignOutcomeReason::Conquest));

    // Free play never warns and never ends through a goal.
    FPaxCampaign Free;
    if (!TestTrue(TEXT("Free campaign starts"), Free.NewGame(GoalRulesSetup(0, 1)).Ok())) { return false; }
    auto& FreePlayer = const_cast<FPaxCampaignEmpire&>(*Free.FindEmpire(0));
    FreePlayer.CompletedTechIds.assign(Techs.GetData(), Techs.GetData() + 48);
    Free.AdvanceTicks(2);
    TestEqual(TEXT("Free play keeps no goal warning"), Free.GetGoalWarningLevel(), 0);
    TestEqual(TEXT("Free play records no goal warning event"), CountGoalWarnings(Free.GetState(), 1) + CountGoalWarnings(Free.GetState(), 2), 0);
    TestEqual(TEXT("Free play stays ongoing with 48 technologies"), static_cast<int32>(Free.GetOutcome(0)), static_cast<int32>(EPaxCampaignOutcome::Ongoing));

    // The setup refuses invalid goal or difficulty values.
    FPaxCampaignSetup Bad = GoalRulesSetup(2, 1);
    Bad.CampaignGoal = 4;
    FPaxCampaign Rejected;
    TestFalse(TEXT("Goal 4 is rejected"), Rejected.NewGame(Bad).Ok());
    Bad = GoalRulesSetup(2, 1);
    Bad.AiDifficulty = 3;
    TestFalse(TEXT("Difficulty 3 is rejected"), Rejected.NewGame(Bad).Ok());
    Bad = GoalRulesSetup(2, 1);
    Bad.AiDifficulty = -1;
    TestFalse(TEXT("Difficulty -1 is rejected"), Rejected.NewGame(Bad).Ok());
    FPaxCampaignSetup Legacy;
    Legacy.CampaignGoal = 1;
    TestFalse(TEXT("Legacy campaigns cannot store a campaign goal"), Rejected.NewGame(Legacy).Ok());
    Legacy = FPaxCampaignSetup();
    Legacy.AiDifficulty = 2;
    TestFalse(TEXT("Legacy campaigns cannot store a difficulty"), Rejected.NewGame(Legacy).Ok());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignEconomySupremacyGoalTest, "Pax.Campaign.Rules.EconomyAndSupremacyGoal",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCampaignEconomySupremacyGoalTest::RunTest(const FString&)
{
    // Economy goal: 4000 stored resources, warned at 3000 and 3600.
    FPaxCampaign Economy;
    if (!TestTrue(TEXT("Economy campaign with admiral difficulty starts"), Economy.NewGame(GoalRulesSetup(3, 2)).Ok())) { return false; }
    auto& State = const_cast<FPaxCampaignState&>(Economy.GetState());
    auto& Player = const_cast<FPaxCampaignEmpire&>(*Economy.FindEmpire(0));
    TestEqual(TEXT("Admiral difficulty reaches the rival AI"), Economy.GetAiDifficultyFor(1), 2);
    TestEqual(TEXT("Economy target is 4000 resources"), Economy.GetGoalProgress(0).Target, 4000);
    TestTrue(TEXT("Economy progress adds energy, alloys and influence"),
        Economy.GetGoalProgress(0).Current == Player.Stock.Energy + Player.Stock.Alloys + Player.Stock.Influence);
    Player.Stock.Energy = 1200; Player.Stock.Alloys = 1200; Player.Stock.Influence = 600; // 3000
    Economy.AdvanceTicks(1);
    TestEqual(TEXT("3000 resources reach exactly warning level 1"), Economy.GetGoalWarningLevel(), 1);
    TestEqual(TEXT("One first economy warning event"), CountGoalWarnings(Economy.GetState(), 1), 1);
    TestEqual(TEXT("Economy campaign is still ongoing at 75 percent"), static_cast<int32>(Economy.GetOutcome(0)), static_cast<int32>(EPaxCampaignOutcome::Ongoing));
    Player.Stock.Energy = 1800; // 3600
    Economy.AdvanceTicks(1);
    TestEqual(TEXT("3600 resources reach warning level 2"), Economy.GetGoalWarningLevel(), 2);
    TestEqual(TEXT("One second economy warning event"), CountGoalWarnings(Economy.GetState(), 2), 1);
    Player.Stock.Energy = 2200; // 4000
    Economy.AdvanceTicks(1);
    TestEqual(TEXT("4000 resources win the economy goal"), static_cast<int32>(Economy.GetOutcome(0)), static_cast<int32>(EPaxCampaignOutcome::Victory));
    TestEqual(TEXT("Economy victory reason is the goal"), static_cast<int32>(Economy.GetOutcomeReason(0)), static_cast<int32>(EPaxCampaignOutcomeReason::Goal));

    // Supremacy goal: majority of all systems (5 of 8), not only inhabited ones.
    FPaxCampaign Supremacy;
    if (!TestTrue(TEXT("Supremacy campaign starts"), Supremacy.NewGame(GoalRulesSetup(1, 1)).Ok())) { return false; }
    auto& SupState = const_cast<FPaxCampaignState&>(Supremacy.GetState());
    const auto StartProgress = Supremacy.GetGoalProgress(0);
    TestEqual(TEXT("Supremacy asks for 5 of 8 systems"), StartProgress.Target, 5);
    TestEqual(TEXT("Player home system counts at the start"), StartProgress.Current, 1);
    TestFalse(TEXT("One colony never reaches supremacy"), StartProgress.bReached);
    TSet<int32> TakenSystems;
    auto TakeNeutralPlanetInNewSystem = [&](int32 MaxSystem) -> bool
    {
        for (auto& Planet : SupState.Planets)
        {
            if (Planet.OwnerEmpireId != -1 || Planet.bDestroyed || Planet.SystemId == 1 || Planet.SystemId == 8
                || Planet.SystemId > MaxSystem || TakenSystems.Contains(Planet.SystemId)) { continue; }
            Planet.OwnerEmpireId = 0;
            Planet.Population = 3;
            TakenSystems.Add(Planet.SystemId);
            return true;
        }
        return false;
    };
    for (int32 Index = 0; Index < 3; ++Index)
    {
        if (!TestTrue(TEXT("Neutral system available for supremacy staging"), TakeNeutralPlanetInNewSystem(7))) { return false; }
    }
    Supremacy.AdvanceTicks(1);
    TestEqual(TEXT("Four systems are 80 percent of the five-system target"), Supremacy.GetGoalProgress(0).Current, 4);
    TestEqual(TEXT("Four of eight systems raise the first supremacy warning"), Supremacy.GetGoalWarningLevel(), 1);
    TestEqual(TEXT("One supremacy warning event was recorded"), CountGoalWarnings(Supremacy.GetState(), 1), 1);
    TestEqual(TEXT("Four systems do not yet win supremacy"), static_cast<int32>(Supremacy.GetOutcome(0)), static_cast<int32>(EPaxCampaignOutcome::Ongoing));
    if (!TestTrue(TEXT("Fifth neutral system available"), TakeNeutralPlanetInNewSystem(7))) { return false; }
    Supremacy.AdvanceTicks(1);
    TestEqual(TEXT("Five of eight systems win supremacy"), static_cast<int32>(Supremacy.GetOutcome(0)), static_cast<int32>(EPaxCampaignOutcome::Victory));
    TestEqual(TEXT("Supremacy victory reason is the goal"), static_cast<int32>(Supremacy.GetOutcomeReason(0)), static_cast<int32>(EPaxCampaignOutcomeReason::Goal));
    TestTrue(TEXT("Supremacy progress reports the stored target"), Supremacy.GetGoalProgress(0).bReached && Supremacy.GetGoalProgress(0).Current >= 5);

    // The tall measurement bot is opt-in and never active in normal gameplay setups.
    FPaxCampaignSetup GameplaySetup = GoalRulesSetup(3, 1);
    GameplaySetup.bGoalMeasurementBot = false;
    FPaxCampaign BotCheck;
    if (!TestTrue(TEXT("Bot check campaign starts"), BotCheck.NewGame(GameplaySetup).Ok())) { return false; }
    if (!TestTrue(TEXT("Player can be switched to AI"), BotCheck.SetEmpireAI(0, true).Ok())) { return false; }
    TestFalse(TEXT("Gameplay AI player is never a tall measurement bot"), BotCheck.IsGoalMeasurementBot(0));
    auto& BotState = const_cast<FPaxCampaignState&>(BotCheck.GetState());
    BotState.Setup.bGoalMeasurementBot = true;
    TestTrue(TEXT("Opt-in measurement flag enables the tall bot for economy"), BotCheck.IsGoalMeasurementBot(0));
    TestFalse(TEXT("The rival is never the measurement bot"), BotCheck.IsGoalMeasurementBot(1));
    BotState.Setup.CampaignGoal = 0;
    TestFalse(TEXT("Free play never uses the tall bot"), BotCheck.IsGoalMeasurementBot(0));
    BotState.Setup.CampaignGoal = 1;
    TestFalse(TEXT("Supremacy never uses the tall bot"), BotCheck.IsGoalMeasurementBot(0));
    BotState.Setup.CampaignGoal = 2;
    TestTrue(TEXT("Research uses the tall bot with the measurement flag"), BotCheck.IsGoalMeasurementBot(0));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignGoalCodecTest, "Pax.Campaign.Rules.GoalCodec",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCampaignGoalCodecTest::RunTest(const FString&)
{
    // Non-default goal rules use the new format 19 and survive a roundtrip.
    FPaxCampaign Game;
    if (!TestTrue(TEXT("Campaign with goal, difficulty and warning starts"), Game.NewGame(GoalRulesSetup(3, 0)).Ok())) { return false; }
    auto& State = const_cast<FPaxCampaignState&>(Game.GetState());
    auto& Player = const_cast<FPaxCampaignEmpire&>(*Game.FindEmpire(0));
    Player.Stock.Energy = 1200; Player.Stock.Alloys = 1200; Player.Stock.Influence = 600;
    Game.AdvanceTicks(1);
    TestEqual(TEXT("Warning level 1 is stored before saving"), Game.GetGoalWarningLevel(), 1);
    const auto Bytes = Game.Serialize();
    if (!TestTrue(TEXT("Campaign with goal rules serializes"), Bytes.size() > 28)) { return false; }
    int32 Version = 0;
    FMemory::Memcpy(&Version, Bytes.data() + 8, sizeof(Version));
    TestEqual(TEXT("Goal rules use campaign goal format 19"), Version, FPaxCampaign::CampaignGoalFormatVersion);
    FPaxCampaign Reloaded;
    const auto Result = FPaxCampaign::Deserialize(Bytes, Reloaded);
    if (!TestTrue(TEXT("Campaign with goal rules deserializes"), Result.Ok())) { AddError(UTF8_TO_TCHAR(Result.Message.c_str())); return false; }
    TestEqual(TEXT("Reload keeps the campaign goal"), Reloaded.GetState().Setup.CampaignGoal, 3);
    TestEqual(TEXT("Reload keeps the AI difficulty"), Reloaded.GetState().Setup.AiDifficulty, 0);
    TestEqual(TEXT("Reload keeps the warning level"), Reloaded.GetGoalWarningLevel(), 1);
    TestEqual(TEXT("Reload keeps the rival difficulty"), Reloaded.GetAiDifficultyFor(1), 0);
    TestEqual(TEXT("Reload keeps economy progress"), Reloaded.GetGoalProgress(0).Current, Game.GetGoalProgress(0).Current);
    TestEqual(TEXT("Reload hash matches"), Reloaded.StateHash(), Game.StateHash());

    // Format 19 stays accepted after a research goal queue is added to the same campaign.
    auto& MutableState = const_cast<FPaxCampaignState&>(Reloaded.GetState());
    MutableState.Setup.ResearchGoalVersion = 2;
    const auto QueueBytes = Reloaded.Serialize();
    if (!TestTrue(TEXT("Campaign with goal rules and research queue serializes"), QueueBytes.size() > 28)) { return false; }
    FMemory::Memcpy(&Version, QueueBytes.data() + 8, sizeof(Version));
    TestEqual(TEXT("Goal rules keep format 19 with a research queue"), Version, FPaxCampaign::CampaignGoalFormatVersion);
    FPaxCampaign ReloadedQueue;
    TestTrue(TEXT("Format 19 with research queue loads"), FPaxCampaign::Deserialize(QueueBytes, ReloadedQueue).Ok());

    // Default setups keep their older format number, so existing format fixtures stay valid.
    FPaxCampaign DefaultGame;
    if (!TestTrue(TEXT("Campaign with default goal rules starts"), DefaultGame.NewGame(GoalRulesSetup(0, 1)).Ok())) { return false; }
    const auto DefaultBytes = DefaultGame.Serialize();
    if (!TestTrue(TEXT("Default campaign serializes"), DefaultBytes.size() > 28)) { return false; }
    FMemory::Memcpy(&Version, DefaultBytes.data() + 8, sizeof(Version));
    TestNotEqual(TEXT("Default goal rules keep the shared telemetry format"), Version, FPaxCampaign::CampaignGoalFormatVersion);
    TestEqual(TEXT("Default goal rules keep the telemetry format 16"), Version, FPaxCampaign::CombatTelemetryFormatVersion);
    FPaxCampaign ReloadedDefault;
    const auto DefaultResult = FPaxCampaign::Deserialize(DefaultBytes, ReloadedDefault);
    if (!TestTrue(TEXT("Default campaign deserializes"), DefaultResult.Ok())) { return false; }
    TestEqual(TEXT("Old format loads goal 0"), ReloadedDefault.GetState().Setup.CampaignGoal, 0);
    TestEqual(TEXT("Old format loads neutral difficulty"), ReloadedDefault.GetState().Setup.AiDifficulty, 1);
    TestEqual(TEXT("Old format loads warning level 0"), ReloadedDefault.GetGoalWarningLevel(), 0);

    // A difficulty-only change also selects format 19 and survives the roundtrip.
    FPaxCampaign DifficultyGame;
    if (!TestTrue(TEXT("Campaign with admiral difficulty and free goal starts"), DifficultyGame.NewGame(GoalRulesSetup(0, 2)).Ok())) { return false; }
    const auto DifficultyBytes = DifficultyGame.Serialize();
    FMemory::Memcpy(&Version, DifficultyBytes.data() + 8, sizeof(Version));
    TestEqual(TEXT("Stored difficulty alone selects format 19"), Version, FPaxCampaign::CampaignGoalFormatVersion);
    FPaxCampaign ReloadedDifficulty;
    TestTrue(TEXT("Difficulty-only format 19 loads"), FPaxCampaign::Deserialize(DifficultyBytes, ReloadedDifficulty).Ok());
    TestEqual(TEXT("Reload keeps admiral difficulty with free goal"), ReloadedDifficulty.GetState().Setup.AiDifficulty, 2);
    TestEqual(TEXT("Reload keeps free goal"), ReloadedDifficulty.GetState().Setup.CampaignGoal, 0);

    // A goal without difficulty uses format 19 at warning level 0.
    FPaxCampaign GoalOnly;
    if (!TestTrue(TEXT("Campaign with research goal and neutral difficulty starts"), GoalOnly.NewGame(GoalRulesSetup(2, 1)).Ok())) { return false; }
    const auto GoalOnlyBytes = GoalOnly.Serialize();
    FMemory::Memcpy(&Version, GoalOnlyBytes.data() + 8, sizeof(Version));
    TestEqual(TEXT("Goal alone selects format 19"), Version, FPaxCampaign::CampaignGoalFormatVersion);
    FPaxCampaign ReloadedGoalOnly;
    TestTrue(TEXT("Goal-only format 19 loads"), FPaxCampaign::Deserialize(GoalOnlyBytes, ReloadedGoalOnly).Ok());
    TestEqual(TEXT("Reload keeps research goal at warning level 0"), ReloadedGoalOnly.GetState().Setup.CampaignGoal, 2);
    TestEqual(TEXT("Reload keeps neutral difficulty"), ReloadedGoalOnly.GetState().Setup.AiDifficulty, 1);
    TestEqual(TEXT("Reload keeps warning level 0"), ReloadedGoalOnly.GetGoalWarningLevel(), 0);

    // Validation rejects a stored warning without a goal and out-of-range warning levels.
    FPaxCampaign CorruptWarning;
    if (!TestTrue(TEXT("Warning validation campaign starts"), CorruptWarning.NewGame(GoalRulesSetup(0, 2)).Ok())) { return false; }
    auto& CorruptState = const_cast<FPaxCampaignState&>(CorruptWarning.GetState());
    CorruptState.GoalWarningLevel = 1;
    TestFalse(TEXT("Free goal with a stored warning level is rejected"), CorruptWarning.ValidateState().Ok());
    TestTrue(TEXT("Invalid warning state is not serialized"), CorruptWarning.Serialize().empty());
    CorruptState.Setup.CampaignGoal = 2;
    CorruptState.GoalWarningLevel = 3;
    TestFalse(TEXT("Warning level 3 is rejected"), CorruptWarning.ValidateState().Ok());
    CorruptState.GoalWarningLevel = 0;
    TestTrue(TEXT("Goal with warning level 0 is valid"), CorruptWarning.ValidateState().Ok());

    // New warning copy is translated in English.
    TestEqual(TEXT("Goal warning event title translates"), FPaxLocalization::Translate(FString(TEXT("Partieziel in Reichweite")), 1), FString(TEXT("Campaign goal in reach")));
    TestEqual(TEXT("75 percent warning detail translates"), FPaxLocalization::Translate(FString(TEXT("Partieziel: Fast erreicht (75 %).")), 1), FString(TEXT("Campaign goal: nearly reached (75 %).")));
    TestEqual(TEXT("90 percent warning detail translates"), FPaxLocalization::Translate(FString(TEXT("Partieziel: Kurz vor dem Ziel (90 %).")), 1), FString(TEXT("Campaign goal: close to the goal (90 %).")));
    TestEqual(TEXT("Goal victory verdict prefix translates"), FPaxLocalization::Translate(FString(TEXT("Urteil: Sieg. Partieziel erreicht: %s (%s).")), 1), FString(TEXT("Verdict: Victory. Campaign goal reached: %s (%s).")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignGoalUiRulesTest, "Pax.Campaign.UI.CampaignGoalRules",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCampaignGoalUiRulesTest::RunTest(const FString&)
{
    // Existing installs stored the former Free default (0): migrate once to research, then keep explicit choices.
    {
        const FString LegacyFile = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"),
            FGuid::NewGuid().ToString() + TEXT("-LegacyCampaignGoal.ini"));
        {
            TStrongObjectPtr<UPaxUiTestSettings> Legacy(NewObject<UPaxUiTestSettings>());
            Legacy->SetToDefaults();
            Legacy->SetCampaignGoal(0);
            Legacy->SaveConfig(CPF_Config, *LegacyFile);
            FString LegacyText;
            if (!TestTrue(TEXT("Legacy config file is readable"), FFileHelper::LoadFileToString(LegacyText, *LegacyFile))) { return false; }
            LegacyText.ReplaceInline(TEXT("CampaignGoalDefaultVersion=1"), TEXT("CampaignGoalDefaultVersion=0"));
            if (!LegacyText.Contains(TEXT("CampaignGoalDefaultVersion=")))
            {
                LegacyText.ReplaceInline(TEXT("CampaignGoal=0"), TEXT("CampaignGoal=0\r\nCampaignGoalDefaultVersion=0"));
            }
            if (!TestTrue(TEXT("Legacy config file is written"), FFileHelper::SaveStringToFile(LegacyText, *LegacyFile))) { return false; }
        }
        {
            TStrongObjectPtr<UPaxUiTestSettings> Defaults(NewObject<UPaxUiTestSettings>());
            Defaults->SetToDefaults();
            TestEqual(TEXT("Defaults use the research goal"), Defaults->GetCampaignGoal(), 2);
            TStrongObjectPtr<UPaxUiTestSettings> Loaded(NewObject<UPaxUiTestSettings>());
            Loaded->SetToDefaults();
            Loaded->LoadConfig(nullptr, *LegacyFile);
            TestEqual(TEXT("An old config with Free loads before migration"), Loaded->GetCampaignGoal(), 0);
            Loaded->ValidateSettings();
            TestEqual(TEXT("An old config with the former Free default migrates to research"), Loaded->GetCampaignGoal(), 2);
            Loaded->SetCampaignGoal(0);
            Loaded->ValidateSettings();
            TestEqual(TEXT("An explicit Free choice after migration is kept"), Loaded->GetCampaignGoal(), 0);
        }
        IFileManager::Get().Delete(*LegacyFile, false, true);
    }
    TStrongObjectPtr<UPaxUiTestSettings> Settings(NewObject<UPaxUiTestSettings>());
    Settings->SetToDefaults();
    Settings->IsolatedFile = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"),
        FGuid::NewGuid().ToString() + TEXT("-CampaignGoalRules.ini"));
    UPaxGameUserSettings* Previous = GEngine ? Cast<UPaxGameUserSettings>(GEngine->GameUserSettings) : nullptr;
    if (GEngine) { GEngine->GameUserSettings = Settings.Get(); }
    ON_SCOPE_EXIT
    {
        if (GEngine) { GEngine->GameUserSettings = Previous; }
        IFileManager::Get().Delete(*Settings->IsolatedFile, false, true);
    };
    UPaxGameUserSettings* Prefs = UPaxGameUserSettings::GetPaxSettings();
    if (!TestTrue(TEXT("Isolated settings are active"), Prefs == Settings.Get())) { return false; }

    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(), UPaxAppShellWidget::StaticClass()));
    if (!TestNotNull(TEXT("The campaign shell exists"), Shell.Get())) { return false; }
    Shell->BindCampaign(Session.Get());
    // Reset restores the default goal for new campaigns.
    Prefs->SetCampaignGoal(0);
    Prefs->SetToDefaults();
    TestEqual(TEXT("Reset restores the research goal default"), Prefs->GetCampaignGoal(), 2);
    Shell->ShowScreen(EPaxAppScreen::NewGame);

    // New Game explains the documented difficulty factors and the goal rule.
    auto* RuleHint = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("SetupGoalRuleHint")));
    if (!TestNotNull(TEXT("The New Game page explains the goal rule"), RuleHint)) { return false; }
    TestTrue(TEXT("The goal rule names both warning thresholds and the victory"), RuleHint->GetText().ToString().Contains(TEXT("75 % und 90 %"))
        && RuleHint->GetText().ToString().Contains(TEXT("Sieg")));
    auto* DifficultySummary = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("SetupDifficultySummary")));
    if (!TestNotNull(TEXT("Difficulty summary exists"), DifficultySummary)) { return false; }
    TestTrue(TEXT("Officer hint documents scout time and attack margin"), DifficultySummary->GetText().ToString().Contains(TEXT("150 s"))
        && DifficultySummary->GetText().ToString().Contains(TEXT("einem Schiff Überzahl")));

    // New games default to research; free play is clearly labelled as an endless game.
    TestEqual(TEXT("New games default to the research goal"), Prefs->GetCampaignGoal(), 2);
    auto* GoalZero = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("SetupGoal0")));
    auto* GoalTwo = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("SetupGoal2")));
    if (!TestNotNull(TEXT("Free play goal choice exists"), GoalZero) || !TestNotNull(TEXT("Research goal choice exists"), GoalTwo)) { return false; }
    TestTrue(TEXT("The research goal is preselected"), GoalTwo->IsSelectionMarked());
    const auto* GoalZeroLabel = Cast<UTextBlock>(GoalZero->GetContent());
    TestTrue(TEXT("Free play is labelled as an endless game"), GoalZeroLabel && GoalZeroLabel->GetText().ToString().Contains(TEXT("Endlosspiel")));
    auto* GoalSummary = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("SetupGoalSummary")));
    TestTrue(TEXT("Default goal summary names the research goal"), GoalSummary && GoalSummary->GetText().ToString().Contains(TEXT("48 Technologien")));
    GoalZero->OnClicked.Broadcast();
    TestEqual(TEXT("Free play can still be chosen for new campaigns"), Prefs->GetCampaignGoal(), 0);
    GoalSummary = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("SetupGoalSummary")));
    TestTrue(TEXT("Free play description marks the endless game without a victory condition"),
        GoalSummary && GoalSummary->GetText().ToString().Contains(TEXT("Endlosspiel")) && GoalSummary->GetText().ToString().Contains(TEXT("Siegbedingung")));
    auto* FreeRuleHint = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("SetupGoalRuleHint")));
    TestTrue(TEXT("Free play rule hint names the endless game instead of thresholds and victory"),
        FreeRuleHint && FreeRuleHint->GetText().ToString().Contains(TEXT("Endlosspiel"))
        && FreeRuleHint->GetText().ToString().Contains(TEXT("Ausschaltung")) && !FreeRuleHint->GetText().ToString().Contains(TEXT("Sieg bei 100 %")));
    GoalTwo = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("SetupGoal2")));
    if (!TestNotNull(TEXT("Research goal choice still exists"), GoalTwo)) { return false; }
    GoalTwo->OnClicked.Broadcast();
    RuleHint = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("SetupGoalRuleHint")));
    TestTrue(TEXT("The goal rule hint returns to thresholds and victory for a goal"),
        RuleHint && RuleHint->GetText().ToString().Contains(TEXT("75 % und 90 %")) && RuleHint->GetText().ToString().Contains(TEXT("Sieg bei 100 %")));
    auto* DifficultyZero = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("SetupDifficulty0")));
    if (!TestNotNull(TEXT("Recruit difficulty choice exists"), DifficultyZero)) { return false; }
    DifficultyZero->OnClicked.Broadcast();
    TestEqual(TEXT("Goal choice updates the new-game preference"), Prefs->GetCampaignGoal(), 2);
    TestEqual(TEXT("Difficulty choice updates the new-game preference"), Prefs->GetAiAggression(), 0);
    DifficultySummary = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("SetupDifficultySummary")));
    TestTrue(TEXT("Recruit hint documents the documented factors"), DifficultySummary && DifficultySummary->GetText().ToString().Contains(TEXT("300 s"))
        && DifficultySummary->GetText().ToString().Contains(TEXT("zwei Schiffen Überzahl")) && DifficultySummary->GetText().ToString().Contains(TEXT("höchstens")));
    GoalSummary = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("SetupGoalSummary")));
    TestTrue(TEXT("Research goal summary names 48 technologies"), GoalSummary && GoalSummary->GetText().ToString().Contains(TEXT("48 Technologien")));

    // Starting the campaign copies both preferences into the campaign setup.
    auto* Start = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("StartCampaign")));
    if (!TestNotNull(TEXT("Start campaign action exists"), Start)) { return false; }
    Start->OnClicked.Broadcast();
    if (!TestTrue(TEXT("The campaign starts"), Session->HasActiveGame())) { return false; }
    TestEqual(TEXT("Goal becomes a campaign rule"), Session->GetCampaign()->GetState().Setup.CampaignGoal, 2);
    TestEqual(TEXT("Difficulty becomes a campaign rule"), Session->GetCampaign()->GetState().Setup.AiDifficulty, 0);
    TestEqual(TEXT("The rival AI reads the stored difficulty"), Session->GetCampaign()->GetAiDifficultyFor(1), 0);
    auto* StartClock = FindShellAction(Shell.Get(), TEXT("StartClock"));
    if (!TestNotNull(TEXT("Planning card offers the start-time action"), StartClock)) { return false; }
    TestTrue(TEXT("Interactive start opens paused for planning"), Session->IsPaused() && Session->IsPlanningPausePending());
    StartClock->OnClicked.Broadcast();
    TestFalse(TEXT("Planning start resumes the campaign clock"), Session->IsPaused());
    Session->SetAutoPauseMaskForTesting(0);
    Shell->ShowScreen(EPaxAppScreen::Galaxy);
    Shell->Refresh();

    auto* Strip = Cast<USizeBox>(Shell->WidgetTree->FindWidget(TEXT("CampaignGoalStrip")));
    auto* StripTitle = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CampaignGoalStripTitle")));
    auto* StripStatus = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CampaignGoalStripProgress")));
    auto* StripBar = Cast<UProgressBar>(Shell->WidgetTree->FindWidget(TEXT("CampaignGoalBar")));
    if (!TestNotNull(TEXT("Goal strip exists"), Strip) || !TestNotNull(TEXT("Goal strip title exists"), StripTitle)
        || !TestNotNull(TEXT("Goal strip status exists"), StripStatus) || !TestNotNull(TEXT("Goal strip bar exists"), StripBar)) { return false; }
    TestEqual(TEXT("Goal strip is visible on the galaxy screen"), static_cast<int32>(Strip->GetVisibility()), static_cast<int32>(ESlateVisibility::Visible));
    TestEqual(TEXT("Goal strip names the campaign goal"), StripTitle->GetText().ToString(), FString(TEXT("Partieziel · Forschung")));
    TestTrue(TEXT("Goal strip shows the initial progress"), StripStatus->GetText().ToString().Contains(TEXT("/48 Technologien")));

    // Changing options or setup choices only changes the default for new campaigns.
    Shell->ShowScreen(EPaxAppScreen::Options);
    if (auto* AiOption = FindShellAction(Shell.Get(), TEXT("AiAggression")))
    {
        AiOption->OnClicked.Broadcast();
        TestEqual(TEXT("Options update the default for new campaigns"), Prefs->GetAiAggression(), 1);
        TestEqual(TEXT("Options never change the running difficulty"), Session->GetCampaign()->GetState().Setup.AiDifficulty, 0);
    }
    else { AddError(TEXT("Options expose the AI behavior action")); return false; }
    Shell->ShowScreen(EPaxAppScreen::NewGame);
    auto* NewDifficultyTwo = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("SetupDifficulty2")));
    if (!TestNotNull(TEXT("Admiral choice exists"), NewDifficultyTwo)) { return false; }
    NewDifficultyTwo->OnClicked.Broadcast();
    DifficultySummary = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("SetupDifficultySummary")));
    TestTrue(TEXT("Admiral hint documents scout time and equal-strength attack"), DifficultySummary && DifficultySummary->GetText().ToString().Contains(TEXT("75 s"))
        && DifficultySummary->GetText().ToString().Contains(TEXT("Gleichstand")) && DifficultySummary->GetText().ToString().Contains(TEXT("zwei Kriegsschiffe mehr")));
    TestEqual(TEXT("Setup choice updates the default for new campaigns"), Prefs->GetAiAggression(), 2);
    TestEqual(TEXT("Setup choice never changes the running difficulty"), Session->GetCampaign()->GetState().Setup.AiDifficulty, 0);
    Shell->ShowScreen(EPaxAppScreen::Galaxy);
    Shell->Refresh();

    // Live progress: warning at 75 % (amber), 90 % (coral), victory at 100 %.
    bool bEnoughTechs = false;
    const TArray<int32> Techs = DistinctTechIds(48, bEnoughTechs);
    if (!TestTrue(TEXT("Catalog holds 48 technologies"), bEnoughTechs)) { return false; }
    auto& State = const_cast<FPaxCampaignState&>(Session->GetCampaign()->GetState());
    auto& Player = const_cast<FPaxCampaignEmpire&>(*Session->GetCampaign()->FindEmpire(0));
    auto SetTechs = [&](int32 Count) { Player.CompletedTechIds.assign(Techs.GetData(), Techs.GetData() + Count); };

    SetTechs(36);
    Session->AdvanceForTesting(0.15);
    Shell->Refresh();
    TestEqual(TEXT("36 of 48 technologies store warning level 1"), Session->GetCampaign()->GetGoalWarningLevel(), 1);
    TestTrue(TEXT("Strip shows 36 of 48 technologies"), StripStatus->GetText().ToString().Contains(TEXT("36/48 Technologien")));
    TestTrue(TEXT("Strip shows the first warning"), StripStatus->GetText().ToString().Contains(TEXT("Fast erreicht")));
    TestTrue(TEXT("First warning uses amber"), LabelColor(StripTitle).Equals(FPaxUiTheme::Amber(), 0.01f));

    SetTechs(44);
    Session->AdvanceForTesting(0.15);
    Shell->Refresh();
    TestEqual(TEXT("44 of 48 technologies store warning level 2"), Session->GetCampaign()->GetGoalWarningLevel(), 2);
    TestTrue(TEXT("Strip shows 44 of 48 technologies"), StripStatus->GetText().ToString().Contains(TEXT("44/48 Technologien")));
    TestTrue(TEXT("Strip shows the second warning"), StripStatus->GetText().ToString().Contains(TEXT("Kurz vor dem Ziel")));
    TestTrue(TEXT("Second warning uses coral"), LabelColor(StripTitle).Equals(FPaxUiTheme::Coral(), 0.01f));
    int32 Warnings75 = 0, Warnings90 = 0;
    for (const auto& Event : State.Events)
    {
        if (Event.Kind != EPaxCampaignEventKind::CampaignGoalWarning) { continue; }
        if (Event.EntityId >= 2) { ++Warnings90; } else { ++Warnings75; }
    }
    TestEqual(TEXT("One 75 percent warning event was recorded"), Warnings75, 1);
    TestEqual(TEXT("One 90 percent warning event was recorded"), Warnings90, 1);
    TestEqual(TEXT("Campaign is still ongoing below the goal"), static_cast<int32>(Session->GetOutcome()), static_cast<int32>(EPaxCampaignOutcome::Ongoing));

    SetTechs(48);
    Session->AdvanceForTesting(0.15);
    Shell->Refresh();
    TestTrue(TEXT("Reaching 48 technologies ends the campaign"), Session->HasEnded());
    TestEqual(TEXT("Outcome is a victory for the player"), static_cast<int32>(Session->GetOutcome()), static_cast<int32>(EPaxCampaignOutcome::Victory));
    TestEqual(TEXT("Outcome reason is the campaign goal"), static_cast<int32>(Session->GetCampaign()->GetOutcomeReason(0)), static_cast<int32>(EPaxCampaignOutcomeReason::Goal));
    TestEqual(TEXT("The rival loses to the player goal"), static_cast<int32>(Session->GetCampaign()->GetOutcome(1)), static_cast<int32>(EPaxCampaignOutcome::Defeat));
    auto* OutcomeBackdrop = Shell->GetWidgetFromName(TEXT("CampaignOutcome"));
    auto* OutcomeTitle = Cast<UTextBlock>(Shell->GetWidgetFromName(TEXT("CampaignOutcomeTitle")));
    auto* OutcomeSummary = Cast<UTextBlock>(Shell->GetWidgetFromName(TEXT("CampaignOutcomeSummary")));
    if (!TestNotNull(TEXT("Outcome backdrop exists"), OutcomeBackdrop) || !TestNotNull(TEXT("Outcome title exists"), OutcomeTitle)
        || !TestNotNull(TEXT("Outcome summary exists"), OutcomeSummary)) { return false; }
    TestTrue(TEXT("Outcome overlay opens for the goal victory"), OutcomeBackdrop->IsVisible());
    TestEqual(TEXT("Outcome title is victory"), OutcomeTitle->GetText().ToString(), FString(TEXT("Sieg")));
    TestTrue(TEXT("Outcome verdict names the reached campaign goal"),
        OutcomeSummary->GetText().ToString().Contains(TEXT("Urteil: Sieg. Partieziel erreicht: Forschung (48/48 Technologien).")));
    TestEqual(TEXT("Goal strip yields to the outcome overlay"), static_cast<int32>(Strip->GetVisibility()), static_cast<int32>(ESlateVisibility::Collapsed));

    // A new free campaign hides the strip and clears the old outcome overlay.
    if (!TestTrue(TEXT("Free campaign starts"), Session->NewCampaign(GoalRulesSetup(0, 1)))) { return false; }
    Shell->ShowScreen(EPaxAppScreen::Galaxy);
    Shell->Refresh();
    TestEqual(TEXT("Free play hides the goal strip"), static_cast<int32>(Strip->GetVisibility()), static_cast<int32>(ESlateVisibility::Collapsed));
    TestFalse(TEXT("New campaign clears the old outcome overlay"), OutcomeBackdrop->IsVisible());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignRivalGoalPlayTest, "Pax.Campaign.Rules.RivalGoalPlay",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCampaignRivalGoalPlayTest::RunTest(const FString&)
{
    bool bEnoughTechs = false;
    const TArray<int32> Techs = DistinctTechIds(48, bEnoughTechs);
    if (!TestTrue(TEXT("Catalog holds 48 technologies"), bEnoughTechs)) { return false; }

    // The rival pursues the same research goal and can win with it.
    FPaxCampaign Research;
    if (!TestTrue(TEXT("Research campaign starts"), Research.NewGame(GoalRulesSetup(2, 1)).Ok())) { return false; }
    auto& Rival = const_cast<FPaxCampaignEmpire&>(*Research.FindEmpire(1));
    Rival.CompletedTechIds.assign(Techs.GetData(), Techs.GetData() + 47);
    Research.AdvanceTicks(1);
    TestEqual(TEXT("47 rival technologies keep the campaign ongoing"), static_cast<int32>(Research.GetOutcome(0)), static_cast<int32>(EPaxCampaignOutcome::Ongoing));
    Rival.CompletedTechIds.push_back(Techs[47]);
    Research.AdvanceTicks(1);
    TestEqual(TEXT("The rival reaching the research goal defeats the player"), static_cast<int32>(Research.GetOutcome(0)), static_cast<int32>(EPaxCampaignOutcome::Defeat));
    TestEqual(TEXT("The rival wins by its campaign goal"), static_cast<int32>(Research.GetOutcome(1)), static_cast<int32>(EPaxCampaignOutcome::Victory));
    TestEqual(TEXT("The rival victory reason is the campaign goal"), static_cast<int32>(Research.GetOutcomeReason(1)), static_cast<int32>(EPaxCampaignOutcomeReason::Goal));
    TestEqual(TEXT("The player defeat reason is the campaign goal"), static_cast<int32>(Research.GetOutcomeReason(0)), static_cast<int32>(EPaxCampaignOutcomeReason::Goal));
    TestTrue(TEXT("The rival progress reports the reached goal"), Research.GetGoalProgress(1).bReached && Research.GetGoalProgress(1).Current == 48);
    TestFalse(TEXT("The player progress stays below the goal"), Research.GetGoalProgress(0).bReached);

    // Elimination keeps priority over a reached rival goal.
    FPaxCampaign Conquered;
    if (!TestTrue(TEXT("Conquest campaign starts"), Conquered.NewGame(GoalRulesSetup(2, 1)).Ok())) { return false; }
    auto& ConqueredState = const_cast<FPaxCampaignState&>(Conquered.GetState());
    auto& ConqueredRival = const_cast<FPaxCampaignEmpire&>(*Conquered.FindEmpire(1));
    ConqueredRival.CompletedTechIds.assign(Techs.GetData(), Techs.GetData() + 48);
    for (auto& Planet : ConqueredState.Planets)
    {
        if (Planet.OwnerEmpireId == 1) { Planet.OwnerEmpireId = -1; Planet.Population = 0; Planet.Buildings.clear(); }
    }
    for (auto& Ship : ConqueredState.Ships) { if (Ship.OwnerEmpireId == 1) { Ship.Hull = 0; } }
    Conquered.AdvanceTicks(1);
    TestEqual(TEXT("Elimination wins over a reached rival goal"), static_cast<int32>(Conquered.GetOutcome(0)), static_cast<int32>(EPaxCampaignOutcome::Victory));
    TestEqual(TEXT("The elimination reason is conquest"), static_cast<int32>(Conquered.GetOutcomeReason(0)), static_cast<int32>(EPaxCampaignOutcomeReason::Conquest));

    // Economy goal: higher progress wins when both sides reach the goal on the same tick.
    FPaxCampaign Economy;
    if (!TestTrue(TEXT("Economy campaign starts"), Economy.NewGame(GoalRulesSetup(3, 1)).Ok())) { return false; }
    Economy.AdvanceTicks(1); // leave the start tick before staging the stocks
    if (auto* Relation = const_cast<FPaxCampaignRelation*>(Economy.FindRelation(0, 1))) { Relation->Value = FPaxCampaign::DiplomacyMaxValue; }
    auto& EconomyPlayer = const_cast<FPaxCampaignEmpire&>(*Economy.FindEmpire(0));
    auto& EconomyRival = const_cast<FPaxCampaignEmpire&>(*Economy.FindEmpire(1));
    EconomyPlayer.Stock.Energy = 1400; EconomyPlayer.Stock.Alloys = 1400; EconomyPlayer.Stock.Influence = 1300; // 4100
    EconomyRival.Stock.Energy = 2000; EconomyRival.Stock.Alloys = 2000; EconomyRival.Stock.Influence = 2000; // 6000
    Economy.AdvanceTicks(1);
    TestTrue(TEXT("Both sides reach the economy goal on the same tick"), Economy.GetGoalProgress(0).bReached && Economy.GetGoalProgress(1).bReached);
    TestEqual(TEXT("Higher progress beats the lower empire id"), static_cast<int32>(Economy.GetOutcome(1)), static_cast<int32>(EPaxCampaignOutcome::Victory));
    TestEqual(TEXT("The player with lower progress loses the goal race"), static_cast<int32>(Economy.GetOutcome(0)), static_cast<int32>(EPaxCampaignOutcome::Defeat));

    // Economy goal: equal progress on the same tick goes to the lower empire id.
    FPaxCampaign Tie;
    if (!TestTrue(TEXT("Tie campaign starts"), Tie.NewGame(GoalRulesSetup(3, 1)).Ok())) { return false; }
    Tie.AdvanceTicks(1);
    if (auto* Relation = const_cast<FPaxCampaignRelation*>(Tie.FindRelation(0, 1))) { Relation->Value = FPaxCampaign::DiplomacyMaxValue; }
    auto& TiePlayer = const_cast<FPaxCampaignEmpire&>(*Tie.FindEmpire(0));
    auto& TieRival = const_cast<FPaxCampaignEmpire&>(*Tie.FindEmpire(1));
    TiePlayer.Stock.Energy = 1500; TiePlayer.Stock.Alloys = 1500; TiePlayer.Stock.Influence = 1500;
    TieRival.Stock.Energy = 1500; TieRival.Stock.Alloys = 1500; TieRival.Stock.Influence = 1500;
    Tie.AdvanceTicks(1);
    TestEqual(TEXT("Equal progress counts the same on both sides"), Tie.GetGoalProgress(0).Current, Tie.GetGoalProgress(1).Current);
    TestEqual(TEXT("Equal progress goes to the lower empire id"), static_cast<int32>(Tie.GetOutcome(0)), static_cast<int32>(EPaxCampaignOutcome::Victory));
    TestEqual(TEXT("The rival loses the tie"), static_cast<int32>(Tie.GetOutcome(1)), static_cast<int32>(EPaxCampaignOutcome::Defeat));

    // Free play: the rival has no goal to reach, even with 48 technologies.
    FPaxCampaign Free;
    if (!TestTrue(TEXT("Free campaign starts"), Free.NewGame(GoalRulesSetup(0, 1)).Ok())) { return false; }
    auto& FreeRival = const_cast<FPaxCampaignEmpire&>(*Free.FindEmpire(1));
    FreeRival.CompletedTechIds.assign(Techs.GetData(), Techs.GetData() + 48);
    Free.AdvanceTicks(2);
    TestEqual(TEXT("Free play never ends through a rival goal"), static_cast<int32>(Free.GetOutcome(0)), static_cast<int32>(EPaxCampaignOutcome::Ongoing));
    TestEqual(TEXT("Free play keeps the rival outcome ongoing"), static_cast<int32>(Free.GetOutcome(1)), static_cast<int32>(EPaxCampaignOutcome::Ongoing));

    // Difficulty controls the goal investment cadence.
    TestEqual(TEXT("Recruit invests in goal buildings every 90 s"), FPaxCampaign::AiGoalInvestmentIntervalFor(0), 900);
    TestEqual(TEXT("Officer invests in goal buildings every 60 s"), FPaxCampaign::AiGoalInvestmentIntervalFor(1), 600);
    TestEqual(TEXT("Admiral invests in goal buildings every 45 s"), FPaxCampaign::AiGoalInvestmentIntervalFor(2), 450);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignRivalAiDiplomacyTest, "Pax.Campaign.Rules.RivalAiDiplomacy",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCampaignRivalAiDiplomacyTest::RunTest(const FString&)
{
    const auto Ability = [](int32 EmpireId, int32 TargetEmpireId, int32 AbilityId)
    {
        FPaxCampaignCommand Command;
        Command.Kind = EPaxCampaignCommandKind::Ability;
        Command.EmpireId = EmpireId; Command.DefinitionId = AbilityId; Command.X = TargetEmpireId;
        return Command;
    };
    FPaxCampaign Ai;
    if (!TestTrue(TEXT("AI goal campaign starts"), Ai.NewGame(GoalRulesSetup(2, 0)).Ok())) { return false; }
    auto& AiState = const_cast<FPaxCampaignState&>(Ai.GetState());
    auto& RivalEmpire = const_cast<FPaxCampaignEmpire&>(*Ai.FindEmpire(1));
    auto& PlayerEmpire = const_cast<FPaxCampaignEmpire&>(*Ai.FindEmpire(0));

    // The rival gifts and offers contact to the human player; the offer waits as pending.
    bool bContactPending = false;
    for (int32 Tick = 0; Tick < 9000 && !bContactPending; ++Tick)
    {
        Ai.AdvanceTicks(1);
        const auto* Relation = Ai.FindRelation(0, 1);
        bContactPending = Relation && Relation->PendingFromEmpireId == 1 && Relation->PendingLevel == 1;
    }
    if (!TestTrue(TEXT("The rival offers contact to the human player within 15 minutes"), bContactPending)) { return false; }
    auto* Relation = Ai.FindRelation(0, 1);
    TestEqual(TEXT("Contact waits at war until the player answers"), static_cast<int32>(Relation->Level), static_cast<int32>(EPaxCampaignRelation::War));
    TestTrue(TEXT("The rival offers contact once the relation meets the threshold"), Relation->Value >= 20);
    auto Usage = Ai.GetDiplomacyUsage(1);
    TestTrue(TEXT("The rival offered the treaty through the diplomacy command"), Usage.Offers >= 1);
    TestEqual(TEXT("No treaty counts before the player answers"), Usage.Treaties, 0);
    TestEqual(TEXT("The rival never declares war on its own"), Usage.Wars, 0);
    TestTrue(TEXT("The rival researches contact as part of its goal"), Ai.HasTech(1, 1155));
    TestTrue(TEXT("Goal research marks the research goal version"), AiState.Setup.ResearchGoalVersion >= 2);
    TestTrue(TEXT("The rival binds its research slot to the goal path"), RivalEmpire.ResearchGoalTechId != 0 || !RivalEmpire.ResearchGoalQueue.empty());

    // The player accepts; the rival waits for its next step and offers trade after research.
    const int32 ValueBeforeAccept = Relation->Value;
    if (!TestTrue(TEXT("The player accepts the contact offer"), Ai.DoAbility(Ability(0, 1, 8013)).Ok())) { return false; }
    Relation = Ai.FindRelation(0, 1);
    TestEqual(TEXT("The accepted contact sets the treaty level"), static_cast<int32>(Relation->Level), static_cast<int32>(EPaxCampaignRelation::Contact));
    TestEqual(TEXT("The accepted contact adds its acceptance delta"), Relation->Value, FMath::Min(FPaxCampaign::DiplomacyMaxValue, ValueBeforeAccept + FPaxCampaign::DiplomacyContactDelta));
    TestEqual(TEXT("The player accept is counted for the player"), Ai.GetDiplomacyUsage(0).Accepted, 1);
    TestEqual(TEXT("The rival treaty is counted for the rival"), Ai.GetDiplomacyUsage(1).Treaties, 1);
    bool bTradePending = false;
    for (int32 Tick = 0; Tick < 9000 && !bTradePending; ++Tick)
    {
        Ai.AdvanceTicks(1);
        const auto* Current = Ai.FindRelation(0, 1);
        bTradePending = Current && Current->PendingFromEmpireId == 1 && Current->PendingLevel == 2;
    }
    if (!TestTrue(TEXT("The rival offers trade after researching it"), bTradePending)) { return false; }
    TestTrue(TEXT("The trade research path was completed by the rival"), Ai.HasTech(1, 1055) && Ai.HasTech(1, 1156) && Ai.HasTech(1, 1157));
    TestTrue(TEXT("The rival gifts the relation up to the trade threshold"), Ai.GetDiplomacyUsage(1).Gifts >= 1);
    if (!TestTrue(TEXT("The player accepts the trade offer"), Ai.DoAbility(Ability(0, 1, 8013)).Ok())) { return false; }
    Relation = Ai.FindRelation(0, 1);
    TestEqual(TEXT("The accepted trade sets the trade level"), static_cast<int32>(Relation->Level), static_cast<int32>(EPaxCampaignRelation::Trade));
    TestEqual(TEXT("The rival counts two treaties"), Ai.GetDiplomacyUsage(1).Treaties, 2);
    TestEqual(TEXT("The rival never declares war after trade"), Ai.GetDiplomacyUsage(1).Wars, 0);

    // A clear influence surplus is traded for alloys through the resource trade command.
    // Any later treaty offer from the rival is accepted on the way so the rival stays free to act.
    RivalEmpire.Stock.Influence = 900; RivalEmpire.Stock.Alloys = 100;
    PlayerEmpire.Stock.Alloys = 500; PlayerEmpire.Stock.Influence = 100;
    for (int32 Tick = 0; Tick < 7000 && Ai.GetDiplomacyUsage(1).Deals < 1; ++Tick)
    {
        Ai.AdvanceTicks(1);
        const auto* Current = Ai.FindRelation(0, 1);
        if (Current && Current->PendingFromEmpireId == 1) { Ai.DoAbility(Ability(0, 1, 8013)); }
    }
    TestTrue(TEXT("The rival uses the resource trade for an influence surplus"), Ai.GetDiplomacyUsage(1).Deals >= 1);
    TestTrue(TEXT("The resource trade moves influence to the partner"), PlayerEmpire.Stock.Influence > 100);
    TestEqual(TEXT("The rival still never declares war"), Ai.GetDiplomacyUsage(1).Wars, 0);

    // A campaign with AI diplomacy and the goal research path survives a roundtrip in format 20.
    const auto SavedBytes = Ai.Serialize();
    if (!TestTrue(TEXT("Campaign after AI diplomacy serializes"), SavedBytes.size() > 28)) { return false; }
    int32 FormatVersion = 0;
    FMemory::Memcpy(&FormatVersion, SavedBytes.data() + 8, sizeof(FormatVersion));
    TestEqual(TEXT("AI diplomacy writes relation format 20"), FormatVersion, FPaxCampaign::DiplomacyFormatVersion);
    FPaxCampaign Reloaded;
    const auto Loaded = FPaxCampaign::Deserialize(SavedBytes, Reloaded);
    if (!TestTrue(TEXT("Campaign after AI diplomacy loads"), Loaded.Ok())) { return false; }
    TestEqual(TEXT("Reload keeps the campaign goal"), Reloaded.GetState().Setup.CampaignGoal, 2);
    TestEqual(TEXT("Reload keeps the relation level"), static_cast<int32>(Reloaded.FindRelation(0, 1)->Level), static_cast<int32>(Ai.FindRelation(0, 1)->Level));
    TestEqual(TEXT("Reload keeps the relation value"), Reloaded.FindRelation(0, 1)->Value, Ai.FindRelation(0, 1)->Value);
    TestEqual(TEXT("Reload keeps the research goal version"), Reloaded.GetState().Setup.ResearchGoalVersion, AiState.Setup.ResearchGoalVersion);
    TestEqual(TEXT("Reload keeps the rival research goal"), Reloaded.FindEmpire(1)->ResearchGoalTechId, RivalEmpire.ResearchGoalTechId);
    TestTrue(TEXT("Reload keeps the rival research goal queue"), Reloaded.FindEmpire(1)->ResearchGoalQueue == RivalEmpire.ResearchGoalQueue);
    TestEqual(TEXT("Reload hash matches after AI diplomacy"), Reloaded.StateHash(), Ai.StateHash());

    // Free play: the rival never uses diplomacy and never runs goal research.
    FPaxCampaign FreeAi;
    if (!TestTrue(TEXT("Free AI campaign starts"), FreeAi.NewGame(GoalRulesSetup(0, 0)).Ok())) { return false; }
    FreeAi.AdvanceTicks(650);
    TestEqual(TEXT("Free play keeps the rival from diplomacy"), FreeAi.GetDiplomacyUsage(1).Actions, 0);
    TestEqual(TEXT("Free play keeps the relation untouched"), FreeAi.FindRelation(0, 1)->Value, 20);
    const auto& FreeRival = *FreeAi.FindEmpire(1);
    TestTrue(TEXT("Free play starts no goal research"),
        FreeAi.GetState().Setup.ResearchGoalVersion == 0 && FreeRival.ResearchGoalTechId == 0 && FreeRival.ResearchGoalQueue.empty());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignRivalGoalDifficultyTest, "Pax.Campaign.Rules.RivalGoalDifficulty",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCampaignRivalGoalDifficultyTest::RunTest(const FString&)
{
    // Difficulty helpers: cadence, tempo and gift interval.
    for (int32 Index = 0; Index < 3; ++Index)
    {
        TestEqual(TEXT("Goal tempo by difficulty"), FPaxCampaign::AiGoalTempoPercentFor(Index), Index == 0 ? 80 : Index == 2 ? 120 : 100);
        TestEqual(TEXT("Gift interval by difficulty"), FPaxCampaign::AiGoalGiftIntervalFor(Index), Index == 0 ? 1200 : Index == 2 ? 240 : 600);
    }
    TestTrue(TEXT("Gift decisions fit the AI rhythm"), FPaxCampaign::IsAiDecisionTick(1200, 1200) && !FPaxCampaign::IsAiDecisionTick(1250, 1200)
        && FPaxCampaign::IsAiDecisionTick(500, 240) && FPaxCampaign::IsAiDecisionTick(600, 600));

    // The goal rival starts goal buildings exactly at its difficulty cadence (90/60/45 s).
    // The Forschungszentrum technology makes a goal building available from tick 0.
    int32 FirstTicks[3] = {-1, -1, -1};
    for (int32 Difficulty = 0; Difficulty <= 2; ++Difficulty)
    {
        FPaxCampaign Game;
        if (!TestTrue(TEXT("Research campaign starts"), Game.NewGame(GoalRulesSetup(2, Difficulty)).Ok())) { return false; }
        const_cast<FPaxCampaignEmpire&>(*Game.FindEmpire(1)).CompletedTechIds.push_back(1051);
        for (int32 Tick = 1; Tick <= 1200 && FirstTicks[Difficulty] < 0; ++Tick)
        {
            Game.AdvanceTicks(1);
            for (const auto& Job : Game.GetState().Jobs)
            {
                if (Job.OwnerEmpireId != 1 || Job.Kind != EPaxCampaignJobKind::Building) { continue; }
                const auto* Definition = FPaxResearchCatalog::Building(Job.DefinitionId);
                if (Definition && (Definition->Key.find("labor") != std::string::npos || Definition->Key.find("mine") != std::string::npos || Definition->Key.find("kraft") != std::string::npos))
                { FirstTicks[Difficulty] = Tick; break; }
            }
        }
        TestEqual(TEXT("The first goal building starts at the difficulty cadence tick"), FirstTicks[Difficulty], FPaxCampaign::AiGoalInvestmentIntervalFor(Difficulty));
    }
    TestTrue(TEXT("Higher difficulty invests earlier"), FirstTicks[2] < FirstTicks[1] && FirstTicks[1] < FirstTicks[0]);

    // Research tempo and income follow the difficulty; the player empire and Free play stay at 100 %.
    int64 RivalRates[3] = {0, 0, 0}, PlayerRates[3] = {0, 0, 0}, FreeRates[3] = {0, 0, 0};
    int64 RivalIncome[3] = {0, 0, 0}, PlayerIncome[3] = {0, 0, 0};
    const auto StockSum = [](const FPaxCampaignEmpire* Empire)
    {
        return static_cast<int64>(Empire->Stock.Energy) + Empire->Stock.Alloys + Empire->Stock.Influence;
    };
    for (int32 Difficulty = 0; Difficulty <= 2; ++Difficulty)
    {
        FPaxCampaign Research;
        if (!TestTrue(TEXT("Research campaign starts"), Research.NewGame(GoalRulesSetup(2, Difficulty)).Ok())) { return false; }
        RivalRates[Difficulty] = Research.GetResearchRateFPPerMinute(1);
        PlayerRates[Difficulty] = Research.GetResearchRateFPPerMinute(0);
        FPaxCampaign FreeGame;
        if (!TestTrue(TEXT("Free campaign starts"), FreeGame.NewGame(GoalRulesSetup(0, Difficulty)).Ok())) { return false; }
        FreeRates[Difficulty] = FreeGame.GetResearchRateFPPerMinute(1);
        FPaxCampaign Economy;
        if (!TestTrue(TEXT("Economy campaign starts"), Economy.NewGame(GoalRulesSetup(3, Difficulty)).Ok())) { return false; }
        if (!TestTrue(TEXT("Rival AI pauses for the income measurement"), Economy.SetEmpireAI(1, false).Ok())) { return false; }
        const int64 RivalStart = StockSum(Economy.FindEmpire(1)), PlayerStart = StockSum(Economy.FindEmpire(0));
        Economy.AdvanceTicks(600);
        RivalIncome[Difficulty] = StockSum(Economy.FindEmpire(1)) - RivalStart;
        PlayerIncome[Difficulty] = StockSum(Economy.FindEmpire(0)) - PlayerStart;
    }
    TestTrue(TEXT("Rival research tempo is 80/100/120 percent"), RivalRates[0] * 100 == RivalRates[1] * 80 && RivalRates[2] * 100 == RivalRates[1] * 120);
    TestTrue(TEXT("The player empire keeps its research rate"), PlayerRates[0] == PlayerRates[1] && PlayerRates[1] == PlayerRates[2]);
    TestTrue(TEXT("Free play keeps the rival research rate"), FreeRates[0] == FreeRates[1] && FreeRates[1] == FreeRates[2] && FreeRates[1] == RivalRates[1]);
    TestTrue(TEXT("The player income is not scaled by the rival difficulty"), PlayerIncome[0] == PlayerIncome[1] && PlayerIncome[1] == PlayerIncome[2]);
    TestTrue(TEXT("Rival income grows with difficulty"), RivalIncome[2] > RivalIncome[1] && RivalIncome[1] > RivalIncome[0]);
    TestTrue(TEXT("Rival income follows the 80/100/120 percent tempo"), RivalIncome[0] * 100 >= RivalIncome[1] * 75 && RivalIncome[0] * 100 <= RivalIncome[1] * 85
        && RivalIncome[2] * 100 >= RivalIncome[1] * 110 && RivalIncome[2] * 100 <= RivalIncome[1] * 125);

    // System choice: a goal colony ship in an owned system picks a new system before the
    // second planet in its own system and falls back to that planet when no new system is reachable.
    {
        FPaxCampaign Game;
        if (!TestTrue(TEXT("Supremacy campaign starts"), Game.NewGame(GoalRulesSetup(1, 1)).Ok())) { return false; }
        const auto& StartState = Game.GetState();
        int32 ArkId = 0, ArkSystem = 0;
        for (const auto& Ship : StartState.Ships)
        {
            if (Ship.OwnerEmpireId != 1 || Ship.Hull <= 0) { continue; }
            const auto* Design = Game.FindDesign(Ship.DesignId, Ship.DesignRevision);
            const auto* Hull = Design ? FPaxCampaignCatalog::Hull(Design->HullId) : nullptr;
            if (Design && (Design->HullId == 1 || (Hull && (Hull->Key == "sh_kolonie" || Hull->Key == "sh_org_samenkapsel" || Hull->Key == "sh_kri_garten"))))
            { ArkId = Ship.Id; ArkSystem = Ship.SystemId; break; }
        }
        if (!TestTrue(TEXT("The rival starts with a colony ship in its home system"), ArkId != 0 && ArkSystem != 0)) { return false; }
        const auto SystemOwnedByRival = [&](int32 SystemId)
        {
            for (const auto& Planet : StartState.Planets)
                if (Planet.OwnerEmpireId == 1 && !Planet.bDestroyed && Planet.SystemId == SystemId) { return true; }
            return false;
        };
        const int64 ColonyClass = Game.GetEffectiveStat(1, "kolonieKlasse", -1);
        int32 OwnSecondPlanet = 0, ForeignPlanet = 0;
        for (const auto& Planet : StartState.Planets)
        {
            if (Planet.OwnerEmpireId >= 0 || Planet.bDestroyed) { continue; }
            if (Game.GetColonyClassRequirement(Planet.Id) > ColonyClass) { continue; }
            if (Planet.SystemId == ArkSystem) { if (!OwnSecondPlanet) { OwnSecondPlanet = Planet.Id; } }
            else if (!SystemOwnedByRival(Planet.SystemId) && Game.IsColonizationFrontier(1, Planet.SystemId)
                && Game.CanMove(1, ArkId, Planet.SystemId)) { if (!ForeignPlanet) { ForeignPlanet = Planet.Id; } }
        }
        if (!TestTrue(TEXT("The map offers a second own planet and a reachable new system"), OwnSecondPlanet != 0 && ForeignPlanet != 0)) { return false; }
        TestTrue(TEXT("The second planet in the own system is colonizable right now"), Game.CanColonize(1, OwnSecondPlanet, ArkId).Ok());
        const int32 Chosen = Game.ChooseGoalColonyTarget(1, ArkId);
        TestEqual(TEXT("The goal colony ship targets the new system first"), Chosen, ForeignPlanet);
        TestTrue(TEXT("The chosen planet is in an unowned system"), Chosen != OwnSecondPlanet && Game.FindPlanet(Chosen) && !SystemOwnedByRival(Game.FindPlanet(Chosen)->SystemId));

        // Fallback: no reachable new system, so the AI colonizes the second planet in its own system.
        FPaxCampaign Fallback;
        if (!TestTrue(TEXT("Fallback campaign starts"), Fallback.NewGame(GoalRulesSetup(1, 1)).Ok())) { return false; }
        auto& FallbackState = const_cast<FPaxCampaignState&>(Fallback.GetState());
        for (auto& Planet : FallbackState.Planets)
            if (Planet.OwnerEmpireId < 0 && Planet.SystemId != ArkSystem) { Planet.OwnerEmpireId = 0; }
        TestEqual(TEXT("Without a reachable new system the rule declines"), Fallback.ChooseGoalColonyTarget(1, ArkId), 0);
        Fallback.AdvanceTicks(50);
        TestEqual(TEXT("The AI then colonizes the second planet in its own system"), Fallback.FindPlanet(OwnSecondPlanet)->OwnerEmpireId, 1);
        TestEqual(TEXT("The colony ship is consumed by the own-system colony"), Fallback.FindShip(ArkId)->Hull, 0);

        // Live rule: on its first AI tick the idle ark navigates to the new system instead.
        FPaxCampaign Live;
        if (!TestTrue(TEXT("Live campaign starts"), Live.NewGame(GoalRulesSetup(1, 1)).Ok())) { return false; }
        Live.AdvanceTicks(50);
        const auto* LiveArk = Live.FindShip(ArkId);
        const auto* ChosenPlanet = Live.FindPlanet(ForeignPlanet);
        TestTrue(TEXT("The AI navigates the ark to the new system"), LiveArk && LiveArk->TransitTicks > 0 && LiveArk->DestinationSystemId == ChosenPlanet->SystemId);
        TestEqual(TEXT("The own second planet stays uncolonized"), Live.FindPlanet(OwnSecondPlanet)->OwnerEmpireId, -1);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignRivalGoalUiTest, "Pax.Campaign.UI.RivalGoalPresentation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCampaignRivalGoalUiTest::RunTest(const FString&)
{
    TStrongObjectPtr<UPaxUiTestSettings> Settings(NewObject<UPaxUiTestSettings>());
    Settings->SetToDefaults();
    Settings->IsolatedFile = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"),
        FGuid::NewGuid().ToString() + TEXT("-RivalGoalPresentation.ini"));
    UPaxGameUserSettings* Previous = GEngine ? Cast<UPaxGameUserSettings>(GEngine->GameUserSettings) : nullptr;
    if (GEngine) { GEngine->GameUserSettings = Settings.Get(); }
    ON_SCOPE_EXIT
    {
        if (GEngine) { GEngine->GameUserSettings = Previous; }
        IFileManager::Get().Delete(*Settings->IsolatedFile, false, true);
    };
    UPaxGameUserSettings* Prefs = UPaxGameUserSettings::GetPaxSettings();
    if (!TestTrue(TEXT("Isolated settings are active"), Prefs == Settings.Get())) { return false; }

    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(), UPaxAppShellWidget::StaticClass()));
    if (!TestNotNull(TEXT("The campaign shell exists"), Shell.Get())) { return false; }
    Shell->BindCampaign(Session.Get());
    Shell->ShowScreen(EPaxAppScreen::NewGame);

    // New Game names the actual goal strength of each difficulty: building cadence, tempo and gift cadence.
    // The building cadence only applies to research and economy goals; supremacy always builds every 60 s.
    const TCHAR* const HintCadence[3] = {TEXT("nur bei Forschungs- oder Wirtschaftsziel alle 90 s (bei Vorherrschaft alle 60 s)"), TEXT("Forschungs- und Wirtschaftsgebäude alle 60 s"), TEXT("nur bei Forschungs- oder Wirtschaftsziel alle 45 s (bei Vorherrschaft alle 60 s)")};
    const TCHAR* const HintTempo[3] = {TEXT("Wirtschaft und Forschung 20 % langsamer"), TEXT("Wirtschaft und Forschung mit normalem Tempo"), TEXT("Wirtschaft und Forschung 20 % schneller")};
    const TCHAR* const HintGifts[3] = {TEXT("Geschenke höchstens alle 120 s"), TEXT("Geschenke höchstens alle 60 s"), TEXT("Geschenke höchstens alle 24 s")};
    for (int32 Index = 0; Index < 3; ++Index)
    {
        auto* Choice = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(FName(*FString::Printf(TEXT("SetupDifficulty%d"), Index))));
        if (!TestNotNull(TEXT("Difficulty choice exists"), Choice)) { return false; }
        Choice->OnClicked.Broadcast();
        auto* Summary = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("SetupDifficultySummary")));
        const FString Hint = Summary ? Summary->GetText().ToString() : FString();
        TestTrue(TEXT("Difficulty hint names the goal investment cadence"), Hint.Contains(HintCadence[Index]));
        TestTrue(TEXT("Difficulty hint names the goal tempo"), Hint.Contains(HintTempo[Index]));
        TestTrue(TEXT("Difficulty hint names the gift cadence"), Hint.Contains(HintGifts[Index]));
    }
    TestTrue(TEXT("The officer hint keeps the buildings at 60 s for every goal"),
        FPaxLocalization::Translate(FString(TEXT("Die KI balanciert Ausbau und Angriff: Sie späht ab 150 s, greift mit einem Schiff Überzahl an und baut ein Kriegsschiff mehr als der Gegner. Bei aktivem Partieziel: Wirtschaft und Forschung mit normalem Tempo, Geschenke höchstens alle 60 s, Forschungs- und Wirtschaftsgebäude alle 60 s.")), 1)
            .Contains(TEXT("research and economy buildings every 60 s")));
    TestTrue(TEXT("The recruit hint translates its tempo, gift cadence and goal-limited building cadence"),
        FPaxLocalization::Translate(FString(TEXT("Die KI bleibt defensiv: Sie späht ab 300 s, greift nur bei zwei Schiffen Überzahl an und baut höchstens so viele Kriegsschiffe wie der Gegner. Bei aktivem Partieziel: Wirtschaft und Forschung 20 % langsamer, Geschenke höchstens alle 120 s, Forschungs- und Wirtschaftsgebäude nur bei Forschungs- oder Wirtschaftsziel alle 90 s (bei Vorherrschaft alle 60 s).")), 1)
            .Contains(TEXT("20 % slower")) && FPaxLocalization::Translate(FString(TEXT("Die KI bleibt defensiv: Sie späht ab 300 s, greift nur bei zwei Schiffen Überzahl an und baut höchstens so viele Kriegsschiffe wie der Gegner. Bei aktivem Partieziel: Wirtschaft und Forschung 20 % langsamer, Geschenke höchstens alle 120 s, Forschungs- und Wirtschaftsgebäude nur bei Forschungs- oder Wirtschaftsziel alle 90 s (bei Vorherrschaft alle 60 s).")), 1)
            .Contains(TEXT("only for a research or economy goal every 90 s (for supremacy every 60 s)")));

    // Research campaign on recruit: the empire screen shows the rival goal line.
    if (!TestTrue(TEXT("Research campaign starts"), Session->NewCampaign(GoalRulesSetup(2, 0)))) { return false; }
    Session->SetAutoPauseMaskForTesting(0);
    Shell->ShowScreen(EPaxAppScreen::Empire);
    Shell->Refresh();
    auto* GoalLine = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CampaignGoalSummary")));
    auto* RivalLine = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CampaignGoalRivalSummary")));
    if (!TestNotNull(TEXT("The empire screen shows the player goal line"), GoalLine)
        || !TestNotNull(TEXT("The empire screen shows the rival goal line"), RivalLine)) { return false; }
    const FString RivalName = UTF8_TO_TCHAR(Session->GetCampaign()->FindEmpire(1)->Race.Name.c_str());
    TestTrue(TEXT("The player goal line starts with the owner headline"), GoalLine->GetText().ToString().StartsWith(TEXT("Partieziel · Forschung:")));
    TestTrue(TEXT("The rival goal line names the opponent goal and progress"),
        RivalLine->GetText().ToString().Contains(TEXT("Gegnerisches Partieziel · Forschung:"))
        && RivalLine->GetText().ToString().Contains(TEXT("/48 Technologien"))
        && RivalLine->GetText().ToString().Contains(RivalName));

    // The goal strip tooltip carries the rival progress as well.
    Shell->ShowScreen(EPaxAppScreen::Galaxy);
    Shell->Refresh();
    auto* Strip = Cast<USizeBox>(Shell->WidgetTree->FindWidget(TEXT("CampaignGoalStrip")));
    auto* StripTitle = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CampaignGoalStripTitle")));
    auto* StripRival = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CampaignGoalStripRival")));
    if (!TestNotNull(TEXT("The goal strip exists"), Strip) || !TestNotNull(TEXT("The goal strip title exists"), StripTitle)
        || !TestNotNull(TEXT("The rival goal strip line exists"), StripRival)) { return false; }
    TestTrue(TEXT("The goal strip tooltip names the rival goal"),
        Strip->GetToolTipText().ToString().Contains(TEXT("Gegnerisches Partieziel · Forschung:"))
        && Strip->GetToolTipText().ToString().Contains(RivalName));

    auto& Rival = const_cast<FPaxCampaignEmpire&>(*Session->GetCampaign()->FindEmpire(1));
    bool bEnoughTechs = false;
    const TArray<int32> Techs = DistinctTechIds(48, bEnoughTechs);
    if (!TestTrue(TEXT("Catalog holds 48 technologies"), bEnoughTechs)) { return false; }
    const auto BriefingRivalWarning = [&Session](PaxBriefing::FPaxBriefingItem& Out)
    {
        const TArray<PaxBriefing::FPaxBriefingItem> Items = PaxBriefing::BuildBriefing(*Session->GetCampaign(), 0, 8);
        const PaxBriefing::FPaxBriefingItem* Found = Items.FindByPredicate([](const PaxBriefing::FPaxBriefingItem& Item)
        { return Item.Kind == PaxBriefing::EPaxBriefingKind::CampaignGoalRivalWarning; });
        if (Found) { Out = *Found; }
        return Found != nullptr;
    };

    // The strip shows both sides on every campaign screen; the rival gets its own 75 % and 90 % warnings.
    TestTrue(TEXT("The rival strip line names the rival and its progress"),
        StripRival->GetText().ToString().Contains(TEXT("Rivale")) && StripRival->GetText().ToString().Contains(RivalName)
        && StripRival->GetText().ToString().Contains(TEXT("/48 Technologien")));
    TestTrue(TEXT("An early rival keeps the neutral colour"), LabelColor(StripRival).Equals(FPaxUiTheme::Secondary(), 0.01f));
    Rival.CompletedTechIds.assign(Techs.GetData(), Techs.GetData() + 35);
    Shell->Refresh();
    TestFalse(TEXT("A rival below 75 percent has no warning"), StripRival->GetText().ToString().Contains(TEXT("Fast erreicht")));
    PaxBriefing::FPaxBriefingItem RivalBriefing;
    TestFalse(TEXT("A rival below 75 percent creates no briefing warning"), BriefingRivalWarning(RivalBriefing));
    Rival.CompletedTechIds.assign(Techs.GetData(), Techs.GetData() + 36); // 36 of 48 = 75 %
    Shell->Refresh();
    TestTrue(TEXT("The rival at 75 percent shows progress and the first warning"),
        StripRival->GetText().ToString().Contains(TEXT("36/48 Technologien")) && StripRival->GetText().ToString().Contains(TEXT("Fast erreicht")));
    TestTrue(TEXT("The first rival warning is amber"), LabelColor(StripRival).Equals(FPaxUiTheme::Amber(), 0.01f));
    if (BriefingRivalWarning(RivalBriefing))
    {
        TestTrue(TEXT("The 75 percent rival warning enters the briefing as a warning"),
            RivalBriefing.Severity == PaxBriefing::EPaxBriefingSeverity::Warning && RivalBriefing.Target == PaxBriefing::EPaxBriefingTarget::Empire
            && RivalBriefing.Title.Contains(TEXT("Fast erreicht")) && RivalBriefing.Detail.Contains(RivalName)
            && RivalBriefing.Detail.Contains(TEXT("Forschung")) && RivalBriefing.Detail.Contains(TEXT("36/48 Technologien"))
            && RivalBriefing.Detail.Contains(TEXT("100 %")) && RivalBriefing.ActionLabel == TEXT("Reich öffnen"));
    }
    else { AddError(TEXT("The 75 percent rival warning is listed in the briefing")); return false; }
    Rival.CompletedTechIds.assign(Techs.GetData(), Techs.GetData() + 43); // 43 of 48 = 89.6 %
    Shell->Refresh();
    TestFalse(TEXT("A rival at 43 of 48 stays below the second warning"),
        StripRival->GetText().ToString().Contains(TEXT("Kurz vor dem Ziel")));
    Rival.CompletedTechIds.assign(Techs.GetData(), Techs.GetData() + 44); // 44 of 48 = 91.7 %
    Shell->Refresh();
    TestTrue(TEXT("The rival at 90 percent shows the second warning"),
        StripRival->GetText().ToString().Contains(TEXT("44/48 Technologien")) && StripRival->GetText().ToString().Contains(TEXT("Kurz vor dem Ziel")));
    TestTrue(TEXT("The second rival warning is coral"), LabelColor(StripRival).Equals(FPaxUiTheme::Coral(), 0.01f));
    if (BriefingRivalWarning(RivalBriefing))
    {
        TestTrue(TEXT("The 90 percent rival warning enters the briefing as critical"),
            RivalBriefing.Severity == PaxBriefing::EPaxBriefingSeverity::Critical && RivalBriefing.Title.Contains(TEXT("Kurz vor dem Ziel"))
            && RivalBriefing.Detail.Contains(TEXT("44/48 Technologien")));
    }
    else { AddError(TEXT("The 90 percent rival warning is listed in the briefing")); return false; }
    for (const EPaxAppScreen Screen : {EPaxAppScreen::Galaxy, EPaxAppScreen::Planet, EPaxAppScreen::Research,
        EPaxAppScreen::Shipyard, EPaxAppScreen::Fleet, EPaxAppScreen::Battle, EPaxAppScreen::Empire})
    {
        Shell->ShowScreen(Screen);
        Shell->Refresh();
        TestEqual(TEXT("The goal strip stays visible on every campaign screen"), static_cast<int32>(Strip->GetVisibility()), static_cast<int32>(ESlateVisibility::Visible));
        TestTrue(TEXT("The rival warning stays visible on every campaign screen"),
            StripRival->GetText().ToString().Contains(TEXT("Rivale")) && StripRival->GetText().ToString().Contains(TEXT("44/48 Technologien"))
            && StripRival->GetText().ToString().Contains(TEXT("Kurz vor dem Ziel")));
        TestTrue(TEXT("The rival warning keeps its coral colour on every campaign screen"),
            LabelColor(StripRival).Equals(FPaxUiTheme::Coral(), 0.01f));
        TestTrue(TEXT("The rival line is shown and not collapsed"),
            StripRival->GetVisibility() == ESlateVisibility::HitTestInvisible || StripRival->GetVisibility() == ESlateVisibility::Visible);
    }
    TestTrue(TEXT("The player's own strip keeps its own goal"), StripTitle->GetText().ToString().Contains(TEXT("Forschung")));

    // A rival goal victory shows defeat with the rival's reached progress.
    Rival.CompletedTechIds.assign(Techs.GetData(), Techs.GetData() + 48);
    Session->AdvanceForTesting(0.15);
    Shell->Refresh();
    TestTrue(TEXT("The rival research goal ends the campaign"), Session->HasEnded());
    TestEqual(TEXT("The outcome is a defeat for the player"), static_cast<int32>(Session->GetOutcome()), static_cast<int32>(EPaxCampaignOutcome::Defeat));
    TestEqual(TEXT("The outcome reason is the campaign goal"), static_cast<int32>(Session->GetCampaign()->GetOutcomeReason(0)), static_cast<int32>(EPaxCampaignOutcomeReason::Goal));
    auto* OutcomeBackdrop = Shell->GetWidgetFromName(TEXT("CampaignOutcome"));
    auto* OutcomeTitle = Cast<UTextBlock>(Shell->GetWidgetFromName(TEXT("CampaignOutcomeTitle")));
    auto* OutcomeSummary = Cast<UTextBlock>(Shell->GetWidgetFromName(TEXT("CampaignOutcomeSummary")));
    if (!TestNotNull(TEXT("Outcome backdrop exists"), OutcomeBackdrop) || !TestNotNull(TEXT("Outcome title exists"), OutcomeTitle)
        || !TestNotNull(TEXT("Outcome summary exists"), OutcomeSummary)) { return false; }
    TestTrue(TEXT("Outcome overlay opens for the goal defeat"), OutcomeBackdrop->IsVisible());
    TestEqual(TEXT("Outcome title is defeat"), OutcomeTitle->GetText().ToString(), FString(TEXT("Niederlage")));
    TestTrue(TEXT("The defeat verdict names the rival's reached goal and progress"),
        OutcomeSummary->GetText().ToString().Contains(TEXT("Urteil: Niederlage. Das gegnerische Reich hat sein Partieziel erreicht: Forschung (48/48 Technologien).")));

    // From the rival side the same state shows victory with the winner's reached progress.
    Session->SetLocalEmpireId(1);
    Shell->Refresh();
    TestEqual(TEXT("The winning side sees the victory title"), OutcomeTitle->GetText().ToString(), FString(TEXT("Sieg")));
    TestTrue(TEXT("The victory verdict names the winner's reached progress"),
        OutcomeSummary->GetText().ToString().Contains(TEXT("Urteil: Sieg. Partieziel erreicht: Forschung (48/48 Technologien).")));

    // A fresh research campaign viewed from the rival side swaps own and rival goal lines.
    if (!TestTrue(TEXT("Second research campaign starts"), Session->NewCampaign(GoalRulesSetup(2, 0)))) { return false; }
    Session->SetAutoPauseMaskForTesting(0);
    Session->SetLocalEmpireId(1);
    Shell->ShowScreen(EPaxAppScreen::Empire);
    Shell->Refresh();
    auto* ViewedGoal = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CampaignGoalSummary")));
    auto* ViewedRival = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CampaignGoalRivalSummary")));
    const FString PlayerZeroName = UTF8_TO_TCHAR(Session->GetCampaign()->FindEmpire(0)->Race.Name.c_str());
    TestTrue(TEXT("The viewed empire's own goal line starts with its headline"), ViewedGoal && ViewedGoal->GetText().ToString().StartsWith(TEXT("Partieziel · Forschung:")));
    TestTrue(TEXT("The rival line names the other empire"),
        ViewedRival && ViewedRival->GetText().ToString().Contains(TEXT("Gegnerisches Partieziel · Forschung:"))
        && ViewedRival->GetText().ToString().Contains(PlayerZeroName));
    Session->SetLocalEmpireId(0);

    // Free play: clearly endless, no rival goal line and no strip.
    if (!TestTrue(TEXT("Free campaign starts"), Session->NewCampaign(GoalRulesSetup(0, 1)))) { return false; }
    Shell->ShowScreen(EPaxAppScreen::Empire);
    Shell->Refresh();
    auto* FreeGoalLine = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CampaignGoalSummary")));
    TestTrue(TEXT("Free play keeps the player goal line and marks the endless game"),
        FreeGoalLine && FreeGoalLine->GetText().ToString().Contains(TEXT("Endlosspiel")));
    TestNull(TEXT("Free play shows no rival goal line"), Shell->WidgetTree->FindWidget(TEXT("CampaignGoalRivalSummary")));
    Shell->ShowScreen(EPaxAppScreen::Galaxy);
    Shell->Refresh();
    auto* FreeStrip = Cast<USizeBox>(Shell->WidgetTree->FindWidget(TEXT("CampaignGoalStrip")));
    TestEqual(TEXT("Free play hides the goal strip on the galaxy screen"),
        FreeStrip ? static_cast<int32>(FreeStrip->GetVisibility()) : -1, static_cast<int32>(ESlateVisibility::Collapsed));
    TestFalse(TEXT("Free play creates no rival goal briefing warning"), BriefingRivalWarning(RivalBriefing));
    return true;
}

/**
 * The goal strip with its rival line must fit every campaign screen at the smallest
 * supported viewport and largest text size, in German and English, without clipping
 * or covering the workspace pages or the footer.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignGoalStripLayoutTest, "Pax.Campaign.UI.GoalStripLayout",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCampaignGoalStripLayoutTest::RunTest(const FString&)
{
    if (!GEngine || !FSlateApplication::IsInitialized()) { return false; }
    TStrongObjectPtr<UPaxUiTestSettings> Settings(NewObject<UPaxUiTestSettings>());
    Settings->SetToDefaults();
    Settings->IsolatedFile = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"),
        FGuid::NewGuid().ToString() + TEXT("-GoalStripLayout.ini"));
    UPaxGameUserSettings* Previous = Cast<UPaxGameUserSettings>(GEngine->GameUserSettings);
    GEngine->GameUserSettings = Settings.Get();
    ON_SCOPE_EXIT
    {
        GEngine->GameUserSettings = Previous;
        IFileManager::Get().Delete(*Settings->IsolatedFile, false, true);
    };

    bool bEnoughTechs = false;
    const TArray<int32> Techs = DistinctTechIds(48, bEnoughTechs);
    if (!TestTrue(TEXT("Research catalog holds 48 technologies"), bEnoughTechs)) { return false; }
    const EPaxAppScreen Screens[] = { EPaxAppScreen::Galaxy, EPaxAppScreen::Planet, EPaxAppScreen::Research,
        EPaxAppScreen::Shipyard, EPaxAppScreen::Fleet, EPaxAppScreen::Battle, EPaxAppScreen::Empire };
    const FIntPoint Sizes[] = { FIntPoint(960, 540), FIntPoint(1280, 720) };
    int32 Checks = 0;
    for (int32 Language = 0; Language <= 1; ++Language)
    for (const int32 ScaleIndex : {0, 2})
    for (const FIntPoint Pixels : Sizes)
    {
        Settings->SetLanguage(Language);
        Settings->SetTextScaleIndex(ScaleIndex);
        const float Dpi = GetDefault<UUserInterfaceSettings>()->GetDPIScaleBasedOnSize(Pixels);
        const FGeometry RootGeometry = FGeometry::MakeRoot(FVector2D(Pixels.X, Pixels.Y) / Dpi, FSlateLayoutTransform(Dpi));
        const FBox2D Viewport(FVector2D::ZeroVector, FVector2D(Pixels));
        const FString Lang = Language == 0 ? TEXT("DE") : TEXT("EN");

        TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
        TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
        TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(), UPaxAppShellWidget::StaticClass()));
        if (!TestNotNull(TEXT("Goal strip layout shell"), Shell.Get())) { return false; }
        Shell->BindCampaign(Session.Get());
        Shell->SkipStudioIntro();
        if (!TestTrue(*Session->GetLastError(), Session->NewCampaign(GoalRulesSetup(2, 0)))) { return false; }
        Session->SetAutoPauseMaskForTesting(0);
        Session->SetEmpireAIForTesting(1, false);
        Session->SetUserPaused(true);
        auto* Rival = const_cast<FPaxCampaignEmpire*>(Session->GetCampaign()->FindEmpire(1));
        if (!TestNotNull(TEXT("Rival empire exists"), Rival)) { return false; }
        Rival->CompletedTechIds.assign(Techs.GetData(), Techs.GetData() + 44);
        const FPaxCampaignGoalProgress RivalProgress = FPaxCampaignGoalTracker::Current(*Session->GetCampaign(), Rival->Id);
        const FString ExpectedSummary = FPaxCampaignGoalTracker::SummaryText(RivalProgress);
        const FString ExpectedWarning = FPaxLocalization::Translate(FString(TEXT("Kurz vor dem Ziel")));
        TestEqual(TEXT("Rival progress fixture is at 44 of 48 technologies"), RivalProgress.Current, 44);
        TestEqual(TEXT("Rival warning fixture is at level 2"), FPaxCampaignGoalTracker::WarningLevel(RivalProgress), 2);
        const TSharedRef<SWidget> SlateRoot = Shell->TakeWidget();

        for (const EPaxAppScreen Screen : Screens)
        {
            Shell->ShowScreen(Screen);
            Shell->NativeTick(RootGeometry, .6f);
            SlateRoot->SlatePrepass(Dpi);
            ++Checks;
            const FString Context = FString::Printf(TEXT("%s %dx%d %s scale%d"),
                *StaticEnum<EPaxAppScreen>()->GetNameStringByValue(static_cast<int64>(Screen)), Pixels.X, Pixels.Y, *Lang, ScaleIndex);
            const auto Fail = [&](const FString& What) { AddError(FString::Printf(TEXT("%s: %s"), *Context, *What)); };
            auto* Strip = Cast<USizeBox>(Shell->WidgetTree->FindWidget(TEXT("CampaignGoalStrip")));
            auto* RivalLine = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CampaignGoalStripRival")));
            if (!Strip || !RivalLine) { Fail(TEXT("goal strip or rival line is missing")); continue; }
            if (!Strip->IsVisible() || !RivalLine->IsVisible()) { Fail(TEXT("goal strip or rival line is hidden")); continue; }
            const FString RivalText = RivalLine->GetText().ToString();
            if (!RivalText.Contains(ExpectedSummary) || !RivalText.Contains(ExpectedWarning))
            { Fail(FString::Printf(TEXT("rival line lacks progress or warning: '%s'"), *RivalText)); }
            FBox2D StripRect, RivalRect, PagesRect, FooterRect;
            if (!GoalStripBounds(SlateRoot, RootGeometry, Strip, StripRect)) { Fail(TEXT("goal strip is not arranged")); continue; }
            if (!GoalStripBounds(SlateRoot, RootGeometry, RivalLine, RivalRect)) { Fail(TEXT("rival line is not arranged")); continue; }
            if (RivalLine->GetCachedWidget().IsValid())
            {
                const FVector2D Desired = RivalLine->GetCachedWidget()->GetDesiredSize();
                const FVector2D Local = RivalRect.GetSize() / Dpi;
                if (Desired.X > Local.X + 1.5 || Desired.Y > Local.Y + 1.5)
                { Fail(FString::Printf(TEXT("rival line is clipped (desired %.1fx%.1f in %.1fx%.1f)"), Desired.X, Desired.Y, Local.X, Local.Y)); }
            }
            if (!Viewport.IsInside(StripRect))
            { Fail(FString::Printf(TEXT("goal strip leaves the viewport (%.1f,%.1f)-(%.1f,%.1f)"), StripRect.Min.X, StripRect.Min.Y, StripRect.Max.X, StripRect.Max.Y)); }
            if (RivalRect.Min.X < StripRect.Min.X - 1. || RivalRect.Max.X > StripRect.Max.X + 1.
                || RivalRect.Min.Y < StripRect.Min.Y - 1. || RivalRect.Max.Y > StripRect.Max.Y + 1.)
            { Fail(TEXT("rival line leaves the goal strip")); }
            if (GoalStripBounds(SlateRoot, RootGeometry, Shell->WidgetTree->FindWidget(TEXT("ShellPages")), PagesRect)
                && GoalStripOverlap(StripRect, PagesRect)) { Fail(TEXT("goal strip overlaps the workspace pages")); }
            if (GoalStripBounds(SlateRoot, RootGeometry, Shell->WidgetTree->FindWidget(TEXT("CampaignFooterRow")), FooterRect)
                && GoalStripOverlap(StripRect, FooterRect)) { Fail(TEXT("goal strip overlaps the footer")); }
        }
    }
    TestEqual(TEXT("Goal strip layout covers every campaign screen, language, text size and viewport"), Checks, 7 * 2 * 2 * 2);
    return true;
}
