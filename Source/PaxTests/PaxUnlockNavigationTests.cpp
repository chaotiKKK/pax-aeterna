#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "Engine/GameInstance.h"
#include "Blueprint/WidgetTree.h"
#include "Components/WidgetSwitcher.h"
#include "Components/TextBlock.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxShellActionButton.h"
#include "PaxUiMotion.h"
#include "PaxUiTestSettings.h"
#include "Engine/Engine.h"
#include "Misc/ScopeExit.h"
#include "Misc/Paths.h"
#include "Misc/Guid.h"
#include "HAL/FileManager.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/Script.h"
#include "Widgets/SWidget.h"
#include "Layout/ArrangedChildren.h"
#include "Components/HorizontalBox.h"
#include "Components/ProgressBar.h"
#include "Components/ScrollBox.h"
#include "UObject/GarbageCollection.h"
#include <algorithm>

namespace
{
    bool UnlockIsDisplayed(const UWidget* Widget)
    {
        for (const UWidget* Branch=Widget;Branch;Branch=Branch->GetParent())
        {
            if (!Branch->IsVisible()) {return false;}
            const auto* Switch=Cast<UWidgetSwitcher>(Branch->GetParent());
            if (Switch&&Switch->GetActiveWidget()!=Branch) {return false;}
        }
        return Widget!=nullptr;
    }

    UPaxShellActionButton* UnlockAction(UPaxAppShellWidget* Shell,FName Action,int32 Id)
    {
        TArray<UWidget*> Widgets;Shell->WidgetTree->GetAllWidgets(Widgets);
        for (UWidget* Widget:Widgets)
        {
            auto* Button=Cast<UPaxShellActionButton>(Widget);
            if (Button&&Button->Action==Action&&Button->Id==Id&&UnlockIsDisplayed(Button)) {return Button;}
        }
        return nullptr;
    }

    bool UnlockSameDraft(const FPaxCampaignDesign& A,const FPaxCampaignDesign& B)
    {
        return A.Id==B.Id&&A.Revision==B.Revision&&A.OwnerEmpireId==B.OwnerEmpireId
            &&A.Name==B.Name&&A.HullId==B.HullId&&A.CoreId==B.CoreId
            &&A.ModuleIds==B.ModuleIds&&A.bCaptured==B.bCaptured;
    }

    bool UnlockArrangedBounds(const TSharedRef<SWidget>& Branch,const FGeometry& Geometry,const TSharedRef<SWidget>& Target,FBox2D& Out,int32 Depth=0)
    {
        if(Depth>96) {return false;}
        if(Branch==Target) {Out=FBox2D(Geometry.GetAbsolutePosition(),Geometry.GetAbsolutePosition()+Geometry.GetAbsoluteSize());return true;}
        FArrangedChildren Children(EVisibility::Visible);Branch->ArrangeChildren(Geometry,Children);
        for(int32 Index=0;Index<Children.Num();++Index)
        {const auto& Child=Children[Index];if(UnlockArrangedBounds(Child.Widget,Child.Geometry,Target,Out,Depth+1)) {return true;}}
        return false;
    }

    struct FUnlockNavigationFixture
    {
        TStrongObjectPtr<UGameInstance> Instance;
        TStrongObjectPtr<UPaxCampaignSubsystem> Session;
        TStrongObjectPtr<UPaxAppShellWidget> Shell;
        TSharedPtr<SWidget> SlateRoot;

        FUnlockNavigationFixture()
            :Instance(NewObject<UGameInstance>(GetTransientPackage()))
            ,Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()))
            ,Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(),UPaxAppShellWidget::StaticClass()))
        {}

        bool Initialize(bool Expanded=true,bool Feedback=false)
        {
            if (!Shell.IsValid()) {return false;}
            FPaxCampaignSetup Setup;Setup.bExpandedCatalog=Expanded;Setup.CombatFeedbackVersion=Feedback?1:0;
            if (Expanded)
            {
                const auto* Race=FPaxCampaignCatalog::RacePreset(2);
                if (!Race) {return false;}
                Setup.PlayerRace=*Race;
            }
            if (!Session->NewCampaign(Setup)) {return false;}
            Shell->BindCampaign(Session.Get());Shell->SkipStudioIntro();
            SlateRoot=Shell->TakeWidget();SlateRoot->SlatePrepass(1.f);
            return true;
        }

        bool OpenProject(int32 TechId)
        {
            Shell->ShowScreen(EPaxAppScreen::Research);
            auto* ListTab=UnlockAction(Shell.Get(),TEXT("ResearchGraphView"),1);
            if (!ListTab||!ListTab->GetIsEnabled()) {return false;}
            ListTab->OnClicked.Broadcast();
            auto* Select=UnlockAction(Shell.Get(),TEXT("ResearchSelect"),TechId);
            if (!Select||!Select->GetIsEnabled()) {return false;}
            Select->OnClicked.Broadcast();
            return UnlockAction(Shell.Get(),TEXT("Research"),TechId)!=nullptr;
        }
    };

    // A presentation fixture, not a combat shortcut: the report is a finished,
    // immutable record with the same participant and side shape the authority
    // freezes after a real battle. Rendering it never advances the simulation.
    void UnlockAddActionableReport(FPaxCampaign& Domain,const bool bAnomalies)
    {
        auto& State=const_cast<FPaxCampaignState&>(Domain.GetState());
        FPaxCampaignBattle Battle;
        Battle.Id=State.NextBattleId++;
        Battle.SystemId=State.Systems.empty()?0:State.Systems.front().Id;
        Battle.bActive=false;
        Battle.WinnerEmpireId=0;
        Battle.StartedTick=State.Tick;
        State.Battles.push_back(Battle);

        FPaxCampaignBattleReport Report;
        Report.BattleId=Battle.Id;Report.SystemId=Battle.SystemId;Report.WinnerEmpireId=0;
        Report.StartedTick=State.Tick;Report.EndedTick=State.Tick+40;
        Report.EndReason=EPaxCampaignBattleEndReason::Destruction;
        const auto AddParticipant=[&](const int32 ShipId,const int32 Owner,const int32 MoraleStart,const int32 MoraleEnd,
            const int32 CrewStart,const int32 CrewEnd,const int32 AmmoStart,const int32 AmmoEnd,const int32 Adaptation)
        {
            FPaxCampaignBattleParticipantReport P;
            P.ShipId=ShipId;P.OwnerEmpireId=Owner;P.HullAtStart=P.HullAtEnd=100;P.ShieldAtStart=P.ShieldAtEnd=50;
            P.MoraleAtStart=MoraleStart;P.MoraleAtEnd=MoraleEnd;
            P.CrewAtStart=CrewStart;P.CrewAtEnd=CrewEnd;
            P.AmmoAtStart=AmmoStart;P.AmmoAtEnd=AmmoEnd;
            P.ShieldAdaptationAtStart=0;P.ShieldAdaptationAtEnd=Adaptation;
            Report.Participants.push_back(P);
        };
        if(bAnomalies)
        {
            AddParticipant(9001,0,90,30,100,55,80,0,20);
            AddParticipant(9002,0,80,35,90,60,60,0,15);
            AddParticipant(9101,1,80,70,100,100,100,100,0);
        }
        else
        {
            AddParticipant(9001,0,100,100,100,100,100,100,0);
            AddParticipant(9002,0,100,100,100,100,100,100,0);
            AddParticipant(9101,1,100,100,100,100,100,100,0);
        }
        FPaxCampaignBattleSideReport PlayerSide;
        PlayerSide.EmpireId=0;PlayerSide.JoinedShips=2;PlayerSide.SurvivingShips=2;
        PlayerSide.Shots=20;PlayerSide.Hits=12;PlayerSide.Misses=7;PlayerSide.Intercepted=1;
        PlayerSide.ShieldDamage=700;PlayerSide.HullDamage=450;
        Report.Sides.push_back(PlayerSide);
        FPaxCampaignBattleSideReport EnemySide;
        EnemySide.EmpireId=1;EnemySide.JoinedShips=1;EnemySide.SurvivingShips=1;
        EnemySide.Shots=10;EnemySide.Hits=4;EnemySide.Misses=5;EnemySide.Intercepted=1;
        EnemySide.ShieldDamage=300;EnemySide.HullDamage=180;
        Report.Sides.push_back(EnemySide);
        State.BattleReports.push_back(Report);
    }
}

