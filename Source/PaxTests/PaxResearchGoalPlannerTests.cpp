#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "Engine/GameInstance.h"
#include "Engine/Engine.h"
#include "GameFramework/GameUserSettings.h"
#include "Blueprint/WidgetTree.h"
#include "Components/EditableTextBox.h"
#include "Components/TextBlock.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxQuickJump.h"
#include "PaxResearchGraphWidget.h"
#include "PaxResearchViewModel.h"
#include "PaxShellActionButton.h"
#include "PaxUiMotion.h"
#include "PaxUiTestSettings.h"
#include "PaxUiTheme.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SWidget.h"
#include "Layout/Geometry.h"
#include "Misc/ScopeExit.h"

#include <algorithm>
#include <initializer_list>
#include <vector>

namespace
{
    FPaxResearchTechDefinition MakePlannerTech(int32 Id, const TCHAR* Key, const TCHAR* Name,
        std::initializer_list<int32> Prerequisites, const TCHAR* Race = nullptr)
    {
        FPaxResearchTechDefinition Tech;
        Tech.Id = Id;
        Tech.Key = TCHAR_TO_UTF8(Key);
        Tech.Name = TCHAR_TO_UTF8(Name);
        Tech.Description = "Test project";
        Tech.CategoryId = 1;
        Tech.LineId = 1;
        Tech.Tier = 1;
        Tech.CostFP = 10;
        Tech.Prerequisites.assign(Prerequisites.begin(), Prerequisites.end());
        if (Race) { Tech.RaceKey = TCHAR_TO_UTF8(Race); }
        return Tech;
    }

    UPaxShellActionButton* FindPlannerButton(UPaxAppShellWidget* Shell, FName Action, int32 Id)
    {
        TArray<UWidget*> Widgets;
        Shell->WidgetTree->GetAllWidgets(Widgets);
        for (UWidget* Widget : Widgets)
        {
            auto* Button = Cast<UPaxShellActionButton>(Widget);
            if (Button && Button->Action == Action && Button->Id == Id) { return Button; }
        }
        return nullptr;
    }