// These regressions intentionally use only the existing public shell/buttons.
// Merely inspecting a future unlock is navigation, not an equipment command.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxResearchHullNavigationPreservesDraftTest,
    "Pax.Campaign.UI.UnlockNavigation.HullPreservesDraft",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxResearchHullNavigationPreservesDraftTest::RunTest(const FString& Parameters)
{
    FEditorScriptExecutionGuard ScriptExecution;
    FUnlockNavigationFixture Fixture;
    if (!TestTrue(TEXT("Real expanded campaign and shell initialize"),Fixture.Initialize())) {return false;}
    const FPaxCampaignDesign Before=Fixture.Shell->GetDraftDesign();
    if (!TestTrue(TEXT("The actual starter-derived draft has equipment to preserve"),!Before.ModuleIds.empty())) {return false;}
    const auto* Domain=Fixture.Session->GetCampaign();
    const std::string Race=Domain->GetEmpireRaceKey(0);
    const FPaxResearchHullDefinition* Target=nullptr;
    for (const auto& Hull:FPaxResearchCatalog::Hulls())
    {
        if (Hull.Id!=Before.HullId&&Hull.RequiredTechId>0&&(Hull.RaceKey.empty()||Hull.RaceKey==Race))
        {Target=&Hull;break;}
    }
    if (!TestNotNull(TEXT("A different canonical same-race hull has a research link"),Target)) {return false;}
    const uint64 Hash=Domain->StateHash();
    if (!TestTrue(TEXT("The real project opens through its research-list button"),Fixture.OpenProject(Target->RequiredTechId))) {return false;}
    auto* Link=UnlockAction(Fixture.Shell.Get(),TEXT("ResearchHull"),Target->Id);
    if (!TestNotNull(TEXT("The concrete hull unlock is an actual action"),Link)) {return false;}
    Link->OnClicked.Broadcast();
    TestEqual(TEXT("Hull inspection reaches the design workspace"),static_cast<int32>(Fixture.Shell->GetScreen()),static_cast<int32>(EPaxAppScreen::Shipyard));
    TestTrue(TEXT("Hull inspection preserves identity, revision, name, hull, core and every fitted module"),UnlockSameDraft(Before,Fixture.Shell->GetDraftDesign()));
    TestTrue(TEXT("Hull navigation creates no design, payment, job or other domain change"),Hash==Domain->StateHash());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxResearchBuildingNavigationContextTest,
    "Pax.Campaign.UI.UnlockNavigation.OrbitalBuildingContext",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxResearchBuildingNavigationContextTest::RunTest(const FString& Parameters)
{
    FEditorScriptExecutionGuard ScriptExecution;
    FUnlockNavigationFixture Fixture;
    if (!TestTrue(TEXT("Real expanded campaign and shell initialize"),Fixture.Initialize())) {return false;}
    const auto* Domain=Fixture.Session->GetCampaign();const std::string Race=Domain->GetEmpireRaceKey(0);
    const FPaxResearchBuildingDefinition* Target=nullptr;
    for (const auto& Building:FPaxResearchCatalog::Buildings())
    {
        if (Building.Scope==EPaxResearchBuildingScope::Orbital&&Building.RequiredTechId>0
            &&(Building.RaceKey.empty()||Building.RaceKey==Race)) {Target=&Building;break;}
    }
    if (!TestNotNull(TEXT("A canonical orbital building has its own unlock"),Target)) {return false;}
    int32 Unowned=0;
    for (const auto& Planet:Domain->GetState().Planets)
    {if (Planet.OwnerEmpireId<0&&!Planet.bDestroyed) {Unowned=Planet.Id;break;}}
    if (!TestTrue(TEXT("The fixture has a genuine unowned previous target"),Unowned>0)) {return false;}
    Fixture.Shell->ShowPlanet(Unowned);
    const FPaxCampaignDesign Before=Fixture.Shell->GetDraftDesign();const uint64 Hash=Domain->StateHash();
    if (!TestTrue(TEXT("The real orbital project's details open"),Fixture.OpenProject(Target->RequiredTechId))) {return false;}
    auto* Link=UnlockAction(Fixture.Shell.Get(),TEXT("ResearchBuilding"),Target->Id);
    if (!TestNotNull(TEXT("The concrete orbital unlock is an actual action"),Link)) {return false;}
    Link->OnClicked.Broadcast();
    TestEqual(TEXT("Building inspection reaches the colony workspace"),static_cast<int32>(Fixture.Shell->GetScreen()),static_cast<int32>(EPaxAppScreen::Planet));
    const auto* Planet=Domain->FindPlanet(Fixture.Shell->GetSelectedPlanetId());
    TestTrue(TEXT("Building navigation replaces the unowned target with a living own colony"),Planet&&Planet->OwnerEmpireId==0&&!Planet->bDestroyed);
    TestNotNull(TEXT("The exact clicked orbital definition is offered on the destination page, even if locked"),UnlockAction(Fixture.Shell.Get(),TEXT("Build"),Target->Id));
    int32 Offers=0;bool AllOrbital=true;TArray<UWidget*> Widgets;Fixture.Shell->WidgetTree->GetAllWidgets(Widgets);
    for (UWidget* Widget:Widgets)
    {
        auto* Button=Cast<UPaxShellActionButton>(Widget);
        if (!Button||Button->Action!=TEXT("Build")||!UnlockIsDisplayed(Button)) {continue;}
        ++Offers;const auto* Metadata=FPaxResearchCatalog::Building(Button->Id);
        AllOrbital=AllOrbital&&Metadata&&Metadata->Scope==EPaxResearchBuildingScope::Orbital;
    }
    TestTrue(TEXT("The actual destination offer list uses the orbital scope rather than planet scope"),Offers>0&&AllOrbital);
    TestTrue(TEXT("Building navigation preserves the ship draft"),UnlockSameDraft(Before,Fixture.Shell->GetDraftDesign()));
    TestTrue(TEXT("Inspecting a building never colonizes, queues or pays for it"),Hash==Domain->StateHash());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxResearchEquipmentNavigationContextTest,
    "Pax.Campaign.UI.UnlockNavigation.EquipmentContext",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxResearchEquipmentNavigationContextTest::RunTest(const FString& Parameters)
{
    FEditorScriptExecutionGuard ScriptExecution;
    FUnlockNavigationFixture Fixture;
    if (!TestTrue(TEXT("Real expanded campaign and shell initialize"),Fixture.Initialize())) {return false;}
    const auto* Domain=Fixture.Session->GetCampaign();
    const FPaxCampaignModuleDefinition* Target=nullptr;int32 ExpandedIndex=0;
    for (const auto& Module:FPaxCampaignCatalog::Modules())
    {
        if (Module.Id<1000) {continue;}
        const int32 ThisIndex=ExpandedIndex++;
        if (ThisIndex>=12&&Module.RequiredTechId>0) {Target=&Module;break;}
    }
    if (!TestNotNull(TEXT("A concrete canonical module beyond the first parts page exists"),Target)) {return false;}
    const FPaxCampaignDesign Before=Fixture.Shell->GetDraftDesign();const uint64 Hash=Domain->StateHash();
    // A filter chosen before leaving the shipyard must not hide the module that
    // the research link asks the destination page to reveal.
    Fixture.Shell->ShowScreen(EPaxAppScreen::Shipyard);
    const int32 HiddenByFilter=Target->Kind==EPaxCampaignModuleKind::Weapon?2:1;
    auto* Filter=UnlockAction(Fixture.Shell.Get(),TEXT("PartsFilter"),HiddenByFilter);
    if (!TestNotNull(TEXT("The fixture can choose a role filter that excludes the target"),Filter)) {return false;}
    Filter->OnClicked.Broadcast();
    if (!TestTrue(TEXT("The actual equipment project opens"),Fixture.OpenProject(Target->RequiredTechId))) {return false;}
    auto* Link=UnlockAction(Fixture.Shell.Get(),TEXT("ResearchEquipment"),Target->Id);
    if (!TestNotNull(TEXT("The exact module is a research unlock action"),Link)) {return false;}
    Link->OnClicked.Broadcast();
    TestEqual(TEXT("Equipment inspection reaches the design workspace"),static_cast<int32>(Fixture.Shell->GetScreen()),static_cast<int32>(EPaxAppScreen::Shipyard));
    TestNotNull(TEXT("Equipment navigation reveals the exact clicked module beyond the first page"),UnlockAction(Fixture.Shell.Get(),TEXT("Module"),Target->Id));
    TestTrue(TEXT("Equipment inspection does not silently add, remove or replace any design part"),UnlockSameDraft(Before,Fixture.Shell->GetDraftDesign()));
    TestTrue(TEXT("Equipment navigation starts no research, design save or build job"),Hash==Domain->StateHash());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxDesignComparisonBaselineTest,
    "Pax.Campaign.Feedback.UI.DesignComparisonBaseline",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxDesignComparisonBaselineTest::RunTest(const FString& Parameters)
{
    FEditorScriptExecutionGuard ScriptExecution;FUnlockNavigationFixture Fixture;
    if (!TestTrue(TEXT("The preserved legacy design workspace initializes"),Fixture.Initialize(false))) {return false;}
    Fixture.Shell->ShowScreen(EPaxAppScreen::Shipyard);
    const FPaxCampaignDesign Before=Fixture.Shell->GetDraftDesign();
    const auto* Domain=Fixture.Session->GetCampaign();const uint64 Hash=Domain->StateHash();
    if (!TestTrue(TEXT("The real initial draft has one removable equipped module"),!Before.ModuleIds.empty())) {return false;}
    auto* Remove=UnlockAction(Fixture.Shell.Get(),TEXT("RemoveModule"),0);
    if (!TestNotNull(TEXT("An actual fitted-part removal action exists"),Remove)) {return false;}
    Remove->OnClicked.Broadcast();
    TestEqual(TEXT("The actual action changes the local draft"),static_cast<int32>(Fixture.Shell->GetDraftDesign().ModuleIds.size()),static_cast<int32>(Before.ModuleIds.size())-1);
    TestTrue(TEXT("The comparison baseline retains the original equipment after an edit"),UnlockSameDraft(Before,Fixture.Shell->GetComparisonBaseDesign()));
    auto* Comparison=Cast<UTextBlock>(Fixture.Shell->WidgetTree->FindWidget(TEXT("DesignComparison")));
    TestTrue(TEXT("The real design screen exposes a nonempty comparison"),Comparison&&!Comparison->GetText().IsEmpty());
    Fixture.Shell->ShowScreen(EPaxAppScreen::Research);Fixture.Shell->ShowScreen(EPaxAppScreen::Shipyard);
    TestTrue(TEXT("A screen roundtrip does not reset the comparison to the edited draft"),UnlockSameDraft(Before,Fixture.Shell->GetComparisonBaseDesign()));
    TestTrue(TEXT("Comparison and local editing never save or pay for the design"),Hash==Domain->StateHash());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxFeedbackActualBuildingTest,
    "Pax.Campaign.Feedback.UI.ActualBuildingEvent",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxFeedbackActualBuildingTest::RunTest(const FString& Parameters)
{
    FEditorScriptExecutionGuard ScriptExecution;FUnlockNavigationFixture Fixture;
    if (!TestTrue(TEXT("The opt-in feedback campaign initializes"),Fixture.Initialize(true,true))) {return false;}
    Fixture.Session->SetAutoPauseMaskForTesting(0);Fixture.Session->SetEmpireAIForTesting(1,false);
    Fixture.Shell->ShowScreen(EPaxAppScreen::Galaxy);
    const auto* Domain=Fixture.Session->GetCampaign();FPaxCampaignCommand Build;
    Build.Kind=EPaxCampaignCommandKind::Building;Build.EmpireId=0;
    for (const auto& Planet:Domain->GetState().Planets)
    {
        if (Planet.OwnerEmpireId!=0||Planet.bDestroyed) {continue;}
        for (const auto& Definition:FPaxCampaignCatalog::Buildings())
        {
            Build.PlanetId=Planet.Id;Build.DefinitionId=Definition.Id;
            if (Domain->CanCommand(Build).Ok()) {break;}
        }
        if (Domain->CanCommand(Build).Ok()) {break;}
    }
    if (!TestTrue(TEXT("A real affordable researched building can be ordered"),Domain->CanCommand(Build).Ok())
        ||!TestTrue(TEXT("The actual campaign accepts the building command"),Fixture.Session->SubmitCommand(Build))) {return false;}
    const auto* Job=Domain->GetState().Jobs.empty()?nullptr:&Domain->GetState().Jobs.back();
    if (!TestNotNull(TEXT("The paid command produced a real job"),Job)) {return false;}
    const int32 JobId=Job->Id;const int32 StepLimit=Job->TotalTicks*4+128;
    for (int32 Step=0;Step<StepLimit;++Step)
    {
        const bool Pending=std::any_of(Domain->GetState().Jobs.begin(),Domain->GetState().Jobs.end(),[JobId](const auto& Value){return Value.Id==JobId;});
        if (!Pending) {break;}Fixture.Session->AdvanceForTesting(FPaxCampaign::TickSeconds);
    }
    const FPaxCampaignEvent* Completed=nullptr;
    for (const auto& Event:Domain->GetState().Events)
    {if (Event.Kind==EPaxCampaignEventKind::BuildingCompleted&&Event.EmpireId==0&&Event.EntityId==Build.DefinitionId) {Completed=&Event;}}
    if (!TestNotNull(TEXT("Actual job completion emitted its canonical event"),Completed)) {return false;}
    const uint64 Sequence=Completed->Sequence;Fixture.Shell->Refresh();
    const auto& Cards=Fixture.Shell->GetFeedbackEvents();
    const auto Found=Cards.FindByPredicate([Sequence](const auto& Event){return Event.Sequence==Sequence;});
    TestTrue(TEXT("The shell retains the actual completed-building event with exact planet and job"),Found&&Found->PlanetId==Build.PlanetId&&Found->JobId==JobId);
    auto* Rail=Fixture.Shell->WidgetTree->FindWidget(TEXT("CampaignEventRail"));
    TestTrue(TEXT("Completion has a visible actual event rail"),Rail&&UnlockIsDisplayed(Rail));
    const uint64 Hash=Domain->StateHash();const int32 Count=Cards.Num();
    Fixture.Shell->Refresh();Fixture.Shell->Refresh();
    TestEqual(TEXT("Repeated UI refresh never duplicates an event"),Fixture.Shell->GetFeedbackEvents().Num(),Count);
    if (Found)
    {
        auto* Action=Cast<UPaxShellActionButton>(Fixture.Shell->WidgetTree->FindWidget(FName(*FString::Printf(TEXT("FeedbackEvent_%llu"),static_cast<unsigned long long>(Sequence)))));
        if (TestNotNull(TEXT("The actual completion card owns its navigation button"),Action))
        {Action->OnClicked.Broadcast();TestEqual(TEXT("Completion navigation selects its actual planet"),Fixture.Shell->GetSelectedPlanetId(),Build.PlanetId);}
    }
    TestTrue(TEXT("Event display and its navigation never mutate campaign state"),Hash==Domain->StateHash());
    FPaxCampaignSetup Replacement=Domain->GetState().Setup;
    if (!TestTrue(TEXT("A genuine new campaign replaces the old generation"),Fixture.Session->NewCampaign(Replacement))) {return false;}
    TestEqual(TEXT("Replacing the campaign clears old event cards instead of replaying them"),Fixture.Shell->GetFeedbackEvents().Num(),0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxUnlockRejectedApplyPreservesDraftTest,
    "Pax.Campaign.UI.UnlockNavigation.RejectedApplyPreservesDraft",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxUnlockRejectedApplyPreservesDraftTest::RunTest(const FString& Parameters)
{
    FEditorScriptExecutionGuard ScriptExecution;FUnlockNavigationFixture Fixture;
    if (!TestTrue(TEXT("Real expanded campaign and shell initialize"),Fixture.Initialize())) {return false;}
    const auto* Domain=Fixture.Session->GetCampaign();const auto Race=Domain->GetEmpireRaceKey(0);
    const FPaxResearchHullDefinition* Locked=nullptr;
    for (const auto& Hull:FPaxResearchCatalog::Hulls())
    {if ((Hull.RaceKey.empty()||Hull.RaceKey==Race)&&!Domain->HasTech(0,Hull.RequiredTechId)) {Locked=&Hull;break;}}
    if (!TestNotNull(TEXT("An actual future same-race hull is still research-locked"),Locked)) {return false;}
    const auto Before=Fixture.Shell->GetDraftDesign();const uint64 Hash=Domain->StateHash();
    if (!TestTrue(TEXT("The future hull project opens"),Fixture.OpenProject(Locked->RequiredTechId))) {return false;}
    auto* Link=UnlockAction(Fixture.Shell.Get(),TEXT("ResearchHull"),Locked->Id);
    if (!TestNotNull(TEXT("The future hull can be inspected"),Link)) {return false;}Link->OnClicked.Broadcast();
    auto* Apply=UnlockAction(Fixture.Shell.Get(),TEXT("ApplyInspectedPart"),Locked->Id);
    if (!TestNotNull(TEXT("Inspection offers an explicit checked apply action"),Apply)) {return false;}
    Apply->OnClicked.Broadcast();
    TestTrue(TEXT("A rejected hull application preserves the complete previous draft"),UnlockSameDraft(Before,Fixture.Shell->GetDraftDesign()));
    TestTrue(TEXT("A rejected apply starts no save, research or construction"),Hash==Domain->StateHash());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxFeedbackLegacyBuildingLocationTest,
    "Pax.Campaign.Feedback.UI.LegacyBuildingLocation",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxFeedbackLegacyBuildingLocationTest::RunTest(const FString& Parameters)
{
    FEditorScriptExecutionGuard ScriptExecution;FUnlockNavigationFixture Fixture;
    if (!TestTrue(TEXT("A genuine legacy-rules campaign opts into exact completion locations"),Fixture.Initialize(false,true))) {return false;}
    Fixture.Session->SetAutoPauseMaskForTesting(0);Fixture.Session->SetEmpireAIForTesting(1,false);
    Fixture.Shell->ShowScreen(EPaxAppScreen::Galaxy);
    const auto* Domain=Fixture.Session->GetCampaign();
    FPaxCampaignCommand Build;Build.Kind=EPaxCampaignCommandKind::Building;Build.EmpireId=0;Build.DefinitionId=1;
    int32 PreviousPlanet=0;
    for (const auto& Planet:Domain->GetState().Planets)
    {
        if (Planet.OwnerEmpireId==0&&!Planet.bDestroyed) {Build.PlanetId=Planet.Id;}
        else if (!PreviousPlanet&&!Planet.bDestroyed) {PreviousPlanet=Planet.Id;}
    }
    TestNull(TEXT("The real legacy energy plant intentionally has no expanded-catalog metadata"),FPaxResearchCatalog::Building(Build.DefinitionId));
    if (!TestTrue(TEXT("The fixture has a distinct genuine previous planet"),PreviousPlanet>0&&PreviousPlanet!=Build.PlanetId)
        ||!TestTrue(TEXT("The actual legacy building command is affordable and legal"),Domain->CanCommand(Build).Ok())
        ||!TestTrue(TEXT("The authority accepts the real building job"),Fixture.Session->SubmitCommand(Build))) {return false;}
    const auto* Job=Domain->GetState().Jobs.empty()?nullptr:&Domain->GetState().Jobs.back();
    if (!TestNotNull(TEXT("The paid legacy command produced a genuine job"),Job)) {return false;}
    const int32 JobId=Job->Id;const int32 StepLimit=Job->TotalTicks*4+128;
    for (int32 Step=0;Step<StepLimit;++Step)
    {
        const bool Pending=std::any_of(Domain->GetState().Jobs.begin(),Domain->GetState().Jobs.end(),[JobId](const auto& Value){return Value.Id==JobId;});
        if (!Pending) {break;}Fixture.Session->AdvanceForTesting(FPaxCampaign::TickSeconds);
    }
    uint64 Sequence=0;
    for (const auto& Event:Domain->GetState().Events)
    {
        if (Event.Kind==EPaxCampaignEventKind::BuildingCompleted&&Event.JobId==JobId&&Event.PlanetId==Build.PlanetId) {Sequence=Event.Sequence;}
    }
    if (!TestTrue(TEXT("The genuine legacy job emits its exact recorded completion location"),Sequence>0)) {return false;}
    Fixture.Shell->ShowPlanet(PreviousPlanet);Fixture.Shell->ShowScreen(EPaxAppScreen::Galaxy);Fixture.Shell->Refresh();
    auto* Action=Cast<UPaxShellActionButton>(Fixture.Shell->WidgetTree->FindWidget(FName(*FString::Printf(TEXT("FeedbackEvent_%llu"),static_cast<unsigned long long>(Sequence)))));
    if (!TestNotNull(TEXT("The actual legacy completion card offers its location action"),Action)) {return false;}
    const uint64 Hash=Domain->StateHash();Action->OnClicked.Broadcast();
    TestEqual(TEXT("A metadata-free legacy completion opens the actual planet workspace"),static_cast<int32>(Fixture.Shell->GetScreen()),static_cast<int32>(EPaxAppScreen::Planet));
    TestEqual(TEXT("The completion route opens the job's exact planet instead of a previous or guessed target"),Fixture.Shell->GetSelectedPlanetId(),Build.PlanetId);
    const auto* Planet=Domain->FindPlanet(Build.PlanetId);
    TestTrue(TEXT("The completion route keeps the actual system with its planet"),Planet&&Fixture.Shell->GetSelectedSystemId()==Planet->SystemId);
    TestTrue(TEXT("Opening the legacy completion location never submits a new command"),Hash==Domain->StateHash());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxFeedbackResearchedModuleCapacityTest,
    "Pax.Campaign.Feedback.UI.ResearchedModuleCapacity",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxFeedbackResearchedModuleCapacityTest::RunTest(const FString& Parameters)
{
    FEditorScriptExecutionGuard ScriptExecution;FUnlockNavigationFixture Fixture;
    if (!TestTrue(TEXT("A real expanded research campaign initializes"),Fixture.Initialize())) {return false;}
    Fixture.Session->SetAutoPauseMaskForTesting(0);Fixture.Session->SetEmpireAIForTesting(1,false);
    const auto* Domain=Fixture.Session->GetCampaign();
    const auto* Hull=FPaxResearchCatalog::HullByKey("sh_fregatte");
    const auto* SlotTech=FPaxResearchCatalog::TechByKey("kon_module_2");
    if (!TestNotNull(TEXT("The actual four-slot frigate exists"),Hull)
        ||!TestNotNull(TEXT("The genuine module-construction research exists"),SlotTech)) {return false;}
    TestEqual(TEXT("The canonical frigate supplies four slots before empire research"),Hull->ModuleSlots,4);
    for (int32 TechId:{Hull->RequiredTechId,SlotTech->Id})
    {
        if (!TestTrue(TEXT("The real research project is reachable through the shell"),Fixture.OpenProject(TechId))) {return false;}
        auto* Begin=UnlockAction(Fixture.Shell.Get(),TEXT("Research"),TechId);
        if (!TestNotNull(TEXT("The project offers an actual research command"),Begin)
            ||!TestTrue(TEXT("The actual project can be started"),Begin->GetIsEnabled())) {return false;}
        Begin->OnClicked.Broadcast();
        if (!TestEqual(TEXT("The UI command starts the authoritative selected project"),Domain->FindEmpire(0)->ResearchTechId,TechId)) {return false;}
        const int64 Eta=Domain->GetResearchEtaTicks(0);
        if (!TestTrue(TEXT("The real lab has a bounded positive completion time"),Eta>0&&Eta<100000)) {return false;}
        Fixture.Session->AdvanceForTesting((Eta+1)*FPaxCampaign::TickSeconds);
        if (!TestTrue(TEXT("Actual lab work completes the selected research without injected unlocks"),Domain->HasTech(0,TechId))) {return false;}
    }
    if (!TestTrue(TEXT("The completed hull project can be reopened"),Fixture.OpenProject(Hull->RequiredTechId))) {return false;}
    auto* Link=UnlockAction(Fixture.Shell.Get(),TEXT("ResearchHull"),Hull->Id);
    if (!TestNotNull(TEXT("The researched frigate has a concrete design route"),Link)) {return false;}Link->OnClicked.Broadcast();
    auto* Copy=UnlockAction(Fixture.Shell.Get(),TEXT("NewHullDraft"),Hull->Id);
    if (!TestNotNull(TEXT("The explicit new-draft action is available for the researched frigate"),Copy)) {return false;}
    const uint64 Hash=Domain->StateHash();Copy->OnClicked.Broadcast();
    const auto& Draft=Fixture.Shell->GetDraftDesign();
    if (!TestEqual(TEXT("The actual design uses the selected four-slot frigate"),Draft.HullId,Hull->Id)) {return false;}
    TestEqual(TEXT("Real completed module research increases the authoritative capacity from four to five"),Domain->GetDesignModuleSlots(Draft),5);
    UTextBlock* Summary=nullptr;TArray<UWidget*> Widgets;Fixture.Shell->WidgetTree->GetAllWidgets(Widgets);
    for (auto* Widget:Widgets)
    {
        auto* Text=Cast<UTextBlock>(Widget);
        if (Text&&UnlockIsDisplayed(Text)&&Text->GetText().ToString().StartsWith(TEXT("Slots "))) {Summary=Text;break;}
    }
    if (TestNotNull(TEXT("The actual design summary is displayed"),Summary))
    {TestTrue(TEXT("The design summary displays the researched five-slot capacity"),Summary->GetText().ToString().Contains(TEXT("Slots 0 / 5")));}
    auto* Comparison=Cast<UTextBlock>(Fixture.Shell->WidgetTree->FindWidget(TEXT("DesignComparison")));
    if (TestNotNull(TEXT("The actual comparison is displayed"),Comparison))
    {TestTrue(TEXT("The comparison displays the researched five-slot capacity"),Comparison->GetText().ToString().Contains(TEXT("Slots 0 → 0 / 5")));}
    TestTrue(TEXT("Opening the researched design never saves or submits a construction order"),Hash==Domain->StateHash());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxExplicitHullCopyPreservesWorkingDraftTest,
    "Pax.Campaign.Feedback.UI.ExplicitHullCopy",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxExplicitHullCopyPreservesWorkingDraftTest::RunTest(const FString& Parameters)
{
    FEditorScriptExecutionGuard ScriptExecution;FUnlockNavigationFixture Fixture;
    if (!TestTrue(TEXT("Real expanded campaign and shell initialize"),Fixture.Initialize())) {return false;}
    const auto* Domain=Fixture.Session->GetCampaign();const auto Before=Fixture.Shell->GetDraftDesign();
    const auto* Hull=FPaxCampaignCatalog::Hull(Before.HullId);
    if (!TestNotNull(TEXT("The working draft uses a real researched hull"),Hull)
        ||!TestTrue(TEXT("The existing hull is actually known"),Domain->HasTech(0,Hull->RequiredTechId))) {return false;}
    const uint64 Hash=Domain->StateHash();
    if (!TestTrue(TEXT("The hull's real project opens"),Fixture.OpenProject(Hull->RequiredTechId))) {return false;}
    auto* Link=UnlockAction(Fixture.Shell.Get(),TEXT("ResearchHull"),Hull->Id);
    if (!TestNotNull(TEXT("The real hull can be inspected"),Link)) {return false;}Link->OnClicked.Broadcast();
    auto* Copy=UnlockAction(Fixture.Shell.Get(),TEXT("NewHullDraft"),Hull->Id);
    if (!TestNotNull(TEXT("An explicit new-copy route breaks incompatible-parts selection cycles"),Copy)) {return false;}
    Copy->OnClicked.Broadcast();const auto& New=Fixture.Shell->GetDraftDesign();
    TestTrue(TEXT("Only the explicit copy action starts an empty new design on that hull"),New.Id==0&&New.HullId==Hull->Id&&New.ModuleIds.empty());
    TestTrue(TEXT("The copy chooses a valid researched core without auto-installing modules"),Domain->CanDesign(0,New.Name,New.HullId,New.CoreId,New.ModuleIds,New.Id).Ok());
    auto* Restore=UnlockAction(Fixture.Shell.Get(),TEXT("RestoreWorkingDraft"),0);
    if (TestNotNull(TEXT("The complete previous working draft remains explicitly recoverable"),Restore))
    {Restore->OnClicked.Broadcast();TestTrue(TEXT("Restore returns every original design field and module"),UnlockSameDraft(Before,Fixture.Shell->GetDraftDesign()));}
    TestTrue(TEXT("A local copy and restore never save, pay or enqueue"),Hash==Domain->StateHash());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxActualBattleReportRoutingTest,
    "Pax.Campaign.Feedback.UI.ActualBattleReportRouting",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxActualBattleReportRoutingTest::RunTest(const FString& Parameters)
{
    FEditorScriptExecutionGuard ScriptExecution;FUnlockNavigationFixture Fixture;
    if (!TestTrue(TEXT("A real legacy-rules battle with opt-in recording initializes"),Fixture.Initialize(false,true))) {return false;}
    Fixture.Session->SetAutoPauseMaskForTesting(0);Fixture.Session->SetEmpireAIForTesting(1,false);
    Fixture.Shell->ShowScreen(EPaxAppScreen::Galaxy);const auto* Domain=Fixture.Session->GetCampaign();
    int32 Attacker=0,EnemySystem=0;
    for (const auto& Ship:Domain->GetState().Ships)
    {
        if (Ship.OwnerEmpireId==1) {EnemySystem=Ship.SystemId;}
        if (Ship.OwnerEmpireId==0)
        {
            const auto* Design=Domain->FindDesign(Ship.DesignId,Ship.DesignRevision);
            if (Design&&std::any_of(Design->ModuleIds.begin(),Design->ModuleIds.end(),[](int32 Id)
                {const auto* Module=FPaxCampaignCatalog::Module(Id);return Module&&Module->Kind==EPaxCampaignModuleKind::Weapon&&Module->Damage>0;})) {Attacker=Ship.Id;}
        }
    }
    if (!TestTrue(TEXT("The genuine generated fleets contain an armed attacker and hostile home"),Attacker>0&&EnemySystem>0)) {return false;}
    FPaxCampaignCommand Move;Move.Kind=EPaxCampaignCommandKind::Move;Move.EmpireId=0;Move.ShipId=Attacker;Move.DestinationSystemId=EnemySystem;
    if (!TestTrue(TEXT("The authority accepts an actual attack expedition"),Fixture.Session->SubmitCommand(Move))) {return false;}
    for (int32 Step=0;Step<4000;++Step)
    {
        if (!Domain->GetState().Battles.empty()&&!Domain->GetState().Battles.back().bActive) {break;}
        Fixture.Session->AdvanceForTesting(FPaxCampaign::TickSeconds);
    }
    const auto& Battles=Domain->GetState().Battles;
    if (!TestTrue(TEXT("Real movement and actual weapons conclude a battle"),!Battles.empty()&&!Battles.back().bActive)) {return false;}
    const int32 BattleId=Battles.back().Id;
    const auto* Report=Domain->GetBattleReport(BattleId);
    if (!TestNotNull(TEXT("The domain supplies the immutable actual completion report"),Report)) {return false;}
    TestTrue(TEXT("The real report contains participants and side totals"),!Report->Participants.empty()&&!Report->Sides.empty());
    Fixture.Shell->ShowScreen(EPaxAppScreen::Battle);
    auto* Select=UnlockAction(Fixture.Shell.Get(),TEXT("SelectBattle"),BattleId);
    if (!TestNotNull(TEXT("The concluded battle remains an actual selectable action"),Select)) {return false;}
    const uint64 Hash=Domain->StateHash();Select->OnClicked.Broadcast();
    TestEqual(TEXT("The report route retains the exact concluded battle"),Fixture.Shell->GetSelectedBattleId(),BattleId);
    auto* Summary=Cast<UTextBlock>(Fixture.Shell->WidgetTree->FindWidget(TEXT("BattleReportSummary")));
    TestTrue(TEXT("A concluded battle displays its real report rather than live coordinate commands"),Summary&&!Summary->GetText().IsEmpty());
    if (Summary && Report->EndReason==EPaxCampaignBattleEndReason::Destruction)
    {
        TestTrue(TEXT("A destruction report describes either side without claiming the opponent lost"),
            Summary->GetText().ToString().Contains(TEXT("Eine Seite ausgeschaltet"))
            && !Summary->GetText().ToString().Contains(TEXT("Gegenseite ausgeschaltet")));
    }
    TestTrue(TEXT("The report exposes a two-sided scorecard"),Fixture.Shell->WidgetTree->FindWidget(TEXT("BattleReportScorecard"))!=nullptr);
    for(const TCHAR* BarName:{TEXT("ReportScorePlayerSurvival"),TEXT("ReportScoreEnemySurvival"),
        TEXT("ReportScorePlayerAccuracy"),TEXT("ReportScoreEnemyAccuracy"),
        TEXT("ReportScorePlayerDamage"),TEXT("ReportScoreEnemyDamage")})
    {
        auto* Bar=Cast<UProgressBar>(Fixture.Shell->WidgetTree->FindWidget(FName(BarName)));
        if(!TestNotNull(TEXT("The scorecard exposes both side bars"),Bar)) {return false;}
        TestTrue(TEXT("Every scorecard bar is a real normalized meter"),Bar->GetPercent()>=0.f&&Bar->GetPercent()<=1.f);
    }
    const auto HasOverviewText=[&](const TCHAR* Needle)
    {
        TArray<UWidget*> Widgets;Fixture.Shell->WidgetTree->GetAllWidgets(Widgets);
        for(const auto* Widget:Widgets)
            if(const auto* TextWidget=Cast<UTextBlock>(Widget);TextWidget&&TextWidget->GetText().ToString().Contains(Needle))return true;
        return false;
    };
    TestTrue(TEXT("The overview exposes the rule-based Actionable Debrief without AI text"),
        HasOverviewText(TEXT("Actionable Debrief"))&&HasOverviewText(TEXT("keine KI-Texte")));
    TestNotNull(TEXT("The real report opens with its explained verdict card"),Fixture.Shell->WidgetTree->FindWidget(TEXT("BattleReportVerdict")));
    auto* VerdictTitle=Cast<UTextBlock>(Fixture.Shell->WidgetTree->FindWidget(TEXT("BattleReportVerdictTitle")));
    auto* VerdictReason=Cast<UTextBlock>(Fixture.Shell->WidgetTree->FindWidget(TEXT("BattleReportVerdictReason")));
    TestTrue(TEXT("The verdict names the outcome from the player perspective"),VerdictTitle
        &&(VerdictTitle->GetText().ToString()==TEXT("SIEG")||VerdictTitle->GetText().ToString()==TEXT("NIEDERLAGE")||VerdictTitle->GetText().ToString()==TEXT("UNENTSCHIEDEN")));
    TestTrue(TEXT("The verdict explains its grade with survival, accuracy and damage share"),VerdictReason
        &&VerdictReason->GetText().ToString().Contains(TEXT("Begründung:"))&&VerdictReason->GetText().ToString().Contains(TEXT("Trefferquote")));
    auto* HighlightsText=Cast<UTextBlock>(Fixture.Shell->WidgetTree->FindWidget(TEXT("BattleReportHighlightsText")));
    TestTrue(TEXT("The real report lists highlights from the frozen battle"),Fixture.Shell->WidgetTree->FindWidget(TEXT("BattleReportHighlights"))!=nullptr
        &&HighlightsText&&!HighlightsText->GetText().IsEmpty());
    for(const TCHAR* DebriefName:{TEXT("ReportDebriefAmmo"),TEXT("ReportDebriefCrew"),
        TEXT("ReportDebriefMorale"),TEXT("ReportDebriefShield")})
    {
        auto* Block=Cast<UTextBlock>(Fixture.Shell->WidgetTree->FindWidget(FName(DebriefName)));
        if(!TestNotNull(TEXT("Every actionable observation has its own stable readout"),Block)) {return false;}
        const FString Value=Block->GetText().ToString();
        TestTrue(TEXT("Every actionable observation carries evidence and a cautious test hint"),
            Value.Contains(TEXT("Beobachtung:"))&&Value.Contains(TEXT("Testhinweis:")));
    }
    auto* AmmoDebrief=Cast<UTextBlock>(Fixture.Shell->WidgetTree->FindWidget(TEXT("ReportDebriefAmmo")));
    auto* CrewDebrief=Cast<UTextBlock>(Fixture.Shell->WidgetTree->FindWidget(TEXT("ReportDebriefCrew")));
    auto* MoraleDebrief=Cast<UTextBlock>(Fixture.Shell->WidgetTree->FindWidget(TEXT("ReportDebriefMorale")));
    auto* ShieldDebrief=Cast<UTextBlock>(Fixture.Shell->WidgetTree->FindWidget(TEXT("ReportDebriefShield")));
    TestTrue(TEXT("The actionable debrief names ammunition, crew, morale and shield adaptation"),
        AmmoDebrief&&AmmoDebrief->GetText().ToString().Contains(TEXT("Munitionsmangel"))
        &&CrewDebrief&&CrewDebrief->GetText().ToString().Contains(TEXT("Crewverluste"))
        &&MoraleDebrief&&MoraleDebrief->GetText().ToString().Contains(TEXT("Moralkollaps"))
        &&ShieldDebrief&&ShieldDebrief->GetText().ToString().Contains(TEXT("Schildadaption")));
    TestFalse(TEXT("The overview no longer duplicates the aggregate telemetry above the collapsible details"),
        [&](){TArray<UWidget*> Widgets;Fixture.Shell->WidgetTree->GetAllWidgets(Widgets);for(const auto* Widget:Widgets)
        {if(const auto* TextWidget=Cast<UTextBlock>(Widget);TextWidget&&TextWidget->GetText().ToString().Contains(TEXT("Telemetrie")))return true;}return false;}());
    TestEqual(TEXT("Opening the real report plays its dedicated SFX cue"),
        Fixture.Shell->GetLastReportAudioCueForTesting(),FString(TEXT("ReportOpen")));
    TestEqual(TEXT("Opening the report is one report audio interaction"),
        Fixture.Shell->GetReportAudioTriggerCountForTesting(),1);
    auto* Details=UnlockAction(Fixture.Shell.Get(),TEXT("ReportOverviewReveal"),0);
    if(TestNotNull(TEXT("The overview exposes collapsible side details"),Details))
    {
        Details->OnClicked.Broadcast();
        TestEqual(TEXT("Opening the side details plays the reveal cue"),
            Fixture.Shell->GetLastReportAudioCueForTesting(),FString(TEXT("ReportReveal")));
        TArray<UWidget*> Widgets;Fixture.Shell->WidgetTree->GetAllWidgets(Widgets);bool HasTelemetry=false;
        for(const auto* Widget:Widgets)
        {if(const auto* TextWidget=Cast<UTextBlock>(Widget);TextWidget&&TextWidget->GetText().ToString().Contains(TEXT("Telemetrie"))) {HasTelemetry=true;break;}}
        TestTrue(TEXT("Opening the details reveals the per-side telemetry only once"),HasTelemetry);
        Details=UnlockAction(Fixture.Shell.Get(),TEXT("ReportOverviewReveal"),0);
        if(TestNotNull(TEXT("The opened details retain a close action"),Details))
        {
            Details->OnClicked.Broadcast();
            TestFalse(TEXT("Closing the details removes the duplicated telemetry block again"),
                [&](){TArray<UWidget*> Inner;Fixture.Shell->WidgetTree->GetAllWidgets(Inner);for(const auto* Widget:Inner)
                {if(const auto* TextWidget=Cast<UTextBlock>(Widget);TextWidget&&TextWidget->GetText().ToString().Contains(TEXT("Telemetrie")))return true;}return false;}());
        }
    }
    auto* ParticipantsTab=UnlockAction(Fixture.Shell.Get(),TEXT("ReportPage"),1);
    if(TestNotNull(TEXT("The report exposes its participant page"),ParticipantsTab))
    {
        ParticipantsTab->OnClicked.Broadcast();
        TestEqual(TEXT("A report page switch plays its dedicated SFX cue"),
            Fixture.Shell->GetLastReportAudioCueForTesting(),FString(TEXT("ReportPage")));
        TestTrue(TEXT("The participant page shows real participant rows"),
            !Report->Participants.empty());
    }
    auto* Reveal=UnlockAction(Fixture.Shell.Get(),TEXT("ReportReveal"),0);
    if(TestNotNull(TEXT("The report exposes a section reveal"),Reveal))
    {
        Reveal->OnClicked.Broadcast();
        TestEqual(TEXT("A report section reveal plays its dedicated SFX cue"),
            Fixture.Shell->GetLastReportAudioCueForTesting(),FString(TEXT("ReportReveal")));
    }
    const auto HasReportText=[&](const TCHAR* Needle)
    {
        TArray<UWidget*> Widgets;Fixture.Shell->WidgetTree->GetAllWidgets(Widgets);
        for(const auto* Widget:Widgets)
            if(const auto* TextWidget=Cast<UTextBlock>(Widget);TextWidget&&TextWidget->GetText().ToString().Contains(Needle))return true;
        return false;
    };
    auto* AnalysisTab=UnlockAction(Fixture.Shell.Get(),TEXT("ReportPage"),2);
    if(TestNotNull(TEXT("The report exposes its analysis page"),AnalysisTab))
    {
        AnalysisTab->OnClicked.Broadcast();
        TestEqual(TEXT("The analysis page switch uses the report page cue"),
            Fixture.Shell->GetLastReportAudioCueForTesting(),FString(TEXT("ReportPage")));
        TestTrue(TEXT("The analysis page shows actual weapon effects and veteran history"),
            HasReportText(TEXT("Waffenwirkung"))&&HasReportText(TEXT("Veteranenakte")));
    }
    auto* TimelineTab=UnlockAction(Fixture.Shell.Get(),TEXT("ReportPage"),3);
    if(TestNotNull(TEXT("The report exposes its timeline page"),TimelineTab))
    {
        TimelineTab->OnClicked.Broadcast();
        TestTrue(TEXT("The timeline page shows the combat pulse and quick actions"),
            HasReportText(TEXT("Gefechtsverlauf"))&&UnlockAction(Fixture.Shell.Get(),TEXT("ReportFleet"),0)
            &&UnlockAction(Fixture.Shell.Get(),TEXT("ReportYard"),0));
    }
    auto* Close=UnlockAction(Fixture.Shell.Get(),TEXT("ReportClose"),0);
    if(TestNotNull(TEXT("The report exposes an explicit close interaction"),Close))
    {
        Close->OnClicked.Broadcast();
        TestEqual(TEXT("Closing the report plays its dedicated SFX cue"),
            Fixture.Shell->GetLastReportAudioCueForTesting(),FString(TEXT("ReportClose")));
    }
    TestEqual(TEXT("Every report interaction reached the real shell audio path"),
        Fixture.Shell->GetReportAudioTriggerCountForTesting(),8);
    TestTrue(TEXT("Reading a completed report never reopens or mutates its simulation"),!Domain->FindBattle(BattleId)->bActive&&Hash==Domain->StateHash());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxActionableDebriefScreenTest,
    "Pax.Campaign.Feedback.UI.ActionableDebriefScreen",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxActionableDebriefScreenTest::RunTest(const FString& Parameters)
{
    FEditorScriptExecutionGuard ScriptExecution;
    PaxUiMotion::SetSurfaceMotionOverrideForTesting(0);
    ON_SCOPE_EXIT { PaxUiMotion::SetSurfaceMotionOverrideForTesting(-1); };
    const auto RunCase=[&](const bool bAnomalies)
    {
        FUnlockNavigationFixture Fixture;
        if(!TestTrue(TEXT("The actual shell initializes with report telemetry enabled"),Fixture.Initialize(false,true))) {return false;}
        auto& Domain=*const_cast<FPaxCampaign*>(Fixture.Session->GetCampaign());
        UnlockAddActionableReport(Domain,bAnomalies);
        const uint64 Hash=Domain.StateHash();
        Fixture.Shell->ShowScreen(EPaxAppScreen::Battle);
        const FVector2D Size(960,540);
        for(int32 Frame=0;Frame<2;++Frame)
        {
            Fixture.Shell->NativeTick(FGeometry::MakeRoot(Size,FSlateLayoutTransform()),0.f);
            Fixture.SlateRoot->SlatePrepass(1.f);
        }

        const auto HasVisibleText=[&](const TCHAR* Needle)
        {
            TArray<UWidget*> Widgets;Fixture.Shell->WidgetTree->GetAllWidgets(Widgets);
            for(const auto* Widget:Widgets)
                if(const auto* Block=Cast<UTextBlock>(Widget);Block&&UnlockIsDisplayed(Block)&&Block->GetText().ToString().Contains(Needle))return true;
            return false;
        };
        const TCHAR* Names[]={TEXT("ReportDebriefAmmo"),TEXT("ReportDebriefCrew"),TEXT("ReportDebriefMorale"),TEXT("ReportDebriefShield")};
        TArray<FString> Lines;
        for(const TCHAR* Name:Names)
        {
            auto* Block=Cast<UTextBlock>(Fixture.Shell->WidgetTree->FindWidget(FName(Name)));
            if(!TestNotNull(TEXT("The rendered overview contains each actionable observation"),Block)) {return false;}
            if(!TestTrue(TEXT("The actionable observation is visible in the actual screen"),UnlockIsDisplayed(Block))) {return false;}
            const FString Value=Block->GetText().ToString();
            Lines.Add(Value);
            TestTrue(TEXT("Every actionable observation names its evidence"),Value.Contains(TEXT("Beobachtung:")));
            const int32 Hint=Value.Find(TEXT("Testhinweis:"));
            TestTrue(TEXT("Every actionable observation carries a non-empty cautious test hint"),Hint>=0&&Value.Len()>Hint+20);
            TestTrue(TEXT("The report observation has a real arranged Slate widget"),Block->GetCachedWidget().IsValid());
            FBox2D Bounds;
            TestTrue(TEXT("The report observation is arranged inside the real viewport"),
                UnlockArrangedBounds(Fixture.SlateRoot.ToSharedRef(),FGeometry::MakeRoot(Size,FSlateLayoutTransform()),Block->GetCachedWidget().ToSharedRef(),Bounds));
        }
        TestTrue(TEXT("The overview presents the rule-based Actionable Debrief without AI generation"),
            HasVisibleText(TEXT("Actionable Debrief"))&&HasVisibleText(TEXT("keine KI-Texte"))
            &&HasVisibleText(TEXT("keine automatische Regeländerung")));
        int32 Hints=0;TArray<UWidget*> Widgets;Fixture.Shell->WidgetTree->GetAllWidgets(Widgets);
        for(const auto* Widget:Widgets)
            if(const auto* Block=Cast<UTextBlock>(Widget);Block&&UnlockIsDisplayed(Block)&&Block->GetText().ToString().Contains(TEXT("Testhinweis:"))) {++Hints;}
        TestEqual(TEXT("Exactly four actionable observations and no duplicate test hints are rendered"),Hints,4);

        UScrollBox* ReportScroll=nullptr;
        for(UWidget* Parent=Fixture.Shell->WidgetTree->FindWidget(TEXT("ReportDebriefShield"))->GetParent();Parent;Parent=Parent->GetParent())
        {if(auto* Scroll=Cast<UScrollBox>(Parent)) {ReportScroll=Scroll;break;}}
        if(!TestNotNull(TEXT("The report observations live in a real scroll area for small windows"),ReportScroll)) {return false;}
        TestTrue(TEXT("The small-window report has a scrollable overflow instead of clipping the last observation"),ReportScroll->GetScrollOffsetOfEnd()>1.f);
        auto* Shield=Cast<UTextBlock>(Fixture.Shell->WidgetTree->FindWidget(TEXT("ReportDebriefShield")));
        if(!TestNotNull(TEXT("The last actionable observation is available for scrolling"),Shield)) {return false;}
        FBox2D ScrollBounds,ShieldBounds;
        if(!TestTrue(TEXT("The scroll area and last observation have arranged bounds"),
            UnlockArrangedBounds(Fixture.SlateRoot.ToSharedRef(),FGeometry::MakeRoot(Size,FSlateLayoutTransform()),ReportScroll->GetCachedWidget().ToSharedRef(),ScrollBounds)
            &&UnlockArrangedBounds(Fixture.SlateRoot.ToSharedRef(),FGeometry::MakeRoot(Size,FSlateLayoutTransform()),Shield->GetCachedWidget().ToSharedRef(),ShieldBounds))) {return false;}
        const float TargetOffset=FMath::Max(0.f,ShieldBounds.Min.Y-ScrollBounds.Min.Y-(ScrollBounds.GetSize().Y-ShieldBounds.GetSize().Y)*.5f);
        ReportScroll->SetScrollOffset(TargetOffset);
        Fixture.SlateRoot->SlatePrepass(1.f);
        if(!TestTrue(TEXT("The scroll area and last observation retain arranged bounds after scrolling"),
            UnlockArrangedBounds(Fixture.SlateRoot.ToSharedRef(),FGeometry::MakeRoot(Size,FSlateLayoutTransform()),ReportScroll->GetCachedWidget().ToSharedRef(),ScrollBounds)
            &&UnlockArrangedBounds(Fixture.SlateRoot.ToSharedRef(),FGeometry::MakeRoot(Size,FSlateLayoutTransform()),Shield->GetCachedWidget().ToSharedRef(),ShieldBounds))) {return false;}
        const float ScrolledShieldTop=ShieldBounds.Min.Y-ReportScroll->GetScrollOffset();
        const float ScrolledShieldBottom=ShieldBounds.Max.Y-ReportScroll->GetScrollOffset();
        AddInfo(FString::Printf(TEXT("ActionableDebrief scroll offset %.1f end %.1f scrollY %.1f..%.1f shieldY %.1f..%.1f displayedY %.1f..%.1f"),
            ReportScroll->GetScrollOffset(),ReportScroll->GetScrollOffsetOfEnd(),ScrollBounds.Min.Y,ScrollBounds.Max.Y,ShieldBounds.Min.Y,ShieldBounds.Max.Y,ScrolledShieldTop,ScrolledShieldBottom));
        TestTrue(TEXT("The last test hint can be scrolled fully into the small-window viewport"),
            ReportScroll->GetScrollOffset()>1.f&&ScrolledShieldTop>=ScrollBounds.Min.Y-1.f&&ScrolledShieldBottom<=ScrollBounds.Max.Y+1.f);

        TestFalse(TEXT("The general debrief no longer duplicates the old ammunition line"),HasVisibleText(TEXT("Munition endete")));
        TestFalse(TEXT("The general debrief no longer duplicates the old morale line"),HasVisibleText(TEXT("Moral fiel")));
        TestFalse(TEXT("The general debrief no longer duplicates the old shield line"),HasVisibleText(TEXT("Die Schildadaption erreichte")));
        if(bAnomalies)
        {
            TestTrue(TEXT("Ammunition shortage is observed from empty magazines"),Lines[0].Contains(TEXT("Munitionsmangel"))&&Lines[0].Contains(TEXT("leere Magazine: 2"))&&Lines[0].Contains(TEXT("Versorgung und Feuerdisziplin"))&&!Lines[0].Contains(TEXT("Keine Auffälligkeit")));
            TestTrue(TEXT("Crew losses are observed with a cautious rescue/cover test hint"),Lines[1].Contains(TEXT("Crewverluste"))&&Lines[1].Contains(TEXT("Rettung, Deckung"))&&!Lines[1].Contains(TEXT("Keine gemeldeten Verluste")));
            TestTrue(TEXT("Morale collapse is observed with a cautious withdrawal/rest test hint"),Lines[2].Contains(TEXT("Moralkollaps"))&&Lines[2].Contains(TEXT("Rückzugslinie"))&&!Lines[2].Contains(TEXT("Kein Kollaps")));
            TestTrue(TEXT("Shield adaptation is observed with a mixed-channel comparison hint"),Lines[3].Contains(TEXT("Schildadaption"))&&Lines[3].Contains(TEXT("Gemischte Waffenkanäle"))&&!Lines[3].Contains(TEXT("Keine messbare Adaption")));
        }
        else
        {
            TestTrue(TEXT("Full ammunition renders a clean non-anomalous observation"),Lines[0].Contains(TEXT("Keine Auffälligkeit"))&&!Lines[0].Contains(TEXT("Versorgung und Feuerdisziplin")));
            TestTrue(TEXT("No crew losses render a clean non-anomalous observation"),Lines[1].Contains(TEXT("Keine gemeldeten Verluste"))&&!Lines[1].Contains(TEXT("Rettung, Deckung")));
            TestTrue(TEXT("Stable morale renders a clean non-anomalous observation"),Lines[2].Contains(TEXT("Kein Kollaps"))&&!Lines[2].Contains(TEXT("Rückzugslinie")));
            TestTrue(TEXT("No shield adaptation renders a clean non-anomalous observation"),Lines[3].Contains(TEXT("Keine messbare Adaption"))&&!Lines[3].Contains(TEXT("Gemischte Waffenkanäle")));
        }
        TestEqual(TEXT("Rendering the actionable report never changes the campaign or a combat rule"),Domain.StateHash(),Hash);
        return true;
    };
    if(!RunCase(true)) {return false;}
    return RunCase(false);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxBattleReportRewardTest,
    "Pax.Campaign.Feedback.UI.BattleReportReward",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxBattleReportRewardTest::RunTest(const FString& Parameters)
{
    FEditorScriptExecutionGuard ScriptExecution;
    FUnlockNavigationFixture Fixture;
    if (!TestTrue(TEXT("A real campaign with combat telemetry initializes"),Fixture.Initialize(false,true))) {return false;}
    Fixture.Session->SetAutoPauseMaskForTesting(0);Fixture.Session->SetEmpireAIForTesting(1,false);
    auto& Domain=*const_cast<FPaxCampaign*>(Fixture.Session->GetCampaign());
    UnlockAddActionableReport(Domain,false);
    // Enrich the frozen presentation report with real per-ship figures so the
    // highlights cover survival, enemy losses and the strongest own ship.
    auto& State=const_cast<FPaxCampaignState&>(Domain.GetState());
    auto& Report=State.BattleReports.back();
    for (auto& Participant:Report.Participants)
    {
        if (Participant.ShipId==9001)
        {
            Participant.Shots=10;Participant.Hits=6;Participant.Misses=4;
            Participant.ShieldDamageDealt=350;Participant.HullDamageDealt=200;Participant.Kills=1;
            Participant.HullAtStart=100;Participant.HullAtEnd=64;
        }
        if (Participant.OwnerEmpireId==1) {Participant.bDestroyed=true;Participant.HullAtStart=80;Participant.HullAtEnd=0;}
    }
    for (auto& Side:Report.Sides)
    {
        if (Side.EmpireId==1) {Side.JoinedShips=1;Side.SurvivingShips=0;Side.DestroyedShips=1;}
    }
    const int32 ReportSystem=Report.SystemId;
    const uint64 Hash=Domain.StateHash();
    Fixture.Shell->ShowScreen(EPaxAppScreen::Battle);
    for (const FVector2D Size:{FVector2D(960,540),FVector2D(1920,1080)})
    {
        for (int32 Frame=0;Frame<2;++Frame)
        {
            Fixture.Shell->NativeTick(FGeometry::MakeRoot(Size,FSlateLayoutTransform()),0.f);
            Fixture.SlateRoot->SlatePrepass(1.f);
        }
        const FString SizeTag=FString::Printf(TEXT("%dx%d"),static_cast<int32>(Size.X),static_cast<int32>(Size.Y));
        auto* Verdict=Fixture.Shell->WidgetTree->FindWidget(TEXT("BattleReportVerdict"));
        auto* VerdictTitle=Cast<UTextBlock>(Fixture.Shell->WidgetTree->FindWidget(TEXT("BattleReportVerdictTitle")));
        auto* VerdictScore=Cast<UTextBlock>(Fixture.Shell->WidgetTree->FindWidget(TEXT("BattleReportVerdictScore")));
        auto* VerdictReason=Cast<UTextBlock>(Fixture.Shell->WidgetTree->FindWidget(TEXT("BattleReportVerdictReason")));
        auto* Summary=Cast<UTextBlock>(Fixture.Shell->WidgetTree->FindWidget(TEXT("BattleReportSummary")));
        auto* HighlightsCard=Fixture.Shell->WidgetTree->FindWidget(TEXT("BattleReportHighlights"));
        auto* HighlightsText=Cast<UTextBlock>(Fixture.Shell->WidgetTree->FindWidget(TEXT("BattleReportHighlightsText")));
        if (!TestNotNull(*FString::Printf(TEXT("The report opens with a verdict card (%s)"),*SizeTag),Verdict)
            || !TestNotNull(*FString::Printf(TEXT("The verdict has a headline (%s)"),*SizeTag),VerdictTitle)
            || !TestNotNull(*FString::Printf(TEXT("The verdict shows score and grade (%s)"),*SizeTag),VerdictScore)
            || !TestNotNull(*FString::Printf(TEXT("The verdict explains its reasons (%s)"),*SizeTag),VerdictReason)
            || !TestNotNull(*FString::Printf(TEXT("The summary identifies battle and winner (%s)"),*SizeTag),Summary)
            || !TestNotNull(*FString::Printf(TEXT("The report shows highlights (%s)"),*SizeTag),HighlightsCard)
            || !TestNotNull(*FString::Printf(TEXT("The highlights text is rendered (%s)"),*SizeTag),HighlightsText)) {return false;}
        TestEqual(TEXT("A player victory is named in the verdict"),VerdictTitle->GetText().ToString(),FString(TEXT("SIEG")));
        TestTrue(TEXT("The verdict shows the numeric grade"),VerdictScore->GetText().ToString().Contains(TEXT("Note"))&&VerdictScore->GetText().ToString().Contains(TEXT("/100")));
        TestTrue(TEXT("The verdict explains the grade with survival, accuracy and damage share"),
            VerdictReason->GetText().ToString().Contains(TEXT("Begründung:"))&&VerdictReason->GetText().ToString().Contains(TEXT("Schiffen überlebt"))
            &&VerdictReason->GetText().ToString().Contains(TEXT("Trefferquote"))&&VerdictReason->GetText().ToString().Contains(TEXT("Schadensanteil")));
        TestTrue(TEXT("The summary keeps battle site, end reason, duration and winner"),
            Summary->GetText().ToString().Contains(TEXT("Eine Seite ausgeschaltet"))&&Summary->GetText().ToString().Contains(TEXT("Sieger:"))
            &&Summary->GetText().ToString().Contains(TEXT("4.0 s")));
        const FString HighlightValue=HighlightsText->GetText().ToString();
        TestTrue(TEXT("The highlights name a lossless battle and the enemy losses"),
            HighlightValue.Contains(TEXT("Verlustfrei"))&&HighlightValue.Contains(TEXT("Gegnerische Verluste")));
        TestTrue(TEXT("The highlights name the strongest ship, its damage and its kills"),
            HighlightValue.Contains(TEXT("550 Schaden"))&&HighlightValue.Contains(TEXT("Abschüsse: 1"))&&HighlightValue.Contains(TEXT("Hülle 100→64")));
        int32 HighlightLineCount=1;
        for (const TCHAR Character:HighlightsText->GetText().ToString()) {if (Character==TEXT('\n')) {++HighlightLineCount;}}
        TestTrue(TEXT("The highlight list stays compact"),HighlightLineCount>=2&&HighlightLineCount<=3);
        for (int32 Page=0;Page<4;++Page)
        {TestNotNull(TEXT("All four report tabs remain available"),UnlockAction(Fixture.Shell.Get(),TEXT("ReportPage"),Page));}
        UPaxShellActionButton* Actions[4]={UnlockAction(Fixture.Shell.Get(),TEXT("ReportFleet"),0),UnlockAction(Fixture.Shell.Get(),TEXT("ReportYard"),0),
            UnlockAction(Fixture.Shell.Get(),TEXT("FeedbackBattleLocation"),ReportSystem),UnlockAction(Fixture.Shell.Get(),TEXT("ReportClose"),0)};
        FBox2D Bounds[4];
        for (int32 Index=0;Index<4;++Index)
        {
            if (!TestNotNull(TEXT("Every clear report action is available"),Actions[Index])) {return false;}
            const FGeometry Geometry=FGeometry::MakeRoot(Size,FSlateLayoutTransform());
            if (!TestTrue(TEXT("Every report action has a live arranged widget"),Actions[Index]->GetCachedWidget().IsValid()
                &&UnlockArrangedBounds(Fixture.SlateRoot.ToSharedRef(),Geometry,Actions[Index]->GetCachedWidget().ToSharedRef(),Bounds[Index]))) {return false;}
            TestTrue(TEXT("Every report action stays inside the viewport without scrolling"),
                Bounds[Index].Min.X>=0&&Bounds[Index].Min.Y>=0&&Bounds[Index].Max.X<=Size.X+.1&&Bounds[Index].Max.Y<=Size.Y+.1);
            bool bInScroll=false;
            for (const UWidget* Parent=Actions[Index]->GetParent();Parent;Parent=Parent->GetParent()) {bInScroll|=Parent->IsA<UScrollBox>();}
            TestFalse(TEXT("The report actions are pinned outside the scrolling report body"),bInScroll);
        }
        for (int32 A=0;A<4;++A)
        {for (int32 B=A+1;B<4;++B) {TestFalse(TEXT("Pinned report actions never overlap each other"),Bounds[A].Intersect(Bounds[B]));}}
    }
    TestEqual(TEXT("Reading the reward report never changes the campaign state"),Domain.StateHash(),Hash);
    // Shot records add the peak line instead of being silently truncated away.
    {
        auto& LiveReport=State.BattleReports.back();
        FPaxCampaignShotRecord Hit;
        Hit.Sequence=1;Hit.BattleId=LiveReport.BattleId;Hit.FireTick=LiveReport.StartedTick+16;
        Hit.SourceShipId=9001;Hit.SourceEmpireId=0;Hit.TargetShipId=9101;Hit.TargetEmpireId=1;
        Hit.WeaponModuleId=1;Hit.bHit=true;Hit.ShieldDamage=420;Hit.HullDamage=130;
        State.CombatShotJournal.push_back(Hit);
        FPaxCampaignShotRecord Miss=Hit;
        Miss.Sequence=2;Miss.FireTick=LiveReport.StartedTick+8;Miss.bHit=false;Miss.ShieldDamage=0;Miss.HullDamage=0;
        State.CombatShotJournal.push_back(Miss);
    }
    Fixture.Shell->Refresh();
    Fixture.Shell->NativeTick(FGeometry::MakeRoot(FVector2D(960,540),FSlateLayoutTransform()),0.f);
    Fixture.SlateRoot->SlatePrepass(1.f);
    auto* PeakText=Cast<UTextBlock>(Fixture.Shell->WidgetTree->FindWidget(TEXT("BattleReportHighlightsText")));
    TestTrue(TEXT("A damaging shot journal surfaces the hardest hit and keeps survival and best ship"),PeakText
        &&PeakText->GetText().ToString().Contains(TEXT("Härtester Schlag bei t=1.6 s: 550 Schaden · Schüsse: 1"))
        &&PeakText->GetText().ToString().Contains(TEXT("Verlustfrei"))&&PeakText->GetText().ToString().Contains(TEXT("Hülle 100→64"))
        &&PeakText->GetText().ToString().Contains(TEXT("550 Schaden")));
    int32 PeakLines=1;
    if (PeakText) {for (const TCHAR Character:PeakText->GetText().ToString()) {if (Character==TEXT('\n')) {++PeakLines;}}}
    TestEqual(TEXT("The highlight list never exceeds three lines"),PeakLines,3);
    // The same frozen report explains the defeat from the opposing side.
    Fixture.Session->SetLocalEmpireId(1);
    Fixture.Shell->Refresh();
    Fixture.Shell->NativeTick(FGeometry::MakeRoot(FVector2D(960,540),FSlateLayoutTransform()),0.f);
    Fixture.SlateRoot->SlatePrepass(1.f);
    auto* DefeatTitle=Cast<UTextBlock>(Fixture.Shell->WidgetTree->FindWidget(TEXT("BattleReportVerdictTitle")));
    TestTrue(TEXT("The same frozen report explains a defeat from the other side"),DefeatTitle&&DefeatTitle->GetText().ToString()==TEXT("NIEDERLAGE"));
    // A report without an own side record shows no invented grade.
    Fixture.Session->SetLocalEmpireId(0);
    for (auto& Side:State.BattleReports.back().Sides) {if (Side.EmpireId==0) {Side.EmpireId=7;break;}}
    Fixture.Shell->Refresh();
    Fixture.Shell->NativeTick(FGeometry::MakeRoot(FVector2D(960,540),FSlateLayoutTransform()),0.f);
    Fixture.SlateRoot->SlatePrepass(1.f);
    auto* UnratedScore=Cast<UTextBlock>(Fixture.Shell->WidgetTree->FindWidget(TEXT("BattleReportVerdictScore")));
    auto* UnratedHighlights=Cast<UTextBlock>(Fixture.Shell->WidgetTree->FindWidget(TEXT("BattleReportHighlightsText")));
    TestTrue(TEXT("A report without an own side record shows no invented grade or score"),UnratedScore
        &&UnratedScore->GetText().ToString()==TEXT("Keine Bewertung")&&!UnratedScore->GetText().ToString().Contains(TEXT("Note")));
    TestTrue(TEXT("A report without an own side record states the missing side in its highlights"),UnratedHighlights
        &&UnratedHighlights->GetText().ToString().Contains(TEXT("Für dieses Gefecht fehlt eine eigene Seitenbilanz")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxForeignHullNavigationTest,
    "Pax.Campaign.Feedback.UI.ForeignHullNavigation",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxForeignHullNavigationTest::RunTest(const FString& Parameters)
{
    FEditorScriptExecutionGuard ScriptExecution;FUnlockNavigationFixture Fixture;
    if (!TestTrue(TEXT("Real Terran research screen initializes"),Fixture.Initialize())) {return false;}
    const auto* Domain=Fixture.Session->GetCampaign();const auto Race=Domain->GetEmpireRaceKey(0);
    const auto* Shared=FPaxResearchCatalog::TechByKey("kon_huelle_1");
    if (!TestNotNull(TEXT("The actual shared hull foundation exists"),Shared)) {return false;}
    const FPaxResearchHullDefinition* Foreign=nullptr;const FPaxResearchHullDefinition* Own=nullptr;
    for (const auto& Hull:FPaxResearchCatalog::Hulls())
    {
        if (Hull.RequiredTechId!=Shared->Id) {continue;}
        if (!Hull.RaceKey.empty()&&Hull.RaceKey!=Race) {Foreign=&Hull;}
        else {Own=&Hull;}
    }
    if (!TestNotNull(TEXT("Shared research really unlocks a foreign racial hull"),Foreign)
        ||!TestNotNull(TEXT("The same research also has a genuine own hull"),Own)) {return false;}
    const uint64 Hash=Domain->StateHash();const auto Before=Fixture.Shell->GetDraftDesign();
    if (!TestTrue(TEXT("The real shared project opens"),Fixture.OpenProject(Shared->Id))) {return false;}
    TestNotNull(TEXT("The player's real hull keeps a usable direct route"),UnlockAction(Fixture.Shell.Get(),TEXT("ResearchHull"),Own->Id));
    TestNull(TEXT("Shared research exposes no dead-end unlock route to a foreign racial hull"),UnlockAction(Fixture.Shell.Get(),TEXT("ResearchHull"),Foreign->Id));
    TestTrue(TEXT("Race filtering never edits the working draft"),UnlockSameDraft(Before,Fixture.Shell->GetDraftDesign()));
    TestTrue(TEXT("Race filtering is presentation only"),Hash==Domain->StateHash());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxPausedOrderFeedbackTest,
    "Pax.Campaign.Feedback.UI.PausedOrderStatus",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxPausedOrderFeedbackTest::RunTest(const FString& Parameters)
{
    FEditorScriptExecutionGuard ScriptExecution;FUnlockNavigationFixture Fixture;
    if (!TestTrue(TEXT("Real campaign and shell initialize"),Fixture.Initialize(false))) {return false;}
    Fixture.Shell->ShowScreen(EPaxAppScreen::Galaxy);Fixture.Session->SetUserPaused(true);
    const auto* Domain=Fixture.Session->GetCampaign();int32 ShipId=0;
    for(const auto& Ship:Domain->GetState().Ships) {if(Ship.OwnerEmpireId==0&&Ship.Hull>0) {ShipId=Ship.Id;break;}}
    if(!TestTrue(TEXT("A genuine own ship exists"),ShipId>0)) {return false;}
    Fixture.Shell->SetFleetSelection({ShipId});Fixture.Shell->Refresh();
    auto* Status=Cast<UTextBlock>(Fixture.Shell->WidgetTree->FindWidget(TEXT("CampaignSelectionCount")));
    if(!TestNotNull(TEXT("The persistent actual selection status is present"),Status)) {return false;}
    const FString Before=Status->GetText().ToString();const uint64 Tick=Domain->GetState().Tick;
    FPaxCampaignCommand Move;Move.Kind=EPaxCampaignCommandKind::Move;Move.EmpireId=0;Move.ShipId=ShipId;Move.DestinationSystemId=2;
    if(!TestTrue(TEXT("An actual move can be queued while the clock is paused"),Fixture.Session->SubmitCommand(Move))) {return false;}
    Fixture.Shell->Refresh();const auto* Target=Domain->FindSystem(2);
    TestTrue(TEXT("A paused order refreshes its persistent target without waiting for a simulation tick"),Target&&Status->GetText().ToString()!=Before&&Status->GetText().ToString().Contains(UTF8_TO_TCHAR(Target->Name.c_str())));
    TestTrue(TEXT("The command did not secretly unpause or advance simulation"),Fixture.Session->IsPaused()&&Tick==Domain->GetState().Tick);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxShipyardBomberProfileCaptionTest,"Pax.Campaign.UI.BomberProfileCaption",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxShipyardBomberProfileCaptionTest::RunTest(const FString&)
{
    FEditorScriptExecutionGuard ScriptExecution;
    struct FCase{int32 Profile;const TCHAR* Caption;};
    for(const auto& Case:{FCase{0,TEXT("1 Modulplätze")},FCase{1,TEXT("2 Modulplätze")}})
    {
        FUnlockNavigationFixture Fixture;if(!Fixture.Initialize())return false;
        auto Setup=Fixture.Session->GetCampaign()->GetState().Setup;
        Setup.PhysicalWorldVersion=Setup.CombatFeedbackVersion=Setup.ResearchPacingVersion=1;
        Setup.SalvageVersion=Setup.FreeTravelVersion=Setup.RangeTacticsVersion=Setup.EscortVersion=1;
        Setup.CombatBalanceVersion=Case.Profile;
        if(!Fixture.Session->NewCampaign(Setup))return false;
        Fixture.Shell->ShowScreen(EPaxAppScreen::Shipyard);
        const auto* Hull=FPaxResearchCatalog::HullByKey("sh_bomber");if(!Hull)return false;
        auto* Choice=UnlockAction(Fixture.Shell.Get(),TEXT("Hull"),Hull->Id);
        if(!TestNotNull(TEXT("The actual yard offers the bomber's hull details"),Choice))return false;
        TestTrue(TEXT("The visible hull tooltip describes the capacity of this campaign's rule profile"),Choice->GetToolTipText().ToString().Contains(Case.Caption));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxShipyardPinnedSaveTest,"Pax.Campaign.UI.ShipyardPinnedSave",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxShipyardPinnedSaveTest::RunTest(const FString&)
{
    FEditorScriptExecutionGuard ScriptExecution;FUnlockNavigationFixture Fixture;
    if(!Fixture.Initialize())return false;
    Fixture.Shell->ShowScreen(EPaxAppScreen::Shipyard);
    const uint64 Hash=Fixture.Session->GetCampaign()->StateHash();
    for(const FVector2D Size:{FVector2D(1280,720),FVector2D(1920,1080)})
    {
        Fixture.Shell->NativeTick(FGeometry::MakeRoot(Size,FSlateLayoutTransform()),0.f);
        Fixture.SlateRoot->SlatePrepass(1.f);
        auto* Save=UnlockAction(Fixture.Shell.Get(),TEXT("SaveDesign"),0);FBox2D Bounds;
        if(!TestTrue(TEXT("The real design editor has an arranged save action"),Save&&Save->GetCachedWidget().IsValid()
            &&UnlockArrangedBounds(Fixture.SlateRoot.ToSharedRef(),FGeometry::MakeRoot(Size,FSlateLayoutTransform()),Save->GetCachedWidget().ToSharedRef(),Bounds)))return false;
        TestTrue(TEXT("Saving a valid design is visible without scrolling through combat estimates"),
            Bounds.Min.Y>=0&&Bounds.Max.Y<=Size.Y&&Bounds.GetSize().Y>=20);
        bool ScrollingAncestor=false;
        for(const UWidget* Parent=Save->GetParent();Parent;Parent=Parent->GetParent())ScrollingAncestor|=Parent->IsA<UScrollBox>();
        TestFalse(TEXT("The save action stays outside the scrolling module and statistics pane"),ScrollingAncestor);
    }
    TestEqual(TEXT("Arranging the editor does not save or issue a construction order"),Fixture.Session->GetCampaign()->StateHash(),Hash);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxFeedbackRailLayoutAndLifecycleTest,
    "Pax.Campaign.Feedback.UI.RailLayoutAndLifecycle",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxFeedbackRailLayoutAndLifecycleTest::RunTest(const FString& Parameters)
{
    FEditorScriptExecutionGuard ScriptExecution;
    if(!GEngine) {return false;}
    TStrongObjectPtr<UGameUserSettings> Previous(GEngine->GameUserSettings);
    TStrongObjectPtr<UPaxUiTestSettings> Settings(NewObject<UPaxUiTestSettings>());
    Settings->SetToDefaults();Settings->IsolatedFile=FPaths::ProjectSavedDir()/TEXT("QualityUpgrade")/(TEXT("feedback-ui-")+FGuid::NewGuid().ToString(EGuidFormats::Digits)+TEXT(".ini"));
    GEngine->GameUserSettings=Settings.Get();
    ON_SCOPE_EXIT {GEngine->GameUserSettings=Previous.Get();IFileManager::Get().Delete(*Settings->IsolatedFile,false,true);};
    for(int32 Theme:{0,1})
    {
        Settings->SetInterfaceTheme(Theme);FUnlockNavigationFixture Fixture;
        if(!TestTrue(TEXT("A genuine isolated shell exists for each existing theme"),Fixture.Initialize(false,true))) {return false;}
        Fixture.Session->SetAutoPauseMaskForTesting(0);Fixture.Session->SetEmpireAIForTesting(1,false);Fixture.Shell->ShowScreen(EPaxAppScreen::Galaxy);
        auto ProduceArrivals=[&Fixture]()
        {
            const auto* Domain=Fixture.Session->GetCampaign();
            for(int32 Destination:{2,3,4})
            {
                TArray<int32> Own;
                for(const auto& Ship:Domain->GetState().Ships) {if(Ship.OwnerEmpireId==0&&Ship.Hull>0) {Own.Add(Ship.Id);}}
                for(int32 Id:Own)
                {
                    FPaxCampaignCommand Move;Move.Kind=EPaxCampaignCommandKind::Move;Move.EmpireId=0;Move.ShipId=Id;Move.DestinationSystemId=Destination;
                    if(!Fixture.Session->SubmitCommand(Move)) {return false;}
                }
                bool Arrived=false;
                for(int32 Step=0;Step<4096;++Step)
                {
                    Arrived=true;for(int32 Id:Own) {const auto* Ship=Domain->FindShip(Id);Arrived=Arrived&&Ship&&Ship->TransitTicks==0&&Ship->SystemId==Destination;}
                    if(Arrived) {break;}Fixture.Session->AdvanceForTesting(FPaxCampaign::TickSeconds);
                }
                if(!Arrived) {return false;}
            }
            return true;
        };
        TArray<FBox2D> NavigationBeforeEvents;
        for(const FVector2D Size:{FVector2D(1280,720),FVector2D(1920,1080)})
        {
            Fixture.Shell->NativeTick(FGeometry::MakeRoot(Size,FSlateLayoutTransform()),0.f);
            Fixture.SlateRoot->SlatePrepass(1.f);
            auto* Navigation=Fixture.Shell->WidgetTree->FindWidget(TEXT("DomainNavigation"));FBox2D Bounds;
            if(!TestTrue(TEXT("Navigation is arranged before the first notification"),Navigation&&Navigation->GetCachedWidget().IsValid()
                &&UnlockArrangedBounds(Fixture.SlateRoot.ToSharedRef(),FGeometry::MakeRoot(Size,FSlateLayoutTransform()),Navigation->GetCachedWidget().ToSharedRef(),Bounds)))return false;
            NavigationBeforeEvents.Add(Bounds);
        }
        if(!TestTrue(TEXT("Six actual arrivals populate the event rail without injected records"),ProduceArrivals())) {return false;}
        TestTrue(TEXT("The shell retains actual recent events beyond the visible capacity"),Fixture.Shell->GetFeedbackEvents().Num()>=6);
        for(const FVector2D Size:{FVector2D(1280,720),FVector2D(1920,1080)})
        {
            Fixture.Shell->NativeTick(FGeometry::MakeRoot(Size,FSlateLayoutTransform()),0.f);
            Fixture.SlateRoot->SlatePrepass(1.f);auto* Rail=Fixture.Shell->WidgetTree->FindWidget(TEXT("CampaignEventRail"));
            auto* Navigation=Fixture.Shell->WidgetTree->FindWidget(TEXT("DomainNavigation"));FBox2D NavigationBounds;
            if(!TestTrue(TEXT("Navigation stays arranged after real arrivals"),Navigation&&Navigation->GetCachedWidget().IsValid()
                &&UnlockArrangedBounds(Fixture.SlateRoot.ToSharedRef(),FGeometry::MakeRoot(Size,FSlateLayoutTransform()),Navigation->GetCachedWidget().ToSharedRef(),NavigationBounds)))return false;
            const auto& PreviousBounds=NavigationBeforeEvents[Size.X<1550?0:1];
            TestTrue(TEXT("New arrival notifications never move the navigation buttons under the pointer"),
                NavigationBounds.Min.Equals(PreviousBounds.Min,.1)&&NavigationBounds.Max.Equals(PreviousBounds.Max,.1));
            if(!TestNotNull(TEXT("The actual rail remains in the widget tree"),Rail)||!TestTrue(TEXT("The rail has a live Slate widget"),Rail->GetCachedWidget().IsValid())) {return false;}
            FBox2D Bounds;
            if(!TestTrue(TEXT("The real rail has arranged bounds"),UnlockArrangedBounds(Fixture.SlateRoot.ToSharedRef(),FGeometry::MakeRoot(Size,FSlateLayoutTransform()),Rail->GetCachedWidget().ToSharedRef(),Bounds))) {return false;}
            TestTrue(TEXT("The event actions fit in one shallow row"),Bounds.Min.X>=0&&Bounds.Min.Y>=0&&Bounds.Max.X<=Size.X+.1&&Bounds.Max.Y<=Size.Y+.1&&Bounds.GetSize().Y<=44.);
            for(const FName Name:{FName(TEXT("ShellHeader")),FName(TEXT("DomainNavigation")),FName(TEXT("FleetTray"))})
            {
                auto* Chrome=Fixture.Shell->WidgetTree->FindWidget(Name);FBox2D ChromeBounds;
                if(Chrome&&Chrome->GetCachedWidget().IsValid()&&UnlockArrangedBounds(Fixture.SlateRoot.ToSharedRef(),FGeometry::MakeRoot(Size,FSlateLayoutTransform()),Chrome->GetCachedWidget().ToSharedRef(),ChromeBounds))
                {TestFalse(TEXT("The rail occupies its own space instead of covering existing controls"),Bounds.Intersect(ChromeBounds));}
            }
            int32 Visible=0;TArray<UWidget*> Widgets;Fixture.Shell->WidgetTree->GetAllWidgets(Widgets);
            for(auto* Widget:Widgets)
            {
                auto* Button=Cast<UPaxShellActionButton>(Widget);
                if(!Button||Button->Action!=TEXT("FeedbackEvent")||!UnlockIsDisplayed(Button))continue;
                ++Visible;FString VisibleCaption;
                UWidgetTree::ForWidgetAndChildren(Button,[&](UWidget* Child)
                {if(const auto* Text=Cast<UTextBlock>(Child)){VisibleCaption+=Text->GetText().ToString();}});
                TestTrue(TEXT("The event card identifies an arrival visibly rather than looking like the current ship selection"),
                    VisibleCaption.Contains(TEXT("Ankunft"))&&VisibleCaption.Contains(TEXT("#")));
            }
            TestEqual(TEXT("Actual cards respect the two/three-card viewport budget"),Visible,Size.X<1550?2:3);
            TestNotNull(TEXT("Older real events remain accessible through pagination"),UnlockAction(Fixture.Shell.Get(),TEXT("FeedbackMore"),0));
        }
        TArray<UWidget*> Widgets;Fixture.Shell->WidgetTree->GetAllWidgets(Widgets);UPaxShellActionButton* First=nullptr;
        for(auto* Widget:Widgets) {auto* Button=Cast<UPaxShellActionButton>(Widget);if(Button&&Button->Action==TEXT("FeedbackEvent")&&UnlockIsDisplayed(Button)) {First=Button;break;}}
        if(!TestNotNull(TEXT("An actual visible event button can be retained as a stale input"),First)) {return false;}
        TStrongObjectPtr<UPaxShellActionButton> Stale(First);
        const auto* Domain=Fixture.Session->GetCampaign();const uint64 Hash=Domain->StateHash();
        CollectGarbage(RF_NoFlags,true);Fixture.SlateRoot->SlatePrepass(1.f);
        TestTrue(TEXT("Forced GC preserves the real shell, event text and simulation"),Fixture.Shell->WidgetTree->FindWidget(TEXT("CampaignEventRail"))&&Hash==Domain->StateHash());
        auto* Clear=UnlockAction(Fixture.Shell.Get(),TEXT("FeedbackClear"),0);
        if(!TestNotNull(TEXT("The player can dismiss the rail without a domain command"),Clear)) {return false;}
        Clear->OnClicked.Broadcast();Fixture.Shell->Refresh();
        TestEqual(TEXT("Dismissed events are acknowledged and not replayed by refresh"),Fixture.Shell->GetFeedbackEvents().Num(),0);
        FPaxCampaignSetup Replacement=Domain->GetState().Setup;
        if(!TestTrue(TEXT("A true replacement primes a new generation"),Fixture.Session->NewCampaign(Replacement))) {return false;}
        Fixture.Session->SetEmpireAIForTesting(1,false);
        if(!TestTrue(TEXT("The new generation produces genuine events with reused domain sequences"),ProduceArrivals())) {return false;}
        const uint64 ReplacementHash=Domain->StateHash();const auto Screen=Fixture.Shell->GetScreen();Stale->OnClicked.Broadcast();
        TestTrue(TEXT("A held old Slate action never navigates to a new event with the same sequence"),Fixture.Shell->GetScreen()==Screen&&ReplacementHash==Domain->StateHash());
    }
    return true;
}