    bool PlannerDisplayed(const UWidget* Widget)
    {
        for (const UWidget* Branch = Widget; Branch; Branch = Branch->GetParent())
        {
            if (!Branch->IsVisible()) { return false; }
        }
        return true;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxResearchGoalPlannerOrderTest, "Pax.Campaign.Sim.ResearchGoalPlannerOrder",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxResearchGoalPlannerOrderTest::RunTest(const FString& Parameters)
{
    std::vector<FPaxResearchTechDefinition> Techs;
    Techs.push_back(MakePlannerTech(1, TEXT("a"), TEXT("Alpha"), {}));
    Techs.push_back(MakePlannerTech(2, TEXT("b"), TEXT("Beta"), {1}));
    Techs.push_back(MakePlannerTech(3, TEXT("c"), TEXT("Gamma"), {2}));
    Techs.push_back(MakePlannerTech(4, TEXT("d"), TEXT("Delta"), {}));
    Techs.push_back(MakePlannerTech(5, TEXT("e"), TEXT("Epsilon"), {3, 4, 2}));
    Techs.push_back(MakePlannerTech(6, TEXT("f"), TEXT("Zeta"), {5}));

    FPaxResearchGoalPlannerInput Input;
    Input.GoalTechId = 5;
    Input.bExpandedCatalog = true;
    Input.RaceKey = "terran";
    const std::vector<int32_t> FullOrder{1, 2, 3, 4, 5};
    const std::vector<int32_t> AfterAlpha{2, 3, 4, 5};
    const std::vector<int32_t> AfterAlphaBeta{3, 4, 5};

    auto Plan = FPaxResearchGoalPlanner::Build(Techs, Input);
    TestEqual(TEXT("Planner resolves the goal without blockers"), static_cast<int32>(Plan.Blocker), static_cast<int32>(EPaxResearchGoalBlocker::None));
    TestTrue(TEXT("Transitive prerequisites come first in dependency order"), Plan.Steps == FullOrder);
    TestTrue(TEXT("Full path equals the closure for a fresh goal"), Plan.FullPath == FullOrder);
    TestEqual(TEXT("Total steps count the whole closure"), Plan.TotalSteps, 5);
    TestEqual(TEXT("Remaining steps count only missing projects"), Plan.RemainingSteps, 5);
    TestEqual(TEXT("Nothing is completed yet"), Plan.CompletedInClosure, 0);
    TestEqual(TEXT("First missing project is step 1"), Plan.CurrentStepOrdinal, 1);
    TestFalse(TEXT("No active project is in plan yet"), Plan.bActiveInPlan);
    TestFalse(TEXT("No other project blocks the goal"), Plan.bBlockedByOtherProject);
    TestFalse(TEXT("Goal is not reached yet"), Plan.bGoalReached);
    const auto Repeat = FPaxResearchGoalPlanner::Build(Techs, Input);
    TestTrue(TEXT("Planner order is deterministic"), Repeat.Steps == Plan.Steps && Repeat.FullPath == Plan.FullPath);

    Input.CompletedTechIds = {1};
    Plan = FPaxResearchGoalPlanner::Build(Techs, Input);
    TestTrue(TEXT("Researched steps are skipped"), Plan.Steps == AfterAlpha);
    TestEqual(TEXT("Skipped step still counts in closure"), Plan.CompletedInClosure, 1);
    TestEqual(TEXT("Next missing project is step 2"), Plan.CurrentStepOrdinal, 2);
    TestEqual(TEXT("Remaining count shrinks"), Plan.RemainingSteps, 4);

    Input.CompletedTechIds = {1, 2};
    Input.ActiveTechId = 4;
    Plan = FPaxResearchGoalPlanner::Build(Techs, Input);
    const std::vector<int32_t> ActiveFirst{4, 3, 5};
    TestTrue(TEXT("A running planned project is finished before other missing steps"), Plan.bActiveInPlan && Plan.Steps == ActiveFirst);
    TestTrue(TEXT("Closure keeps its prerequisite order"), Plan.FullPath == FullOrder);
    TestFalse(TEXT("An independent running planned project is not a blocker"), Plan.bBlockedByOtherProject);
    TestEqual(TEXT("Running planned project shows the current progress ordinal"), Plan.CurrentStepOrdinal, 3);

    Input.ActiveTechId = 3;
    Plan = FPaxResearchGoalPlanner::Build(Techs, Input);
    TestTrue(TEXT("Researched prerequisites are skipped"), Plan.Steps == AfterAlphaBeta);
    TestTrue(TEXT("Running project that belongs to the plan stays first"), Plan.bActiveInPlan && Plan.Steps.front() == 3);
    TestFalse(TEXT("A planned running project does not count as a blocker"), Plan.bBlockedByOtherProject);
    TestEqual(TEXT("Running planned project carries its plan ordinal"), Plan.CurrentStepOrdinal, 3);
    TestEqual(TEXT("Total closure stays stable while skipping"), Plan.TotalSteps, 5);

    Input.bPaused = true;
    Plan = FPaxResearchGoalPlanner::Build(Techs, Input);
    TestTrue(TEXT("Paused research is reported without changing the plan"), Plan.bPaused && Plan.Steps == AfterAlphaBeta && Plan.CurrentStepOrdinal == 3);
    Input.bPaused = false;

    Input.ActiveTechId = 99;
    Plan = FPaxResearchGoalPlanner::Build(Techs, Input);
    TestFalse(TEXT("An unrelated project is not part of the plan"), Plan.bActiveInPlan);
    TestTrue(TEXT("An unrelated running project is reported as blocking"), Plan.bBlockedByOtherProject);
    TestTrue(TEXT("Blocked plan keeps its remaining order"), Plan.Steps == AfterAlphaBeta);
    TestEqual(TEXT("Blocked plan points at the next planned step"), Plan.CurrentStepOrdinal, 3);

    Input.ActiveTechId = 0;
    Input.CompletedTechIds = {1, 2, 3, 4, 5};
    Plan = FPaxResearchGoalPlanner::Build(Techs, Input);
    TestTrue(TEXT("Researched goal ends the plan"), Plan.bGoalReached && Plan.Steps.empty() && Plan.RemainingSteps == 0);
    TestEqual(TEXT("Reached goal has no current step"), Plan.CurrentStepOrdinal, 0);
    TestEqual(TEXT("Reached goal counts the complete closure"), Plan.CompletedInClosure, Plan.TotalSteps);
    TestEqual(TEXT("Reached goal has no blocker"), static_cast<int32>(Plan.Blocker), static_cast<int32>(EPaxResearchGoalBlocker::None));

    auto Broken = Techs;
    Broken.erase(std::remove_if(Broken.begin(), Broken.end(), [](const auto& Tech) { return Tech.Id == 2; }), Broken.end());
    Input.GoalTechId = 3;
    Input.CompletedTechIds.clear();
    Plan = FPaxResearchGoalPlanner::Build(Broken, Input);
    TestEqual(TEXT("Missing prerequisite makes the goal unreachable"), static_cast<int32>(Plan.Blocker), static_cast<int32>(EPaxResearchGoalBlocker::UnreachablePrerequisite));
    TestTrue(TEXT("Unreachable goal lists no steps"), Plan.Steps.empty() && !Plan.bGoalReached);

    auto ForeignGoal = Techs;
    ForeignGoal[4].RaceKey = "kristallin";
    Input.GoalTechId = 5;
    Plan = FPaxResearchGoalPlanner::Build(ForeignGoal, Input);
    TestEqual(TEXT("Foreign goal is reported as foreign race"), static_cast<int32>(Plan.Blocker), static_cast<int32>(EPaxResearchGoalBlocker::ForeignRace));
    TestTrue(TEXT("Foreign goal lists no steps"), Plan.Steps.empty());

    auto ForeignPrerequisite = Techs;
    ForeignPrerequisite[0].RaceKey = "kristallin";
    Plan = FPaxResearchGoalPlanner::Build(ForeignPrerequisite, Input);
    TestEqual(TEXT("Foreign prerequisite makes the goal unreachable"), static_cast<int32>(Plan.Blocker), static_cast<int32>(EPaxResearchGoalBlocker::UnreachablePrerequisite));

    Input.bExpandedCatalog = false;
    Plan = FPaxResearchGoalPlanner::Build(Techs, Input);
    TestEqual(TEXT("Legacy profile rejects research goals"), static_cast<int32>(Plan.Blocker), static_cast<int32>(EPaxResearchGoalBlocker::RulesProfile));
    Input.bExpandedCatalog = true;
    Input.GoalTechId = 999;
    Plan = FPaxResearchGoalPlanner::Build(Techs, Input);
    TestEqual(TEXT("Unknown project is reported"), static_cast<int32>(Plan.Blocker), static_cast<int32>(EPaxResearchGoalBlocker::UnknownProject));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxResearchGoalPlannerCampaignTest, "Pax.Campaign.Sim.ResearchGoalPlannerCampaignChain",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxResearchGoalPlannerCampaignTest::RunTest(const FString& Parameters)
{
    UGameInstance* Instance = NewObject<UGameInstance>(GetTransientPackage());
    UPaxCampaignSubsystem* Session = NewObject<UPaxCampaignSubsystem>(Instance);
    FPaxCampaignSetup Setup; Setup.bExpandedCatalog = true; Setup.VisualStyle = 0;
    if (!TestTrue(TEXT("Planner campaign fixture starts"), Session->NewCampaign(Setup))) { return false; }
    Session->SetAutoPauseMaskForTesting(0);
    Session->SetEmpireAIForTesting(1, false);
    const FPaxCampaign* Domain = Session->GetCampaign();
    const auto* Goal = FPaxResearchCatalog::TechByKey("ind_bergbau_3");
    if (!TestNotNull(TEXT("Multi-step research goal exists"), Goal)) { return false; }
    const auto OriginalPath = Domain->GetResearchGoalPath(0, Goal->Id);
    if (!TestTrue(TEXT("Goal has a multi-step prerequisite path"), OriginalPath.size() >= 3 && OriginalPath.back() == Goal->Id)) { return false; }

    const auto Initial = Domain->PlanResearchGoal(0, Goal->Id);
    TestEqual(TEXT("Campaign planner resolves the stored catalog"), static_cast<int32>(Initial.Blocker), static_cast<int32>(EPaxResearchGoalBlocker::None));
    TestTrue(TEXT("Campaign planner order equals the goal path"), Initial.Steps == OriginalPath);
    TestEqual(TEXT("Campaign planner totals match the closure"), Initial.TotalSteps, Initial.CompletedInClosure + Initial.RemainingSteps);
    TestEqual(TEXT("Campaign planner starts at the first missing step"), Initial.CurrentStepOrdinal, Initial.CompletedInClosure + 1);
    TestFalse(TEXT("No blocker before choosing the goal"), Initial.bBlockedByOtherProject || Initial.bActiveInPlan || Initial.bGoalReached);

    FPaxCampaignCommand StartFirst;
    StartFirst.Kind = EPaxCampaignCommandKind::Research;
    StartFirst.EmpireId = 0;
    StartFirst.DefinitionId = OriginalPath.front();
    if (!TestTrue(TEXT("First prerequisite can be researched manually"), Session->ApplyAuthorityCommand(StartFirst, 0).Ok())) { return false; }
    const int64 FirstEta = Domain->GetResearchEtaTicks(0);
    if (!TestTrue(TEXT("First prerequisite has a finite duration"), FirstEta > 0)) { return false; }
    Session->AdvanceForTesting((FirstEta + 1) * FPaxCampaign::TickSeconds);
    if (!Domain->HasTech(0, OriginalPath.front())) { Session->AdvanceForTesting(FPaxCampaign::TickSeconds); }
    if (!TestTrue(TEXT("First prerequisite completes on the real clock"), Domain->HasTech(0, OriginalPath.front()))) { return false; }
    const auto AfterFirst = Domain->GetResearchGoalPath(0, Goal->Id);
    if (!TestTrue(TEXT("Goal path skips the researched step"), AfterFirst.size() + 1 == OriginalPath.size()
        && std::find(AfterFirst.begin(), AfterFirst.end(), OriginalPath.front()) == AfterFirst.end())) { return false; }

    const FPaxResearchTechDefinition* Other = nullptr;
    for (const auto& Candidate : FPaxResearchCatalog::Technologies())
    {
        if (!Candidate.RaceKey.empty() && Candidate.RaceKey != Domain->GetEmpireRaceKey(0)) { continue; }
        if (Domain->HasTech(0, Candidate.Id)) { continue; }
        if (std::find(OriginalPath.begin(), OriginalPath.end(), Candidate.Id) != OriginalPath.end()) { continue; }
        if (!Domain->CanResearch(0, Candidate.Id).Ok()) { continue; }
        Other = &Candidate;
        break;
    }
    if (!TestNotNull(TEXT("An unrelated available project exists"), Other)) { return false; }
    FPaxCampaignCommand StartOther;
    StartOther.Kind = EPaxCampaignCommandKind::Research;
    StartOther.EmpireId = 0;
    StartOther.DefinitionId = Other->Id;
    if (!TestTrue(TEXT("Unrelated project starts before the goal"), Session->ApplyAuthorityCommand(StartOther, 0).Ok())) { return false; }

    const auto Blocked = Domain->PlanResearchGoal(0, Goal->Id);
    TestEqual(TEXT("Blocked plan still has no unreachable blocker"), static_cast<int32>(Blocked.Blocker), static_cast<int32>(EPaxResearchGoalBlocker::None));
    TestTrue(TEXT("Unrelated running project is reported as blocking"), Blocked.bBlockedByOtherProject && !Blocked.bActiveInPlan);
    TestEqual(TEXT("Blocked plan reports the unrelated project"), Blocked.ActiveTechId, Other->Id);
    TestTrue(TEXT("Blocked plan lists only remaining steps"), Blocked.Steps == AfterFirst);
    TestEqual(TEXT("Researched prerequisite stays counted in closure"), Blocked.CompletedInClosure, Initial.CompletedInClosure + 1);
    TestEqual(TEXT("Blocked plan points at the next planned step"), Blocked.CurrentStepOrdinal, Blocked.CompletedInClosure + 1);

    FPaxCampaignCommand SetGoal;
    SetGoal.Kind = EPaxCampaignCommandKind::ResearchControl;
    SetGoal.EmpireId = 0;
    SetGoal.DefinitionId = Goal->Id;
    SetGoal.X = 3;
    if (!TestTrue(TEXT("Setting the goal succeeds through the command layer"), Session->ApplyAuthorityCommand(SetGoal, 0).Ok())) { return false; }
    auto* Empire = Domain->FindEmpire(0);
    if (!TestTrue(TEXT("Goal is stored and unlocks the command path"), Empire && Empire->ResearchGoalTechId == Goal->Id
        && Empire->ResearchGoalQueue.size() == 1 && Empire->ResearchGoalQueue.front() == Goal->Id)) { return false; }
    auto ActivePlan = Domain->PlanResearchGoal(0, Goal->Id);
    TestTrue(TEXT("Explicit goal replaces the unrelated project with the first planned step"),
        ActivePlan.bActiveInPlan && !ActivePlan.bBlockedByOtherProject && Empire->ResearchTechId == ActivePlan.Steps.front());
    TestTrue(TEXT("Goal selection does not change the remaining steps"), ActivePlan.Steps == Blocked.Steps);
    TestEqual(TEXT("Active planned step has its closure ordinal"), ActivePlan.CurrentStepOrdinal, ActivePlan.CompletedInClosure + 1);

    const int32 PausedTech = Empire->ResearchTechId;
    FPaxCampaignCommand Pause;
    Pause.Kind = EPaxCampaignCommandKind::ResearchControl;
    Pause.EmpireId = 0;
    Pause.DefinitionId = PausedTech;
    Pause.X = 0;
    if (!TestTrue(TEXT("Planned research can be paused"), Session->ApplyAuthorityCommand(Pause, 0).Ok())) { return false; }
    const auto PausedPlan = Domain->PlanResearchGoal(0, Goal->Id);
    TestTrue(TEXT("Paused research is reported with the active planned step"), PausedPlan.bPaused && PausedPlan.bActiveInPlan
        && PausedPlan.Steps == ActivePlan.Steps && PausedPlan.CurrentStepOrdinal == ActivePlan.CurrentStepOrdinal);
    const int64 WorkAtPause = Domain->GetResearchWork(0, PausedTech);
    Session->AdvanceForTesting(2.0);
    TestEqual(TEXT("Paused planned research keeps its work and active step"), Domain->GetResearchWork(0, PausedTech), WorkAtPause);
    Empire = Domain->FindEmpire(0);
    TestTrue(TEXT("Pause keeps the goal and the planned project"), Empire && Empire->ResearchTechId == PausedTech && Empire->ResearchGoalTechId == Goal->Id);
    FPaxCampaignCommand Resume;
    Resume.Kind = EPaxCampaignCommandKind::ResearchControl;
    Resume.EmpireId = 0;
    Resume.DefinitionId = PausedTech;
    Resume.X = 1;
    if (!TestTrue(TEXT("Planned research can be resumed"), Session->ApplyAuthorityCommand(Resume, 0).Ok())) { return false; }
    TestFalse(TEXT("Resumed plan is no longer paused"), Domain->PlanResearchGoal(0, Goal->Id).bPaused);

    int32 Guard = 0;
    bool bReached = false;
    while (Guard++ < 32)
    {
        Empire = Domain->FindEmpire(0);
        if (!Empire || Empire->ResearchGoalTechId == 0) { break; }
        const int32 ActiveTech = Empire->ResearchTechId;
        if (!TestTrue(TEXT("Goal chain always runs a planned project"), ActiveTech != 0)) { return false; }
        const auto Before = Domain->PlanResearchGoal(0, Goal->Id);
        if (!TestTrue(TEXT("Running project belongs to the plan and leads it"), Before.bActiveInPlan && !Before.bBlockedByOtherProject
            && Before.Steps.front() == ActiveTech)) { return false; }
        TestEqual(TEXT("Active plan step matches its closure ordinal"), Before.CurrentStepOrdinal, Before.CompletedInClosure + 1);
        const int64 Eta = Domain->GetResearchEtaTicks(0);
        if (!TestTrue(TEXT("Planned step has a finite ETA"), Eta > 0)) { return false; }
        Session->AdvanceForTesting((Eta + 1) * FPaxCampaign::TickSeconds);
        if (!Domain->HasTech(0, ActiveTech)) { Session->AdvanceForTesting(FPaxCampaign::TickSeconds); }
        if (!TestTrue(TEXT("Planned step completes on the real clock"), Domain->HasTech(0, ActiveTech))) { return false; }
        const auto After = Domain->PlanResearchGoal(0, Goal->Id);
        TestEqual(TEXT("Completing one step advances the closure count"), After.CompletedInClosure, Before.CompletedInClosure + 1);
        TestTrue(TEXT("Completed step is skipped in the next plan"), std::find(After.Steps.begin(), After.Steps.end(), ActiveTech) == After.Steps.end());
        Empire = Domain->FindEmpire(0);
        if (After.bGoalReached)
        {
            TestTrue(TEXT("Reached goal ends the plan cleanly"), After.Steps.empty() && After.RemainingSteps == 0 && After.CurrentStepOrdinal == 0);
            TestTrue(TEXT("Reached goal clears stored goal and active research"), Domain->HasTech(0, Goal->Id) && Empire
                && Empire->ResearchGoalTechId == 0 && Empire->ResearchGoalQueue.empty() && Empire->ResearchTechId == 0);
            bReached = true;
            break;
        }
        if (!TestTrue(TEXT("Next planned step starts automatically after completion"), Empire && Empire->ResearchGoalTechId == Goal->Id
            && Empire->ResearchTechId == After.Steps.front())) { return false; }
        TestEqual(TEXT("Next planned step advances the closure ordinal"), After.CurrentStepOrdinal, After.CompletedInClosure + 1);
    }
    if (!TestTrue(TEXT("Planner goal completes within the bounded chain"), bReached)) { return false; }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxResearchGoalPlannerRunningStepTest, "Pax.Campaign.Sim.ResearchGoalPlannerRunningStep",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxResearchGoalPlannerRunningStepTest::RunTest(const FString& Parameters)
{
    UGameInstance* Instance = NewObject<UGameInstance>(GetTransientPackage());
    UPaxCampaignSubsystem* Session = NewObject<UPaxCampaignSubsystem>(Instance);
    FPaxCampaignSetup Setup; Setup.bExpandedCatalog = true; Setup.VisualStyle = 0;
    if (!TestTrue(TEXT("Running-step campaign fixture starts"), Session->NewCampaign(Setup))) { return false; }
    Session->SetAutoPauseMaskForTesting(0);
    Session->SetEmpireAIForTesting(1, false);
    const FPaxCampaign* Domain = Session->GetCampaign();
    const auto* Goal = FPaxResearchCatalog::TechByKey("ind_bergbau_3");
    if (!TestNotNull(TEXT("Running-step goal exists"), Goal)) { return false; }
    const auto Path = Domain->GetResearchGoalPath(0, Goal->Id);
    if (!TestTrue(TEXT("Running-step goal has a multi-step path"), Path.size() >= 3 && Path.back() == Goal->Id)) { return false; }

    FPaxCampaignCommand StartFirst;
    StartFirst.Kind = EPaxCampaignCommandKind::Research;
    StartFirst.EmpireId = 0;
    StartFirst.DefinitionId = Path.front();
    if (!TestTrue(TEXT("A planned prerequisite starts before the goal is chosen"), Session->ApplyAuthorityCommand(StartFirst, 0).Ok())) { return false; }
    Session->AdvanceForTesting(1.0);
    const int64 WorkBeforeGoal = Domain->GetResearchWork(0, Path.front());
    if (!TestTrue(TEXT("The running prerequisite has accumulated work before the goal is set"), WorkBeforeGoal > 0)) { return false; }

    FPaxCampaignCommand SetGoal;
    SetGoal.Kind = EPaxCampaignCommandKind::ResearchControl;
    SetGoal.EmpireId = 0;
    SetGoal.DefinitionId = Goal->Id;
    SetGoal.X = 3;
    if (!TestTrue(TEXT("Setting a goal while a planned prerequisite runs succeeds"), Session->ApplyAuthorityCommand(SetGoal, 0).Ok())) { return false; }
    auto* Empire = Domain->FindEmpire(0);
    const auto RunningPlan = Domain->PlanResearchGoal(0, Goal->Id);
    TestTrue(TEXT("The running planned prerequisite stays the active project"), Empire && Empire->ResearchTechId == Path.front()
        && Empire->ResearchGoalTechId == Goal->Id);
    TestTrue(TEXT("Planner reports the running prerequisite as part of the plan"), RunningPlan.bActiveInPlan && !RunningPlan.bBlockedByOtherProject
        && RunningPlan.Steps == Path && RunningPlan.Steps.front() == Path.front());
    TestEqual(TEXT("Running planned prerequisite carries its progress ordinal"), RunningPlan.CurrentStepOrdinal, RunningPlan.CompletedInClosure + 1);
    TestTrue(TEXT("Setting the goal preserves the work already done on the running prerequisite"),
        Domain->GetResearchWork(0, Path.front()) >= WorkBeforeGoal);

    const int64 Eta = Domain->GetResearchEtaTicks(0);
    if (!TestTrue(TEXT("The preserved running prerequisite has a finite duration"), Eta > 0)) { return false; }
    Session->AdvanceForTesting((Eta + 1) * FPaxCampaign::TickSeconds);
    if (!Domain->HasTech(0, Path.front())) { Session->AdvanceForTesting(FPaxCampaign::TickSeconds); }
    if (!TestTrue(TEXT("The preserved prerequisite completes on the real clock"), Domain->HasTech(0, Path.front()))) { return false; }
    const auto After = Domain->PlanResearchGoal(0, Goal->Id);
    Empire = Domain->FindEmpire(0);
    TestTrue(TEXT("The next planned prerequisite starts automatically after the preserved step"),
        !After.bGoalReached && Empire && Empire->ResearchGoalTechId == Goal->Id && Empire->ResearchTechId == After.Steps.front());
    TestTrue(TEXT("The completed preserved prerequisite is skipped in the next plan"),
        std::find(After.Steps.begin(), After.Steps.end(), Path.front()) == After.Steps.end());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxResearchGoalPlannerFlowTest, "Pax.Campaign.UI.ResearchGoalPlannerFlow",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxResearchGoalPlannerFlowTest::RunTest(const FString& Parameters)
{
    PaxUiMotion::SetIntensityOverrideForTesting(0.f);
    ON_SCOPE_EXIT { PaxUiMotion::SetIntensityOverrideForTesting(-1.f); };
    UGameInstance* Instance = NewObject<UGameInstance>(GetTransientPackage());
    UPaxCampaignSubsystem* Session = NewObject<UPaxCampaignSubsystem>(Instance);
    FPaxCampaignSetup Setup; Setup.bExpandedCatalog = true; Setup.VisualStyle = 0;
    if (!TestTrue(TEXT("Planner UI fixture starts"), Session->NewCampaign(Setup))) { return false; }
    Session->SetAutoPauseMaskForTesting(0);
    Session->SetEmpireAIForTesting(1, false);
    const FPaxCampaign* Domain = Session->GetCampaign();
    auto* Shell = CreateWidget<UPaxAppShellWidget>(Instance, UPaxAppShellWidget::StaticClass());
    if (!TestNotNull(TEXT("Planner UI shell exists"), Shell)) { return false; }
    Shell->BindCampaign(Session); Shell->SkipStudioIntro(); Shell->ShowScreen(EPaxAppScreen::Research);
    const TSharedRef<SWidget> SlateRoot = Shell->TakeWidget();
    const FGeometry Geometry = FGeometry::MakeRoot(FVector2D(1280., 720.), FSlateLayoutTransform());
    SlateRoot->SlatePrepass(1.f);
    auto Tick = [&]() { Shell->NativeTick(Geometry, .016f); SlateRoot->SlatePrepass(1.f); };
    auto Refresh = [&]() { Shell->Refresh(); Tick(); };
    Tick();

    const auto* Goal = FPaxResearchCatalog::TechByKey("ind_bergbau_3");
    if (!TestNotNull(TEXT("Planner UI goal exists"), Goal)) { return false; }
    const FString GoalName = UTF8_TO_TCHAR(Goal->Name.c_str());
    auto* Graph = Cast<UPaxResearchGraphWidget>(Shell->WidgetTree->FindWidget(TEXT("ResearchTechTree")));
    if (!TestNotNull(TEXT("Planner UI graph exists"), Graph)) { return false; }
    Graph->OnProjectSelected.Execute(Goal->Id); Tick();
    auto* GoalButton = FindPlannerButton(Shell, TEXT("ResearchGoal"), Goal->Id);
    if (!TestNotNull(TEXT("Research area exposes the goal action"), GoalButton)
        || !TestTrue(TEXT("Locked goal action is enabled in the research area"), GoalButton->GetIsEnabled())) { return false; }
    GoalButton->OnClicked.Broadcast(); Refresh();
    auto* Empire = Domain->FindEmpire(0);
    const auto SetPlan = Domain->PlanResearchGoal(0, Goal->Id);
    if (!TestTrue(TEXT("Research area click stores and starts the planned goal"), Empire && Empire->ResearchGoalTechId == Goal->Id
        && SetPlan.bActiveInPlan && Empire->ResearchTechId == SetPlan.Steps.front()
        && SetPlan.CurrentStepOrdinal == SetPlan.CompletedInClosure + 1)) { return false; }
    auto* Meta = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CurrentResearchMeta")));
    if (!TestNotNull(TEXT("Planner banner meta exists"), Meta)) { return false; }
    const FString FirstStepCaption = FString::Printf(TEXT("Schritt %d/%d"), SetPlan.CurrentStepOrdinal, SetPlan.TotalSteps);
    FString MetaText = Meta->GetText().ToString();
    AddInfo(FString::Printf(TEXT("Planner banner after setting the goal: '%s'"), *MetaText));
    TestTrue(TEXT("Banner names the goal and its plan step"), MetaText.Contains(TEXT("Ziel:")) && MetaText.Contains(GoalName)
        && MetaText.Contains(FirstStepCaption));

    const int32 FirstStep = SetPlan.Steps.front();
    const int64 FirstEta = Domain->GetResearchEtaTicks(0);
    if (!TestTrue(TEXT("First planned step has a finite ETA"), FirstEta > 0)) { return false; }
    Session->AdvanceForTesting((FirstEta + 1) * FPaxCampaign::TickSeconds);
    if (!Domain->HasTech(0, FirstStep)) { Session->AdvanceForTesting(FPaxCampaign::TickSeconds); }
    if (!TestTrue(TEXT("First planned step completes"), Domain->HasTech(0, FirstStep))) { return false; }
    Refresh();
    const auto NextPlan = Domain->PlanResearchGoal(0, Goal->Id);
    Empire = Domain->FindEmpire(0);
    const FString NextStepCaption = FString::Printf(TEXT("Schritt %d/%d"), NextPlan.CurrentStepOrdinal, NextPlan.TotalSteps);
    MetaText = Meta->GetText().ToString();
    AddInfo(FString::Printf(TEXT("Planner banner after first step: '%s'"), *MetaText));
    TestTrue(TEXT("Banner advances to the next planned step"), !NextPlan.bGoalReached && Empire && Empire->ResearchTechId == NextPlan.Steps.front()
        && NextPlan.CurrentStepOrdinal == SetPlan.CurrentStepOrdinal + 1 && MetaText.Contains(NextStepCaption));

    Graph = Cast<UPaxResearchGraphWidget>(Shell->WidgetTree->FindWidget(TEXT("ResearchTechTree")));
    if (!TestNotNull(TEXT("Research graph remains interactive"), Graph)) { return false; }
    Graph->OnProjectSelected.Execute(Goal->Id); Tick();
    GoalButton = FindPlannerButton(Shell, TEXT("ResearchGoal"), Goal->Id);
    if (!TestNotNull(TEXT("Stored goal stays visible with its remove action"), GoalButton) || !TestTrue(TEXT("Goal remove action is enabled"), GoalButton->GetIsEnabled())) { return false; }
    if (auto* Label = Cast<UTextBlock>(GoalButton->GetContent()))
    {
        TestEqual(TEXT("Stored goal action offers removal"), Label->GetText().ToString(), FString(TEXT("Forschungsziel entfernen")));
    }
    GoalButton->OnClicked.Broadcast(); Refresh();
    Empire = Domain->FindEmpire(0);
    TestTrue(TEXT("Research area removal clears the goal and its queue"), Empire && Empire->ResearchGoalTechId == 0 && Empire->ResearchGoalQueue.empty());
    MetaText = Meta->GetText().ToString();
    TestFalse(TEXT("Banner drops the active goal after removal"), MetaText.Contains(TEXT("Ziel:")));
    auto* Status = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CampaignOrderFeedback")));
    if (TestNotNull(TEXT("Planner status line exists"), Status))
    {
        TestTrue(TEXT("Status confirms the cancelled goal by name"), Status->GetText().ToString().Contains(TEXT("Forschungsziel abgebrochen:"))
            && Status->GetText().ToString().Contains(GoalName));
    }

    Shell->ShowScreen(EPaxAppScreen::Galaxy); Tick();
    auto* Open = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("QuickJumpOpen")));
    if (!TestNotNull(TEXT("Quick access open button exists"), Open)) { return false; }
    auto OpenQuickJump = [&]() -> UEditableTextBox*
    {
        Open->OnClicked.Broadcast(); Tick();
        return Cast<UEditableTextBox>(Shell->WidgetTree->FindWidget(TEXT("QuickJumpSearch")));
    };
    auto SearchFor = [&](UEditableTextBox* Search, const FString& Query)
    {
        const FText Text = FText::FromString(Query);
        Search->SetText(Text); Search->OnTextChanged.Broadcast(Text); Tick();
    };
    auto* Search = OpenQuickJump();
    if (!TestNotNull(TEXT("Quick access search opens for goal planning"), Search)) { return false; }
    SearchFor(Search, GoalName);
    auto* QuickGoal = FindPlannerButton(Shell, TEXT("QuickJumpGoal"), Goal->Id);
    if (!TestNotNull(TEXT("Quick access exposes a direct goal action for research projects"), QuickGoal)) { return false; }
    QuickGoal->OnClicked.Broadcast(); Tick();
    Empire = Domain->FindEmpire(0);
    const auto QuickPlan = Domain->PlanResearchGoal(0, Goal->Id);
    if (!TestTrue(TEXT("Quick access sets the goal and starts the next planned step"), !Shell->IsGamepadModalOpen() && Empire
        && Empire->ResearchGoalTechId == Goal->Id && QuickPlan.bActiveInPlan && Empire->ResearchTechId == QuickPlan.Steps.front())) { return false; }
    MetaText = Meta->GetText().ToString();
    const FString QuickStepCaption = FString::Printf(TEXT("Schritt %d/%d"), QuickPlan.CurrentStepOrdinal, QuickPlan.TotalSteps);
    TestTrue(TEXT("Banner shows the goal and plan progress after the quick access jump"), MetaText.Contains(GoalName) && MetaText.Contains(QuickStepCaption));
    if (TestNotNull(TEXT("Planner status line exists after quick set"), Status))
    {
        TestTrue(TEXT("Status confirms the directly set goal by name"), Status->GetText().ToString().Contains(TEXT("Forschungsziel gesetzt:"))
            && Status->GetText().ToString().Contains(GoalName));
    }

    const FPaxResearchTechDefinition* QueuedGoal = nullptr;
    for (const auto& Candidate : FPaxResearchCatalog::Technologies())
    {
        if (Candidate.Id == Goal->Id) { continue; }
        if (!Candidate.RaceKey.empty() && Candidate.RaceKey != Domain->GetEmpireRaceKey(0)) { continue; }
        if (Domain->HasTech(0, Candidate.Id)) { continue; }
        if (std::find(QuickPlan.FullPath.begin(), QuickPlan.FullPath.end(), Candidate.Id) != QuickPlan.FullPath.end()) { continue; }
        if (!Domain->CanResearchGoal(0, Candidate.Id).Ok()) { continue; }
        QueuedGoal = &Candidate;
        break;
    }
    if (!TestNotNull(TEXT("A second reachable goal exists for the queue actions"), QueuedGoal)) { return false; }
    const FString QueuedName = UTF8_TO_TCHAR(QueuedGoal->Name.c_str());
    Search = OpenQuickJump();
    if (!TestNotNull(TEXT("Quick access opens for queue addition"), Search)) { return false; }
    SearchFor(Search, QueuedName);
    auto* QueueAdd = FindPlannerButton(Shell, TEXT("QuickJumpGoal"), QueuedGoal->Id);
    if (!TestNotNull(TEXT("Quick access exposes the queue action for a second goal"), QueueAdd)) { return false; }
    QueueAdd->OnClicked.Broadcast(); Tick();
    Empire = Domain->FindEmpire(0);
    TestTrue(TEXT("Quick access appends the second goal to the queue and closes"), !Shell->IsGamepadModalOpen() && Empire
        && Empire->ResearchGoalTechId == Goal->Id && Empire->ResearchGoalQueue.size() == 2
        && Empire->ResearchGoalQueue[0] == Goal->Id && Empire->ResearchGoalQueue[1] == QueuedGoal->Id);
    if (TestNotNull(TEXT("Planner status line exists after queue addition"), Status))
    {
        TestTrue(TEXT("Status confirms the queued goal by name"), Status->GetText().ToString().Contains(TEXT("Zur Warteschlange hinzugefügt:"))
            && Status->GetText().ToString().Contains(QueuedName));
    }
    Search = OpenQuickJump();
    if (!TestNotNull(TEXT("Quick access reopens for queue removal"), Search)) { return false; }
    SearchFor(Search, QueuedName);
    auto* QueueRemove = FindPlannerButton(Shell, TEXT("QuickJumpGoal"), QueuedGoal->Id);
    if (!TestNotNull(TEXT("Quick access exposes the queued goal removal action"), QueueRemove)) { return false; }
    QueueRemove->OnClicked.Broadcast(); Tick();
    Empire = Domain->FindEmpire(0);
    TestTrue(TEXT("Quick access removes the queued goal and keeps the head goal"), !Shell->IsGamepadModalOpen() && Empire
        && Empire->ResearchGoalTechId == Goal->Id && Empire->ResearchGoalQueue.size() == 1 && Empire->ResearchGoalQueue[0] == Goal->Id);
    if (TestNotNull(TEXT("Planner status line exists after queue removal"), Status))
    {
        TestTrue(TEXT("Status confirms the removed queued goal by name"), Status->GetText().ToString().Contains(TEXT("Aus Warteschlange entfernt:"))
            && Status->GetText().ToString().Contains(QueuedName));
    }

    Search = OpenQuickJump();
    if (!TestNotNull(TEXT("Quick access reopens for goal removal"), Search)) { return false; }
    SearchFor(Search, GoalName);
    auto* QuickRemove = FindPlannerButton(Shell, TEXT("QuickJumpGoal"), Goal->Id);
    if (!TestNotNull(TEXT("Quick access keeps the goal action after setting"), QuickRemove)) { return false; }
    QuickRemove->OnClicked.Broadcast(); Tick();
    Empire = Domain->FindEmpire(0);
    TestTrue(TEXT("Quick access clears the stored goal"), !Shell->IsGamepadModalOpen() && Empire && Empire->ResearchGoalTechId == 0 && Empire->ResearchGoalQueue.empty());
    MetaText = Meta->GetText().ToString();
    TestFalse(TEXT("Banner drops the goal after quick removal"), MetaText.Contains(TEXT("Ziel:")));
    if (TestNotNull(TEXT("Planner status line exists after quick removal"), Status))
    {
        TestTrue(TEXT("Status confirms the cancelled quick goal by name"), Status->GetText().ToString().Contains(TEXT("Forschungsziel abgebrochen:"))
            && Status->GetText().ToString().Contains(GoalName));
    }

    const FPaxResearchTechDefinition* Foreign = nullptr;
    for (const auto& Candidate : FPaxResearchCatalog::Technologies())
    {
        if (Candidate.RaceKey.empty() || Candidate.RaceKey == Domain->GetEmpireRaceKey(0)) { continue; }
        if (Domain->PlanResearchGoal(0, Candidate.Id).Blocker == EPaxResearchGoalBlocker::ForeignRace) { Foreign = &Candidate; break; }
    }
    if (!TestNotNull(TEXT("Foreign-race project exists for the unreachable goal display"), Foreign)) { return false; }
    Shell->ShowScreen(EPaxAppScreen::Research); Tick();
    Graph = Cast<UPaxResearchGraphWidget>(Shell->WidgetTree->FindWidget(TEXT("ResearchTechTree")));
    if (!TestNotNull(TEXT("Research graph exists for the unreachable goal display"), Graph)) { return false; }
    Graph->OnProjectSelected.Execute(Foreign->Id); Tick();
    auto* BlockedGoalButton = FindPlannerButton(Shell, TEXT("ResearchGoal"), Foreign->Id);
    if (!TestNotNull(TEXT("Unreachable goal exposes its disabled action"), BlockedGoalButton)
        || !TestFalse(TEXT("Unreachable goal cannot be set"), BlockedGoalButton->GetIsEnabled())) { return false; }
    auto* Unreachable = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("ResearchGoalUnreachable")));
    if (!TestNotNull(TEXT("Unreachable goal shows a visible reason line"), Unreachable)) { return false; }
    AddInfo(FString::Printf(TEXT("Unreachable goal reason: '%s'"), *Unreachable->GetText().ToString()));
    TestTrue(TEXT("Unreachable reason line is displayed with an explanation"), PlannerDisplayed(Unreachable)
        && !Unreachable->GetText().ToString().IsEmpty() && Unreachable->GetText().ToString().Contains(TEXT("Bauweise")));
    TestFalse(TEXT("Unreachable goal did not silently store a goal"), Domain->FindEmpire(0)->ResearchGoalTechId != 0);

    const FPaxResearchTechDefinition* DoneTech = nullptr;
    for (const auto& Candidate : FPaxResearchCatalog::Technologies())
    {
        if (!Candidate.RaceKey.empty() && Candidate.RaceKey != Domain->GetEmpireRaceKey(0)) { continue; }
        if (Domain->HasTech(0, Candidate.Id)) { DoneTech = &Candidate; break; }
    }
    if (!TestNotNull(TEXT("Already researched project exists for the quick access rejection"), DoneTech)) { return false; }
    Shell->ShowScreen(EPaxAppScreen::Galaxy); Tick();
    Search = OpenQuickJump();
    if (!TestNotNull(TEXT("Quick access opens for the rejection check"), Search)) { return false; }
    SearchFor(Search, UTF8_TO_TCHAR(DoneTech->Name.c_str()));
    auto* DoneGoal = FindPlannerButton(Shell, TEXT("QuickJumpGoal"), DoneTech->Id);
    if (!TestNotNull(TEXT("Researched project exposes the quick goal action"), DoneGoal)) { return false; }
    DoneGoal->OnClicked.Broadcast(); Tick();
    TestTrue(TEXT("Rejected goal keeps the quick access modal open"), Shell->IsGamepadModalOpen());
    auto* Feedback = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("QuickJumpFeedback")));
    if (!TestNotNull(TEXT("Quick access shows a visible rejection reason"), Feedback)) { return false; }
    TestTrue(TEXT("Rejected quick goal states why it failed"), Feedback->GetVisibility() != ESlateVisibility::Collapsed
        && Feedback->GetText().ToString().Contains(TEXT("Bereits erforscht")));
    TestEqual(TEXT("Rejected quick goal does not store a goal"), Domain->FindEmpire(0)->ResearchGoalTechId, 0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxResearchGoalPlannerEnglishTest, "Pax.Campaign.UI.ResearchGoalPlannerEnglish",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxResearchGoalPlannerEnglishTest::RunTest(const FString& Parameters)
{
    TStrongObjectPtr<UGameUserSettings> PreviousSettings(GEngine ? UGameUserSettings::GetGameUserSettings() : nullptr);
    TStrongObjectPtr<UPaxUiTestSettings> Settings(NewObject<UPaxUiTestSettings>());
    Settings->SetToDefaults(); Settings->SetLanguage(1);
    if (GEngine) { GEngine->GameUserSettings = Settings.Get(); }
    ON_SCOPE_EXIT
    {
        if (GEngine) { GEngine->GameUserSettings = PreviousSettings.Get(); }
        PaxUiMotion::SetIntensityOverrideForTesting(-1.f);
    };
    PaxUiMotion::SetIntensityOverrideForTesting(0.f);
    TestEqual(TEXT("Planner step template is translated"), FPaxLocalization::Format(TEXT("Schritt %d/%d"), 2, 4), FString(TEXT("Step 2/4")));
    TestEqual(TEXT("Planner waiting template is translated"), FPaxLocalization::Format(TEXT("wartet auf %s"), TEXT("Alpha")), FString(TEXT("waiting for Alpha")));
    TestEqual(TEXT("Goal set status template is translated"), FPaxLocalization::Format(TEXT("Forschungsziel gesetzt: %s"), TEXT("Alpha")), FString(TEXT("Research goal set: Alpha")));
    TestEqual(TEXT("Queue add status template is translated"), FPaxLocalization::Format(TEXT("Zur Warteschlange hinzugefügt: %s"), TEXT("Alpha")), FString(TEXT("Added to queue: Alpha")));
    TestEqual(TEXT("Queue remove status template is translated"), FPaxLocalization::Format(TEXT("Aus Warteschlange entfernt: %s"), TEXT("Alpha")), FString(TEXT("Removed from queue: Alpha")));

    UGameInstance* Instance = NewObject<UGameInstance>(GetTransientPackage());
    UPaxCampaignSubsystem* Session = NewObject<UPaxCampaignSubsystem>(Instance);
    FPaxCampaignSetup Setup; Setup.bExpandedCatalog = true; Setup.VisualStyle = 0;
    if (!TestTrue(TEXT("English planner fixture starts"), Session->NewCampaign(Setup))) { return false; }
    Session->SetAutoPauseMaskForTesting(0);
    Session->SetEmpireAIForTesting(1, false);
    const FPaxCampaign* Domain = Session->GetCampaign();
    auto* Shell = CreateWidget<UPaxAppShellWidget>(Instance, UPaxAppShellWidget::StaticClass());
    if (!TestNotNull(TEXT("English planner shell exists"), Shell)) { return false; }
    Shell->BindCampaign(Session); Shell->SkipStudioIntro(); Shell->ShowScreen(EPaxAppScreen::Research);
    const TSharedRef<SWidget> SlateRoot = Shell->TakeWidget();
    const FGeometry Geometry = FGeometry::MakeRoot(FVector2D(1280., 720.), FSlateLayoutTransform());
    SlateRoot->SlatePrepass(1.f);
    auto Tick = [&]() { Shell->NativeTick(Geometry, .016f); SlateRoot->SlatePrepass(1.f); };
    auto Refresh = [&]() { Shell->Refresh(); Tick(); };
    Tick();

    auto* Graph = Cast<UPaxResearchGraphWidget>(Shell->WidgetTree->FindWidget(TEXT("ResearchTechTree")));
    if (!TestNotNull(TEXT("English research graph exists"), Graph)) { return false; }
    const FPaxResearchTechDefinition* Foreign = nullptr;
    for (const auto& Candidate : FPaxResearchCatalog::Technologies())
    {
        if (Candidate.RaceKey.empty() || Candidate.RaceKey == Domain->GetEmpireRaceKey(0)) { continue; }
        if (Domain->PlanResearchGoal(0, Candidate.Id).Blocker == EPaxResearchGoalBlocker::ForeignRace) { Foreign = &Candidate; break; }
    }
    if (!TestNotNull(TEXT("English unreachable goal fixture exists"), Foreign)) { return false; }
    Graph->OnProjectSelected.Execute(Foreign->Id); Tick();
    auto* Unreachable = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("ResearchGoalUnreachable")));
    TestTrue(TEXT("Unreachable goal reason is translated to English"), Unreachable && Unreachable->GetText().ToString().Contains(TEXT("construction style")));

    const auto* Goal = FPaxResearchCatalog::TechByKey("ind_bergbau_3");
    if (!TestNotNull(TEXT("English planner goal exists"), Goal)) { return false; }
    Graph->OnProjectSelected.Execute(Goal->Id); Tick();
    auto* GoalButton = FindPlannerButton(Shell, TEXT("ResearchGoal"), Goal->Id);
    if (!TestNotNull(TEXT("English goal action exists"), GoalButton) || !TestTrue(TEXT("English goal action is enabled"), GoalButton->GetIsEnabled())) { return false; }
    GoalButton->OnClicked.Broadcast(); Refresh();
    auto* Meta = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CurrentResearchMeta")));
    TArray<UWidget*> Widgets; Shell->WidgetTree->GetAllWidgets(Widgets);
    TArray<FString> Texts;
    for (UWidget* Widget : Widgets) { if (const auto* Label = Cast<UTextBlock>(Widget)) { Texts.Add(Label->GetText().ToString()); } }
    const auto ContainsText = [&Texts](const TCHAR* Needle) { return Texts.ContainsByPredicate([Needle](const FString& Value) { return Value.Contains(Needle); }); };
    TestTrue(TEXT("English research goal summary shows the plan step"), ContainsText(TEXT("Research goal:")) && ContainsText(TEXT("step ")));
    TestTrue(TEXT("English banner shows goal and plan step"), Meta && Meta->GetText().ToString().Contains(TEXT("Goal:"))
        && Meta->GetText().ToString().Contains(TEXT("Step ")) && !Meta->GetText().ToString().Contains(TEXT("Schritt")));

    const FPaxResearchTechDefinition* DoneTech = nullptr;
    for (const auto& Candidate : FPaxResearchCatalog::Technologies())
    {
        if (!Candidate.RaceKey.empty() && Candidate.RaceKey != Domain->GetEmpireRaceKey(0)) { continue; }
        if (Domain->HasTech(0, Candidate.Id)) { DoneTech = &Candidate; break; }
    }
    if (!TestNotNull(TEXT("English researched project fixture exists"), DoneTech)) { return false; }
    Shell->ShowScreen(EPaxAppScreen::Galaxy); Tick();
    auto* Open = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("QuickJumpOpen")));
    if (!TestNotNull(TEXT("English quick access open button exists"), Open)) { return false; }
    Open->OnClicked.Broadcast(); Tick();
    auto* Search = Cast<UEditableTextBox>(Shell->WidgetTree->FindWidget(TEXT("QuickJumpSearch")));
    if (!TestNotNull(TEXT("English quick access search exists"), Search)) { return false; }
    const FText Query = FText::FromString(UTF8_TO_TCHAR(DoneTech->Name.c_str()));
    Search->SetText(Query); Search->OnTextChanged.Broadcast(Query); Tick();
    auto* DoneGoal = FindPlannerButton(Shell, TEXT("QuickJumpGoal"), DoneTech->Id);
    if (!TestNotNull(TEXT("English researched project exposes the quick goal action"), DoneGoal)) { return false; }
    DoneGoal->OnClicked.Broadcast(); Tick();
    auto* Feedback = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("QuickJumpFeedback")));
    TestTrue(TEXT("Quick access rejection is explained in English"), Feedback && Feedback->GetVisibility() != ESlateVisibility::Collapsed
        && Feedback->GetText().ToString().Contains(TEXT("Already researched")));
    return true;
}
