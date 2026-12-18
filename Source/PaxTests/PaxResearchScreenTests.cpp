#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "PaxResearchViewModel.h"
#include "Engine/GameInstance.h"
#include "Blueprint/WidgetTree.h"
#include "Components/EditableTextBox.h"
#include "Components/VerticalBox.h"
#include "Components/WidgetSwitcher.h"
#include "Components/TextBlock.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxResearchGraphWidget.h"
#include "PaxShellActionButton.h"
#include "Widgets/SWidget.h"
#include "HAL/PlatformTime.h"
#include "Layout/ArrangedChildren.h"
#include "Layout/Geometry.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxResearchDependencyGraphTest, "Pax.Campaign.UI.ResearchDependencyGraph",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxResearchDependencyGraphTest::RunTest(const FString&)
{
    const auto& Technologies = FPaxResearchCatalog::Technologies();
    const auto Graph = FPaxResearchViewModel::BuildGraph(Technologies, FPaxResearchCatalog::Lines());
    TMap<int32, int32> Columns;
    TSet<FIntPoint> Occupied;
    for (const auto& Node : Graph.Nodes)
    {
        const FIntPoint Position(Node.Column, Node.Row);
        TestFalse(TEXT("No two projects occupy the same canvas position"), Occupied.Contains(Position));
        Occupied.Add(Position);
        Columns.Add(Node.TechId, Node.Column);
    }
    TestEqual(TEXT("Every canonical project appears once"), Columns.Num(), static_cast<int32>(Technologies.size()));
    TSet<FIntPoint> Requirements;
    for (const auto& Tech : Technologies)
        for (const int32 Prerequisite : Tech.Prerequisites) { Requirements.Add(FIntPoint(Prerequisite, Tech.Id)); }
    TestEqual(TEXT("Every canonical prerequisite forms a directed edge"), static_cast<int32>(Graph.Edges.size()), Requirements.Num());
    for (const auto& Edge : Graph.Edges)
    {
        TestEqual(TEXT("Dependency represents a distinct catalog prerequisite"), Requirements.Remove(FIntPoint(Edge.PrerequisiteId, Edge.ProjectId)), 1);
        const int32* From = Columns.Find(Edge.PrerequisiteId);
        const int32* To = Columns.Find(Edge.ProjectId);
        TestTrue(TEXT("Prerequisites appear left of their dependents"), From && To && *From < *To);
    }
    TestTrue(TEXT("No canonical dependency is missing"), Requirements.IsEmpty());
    return true;
}

// A category/line filter that replaces rather than intersects search/status,
// byte-wise German case handling, or a hidden stale selection breaks this case.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxResearchViewFilterTest, "Pax.Campaign.UI.ResearchFilters",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxResearchViewFilterTest::RunTest(const FString& Parameters)
{
    const std::vector<FPaxResearchTechDefinition> Techs = {
        {11,"waf_laser_1","Kohärenzlaser","Licht, gebuendelt.",1,101,1,40,{},{}},
        {12,"waf_laser_8","Singularitätslaser","Gekruemmtes Licht.",1,101,8,7205,{11},{}},
        {21,"waf_kinetik_1","Massetreiber","Masse plus Geschwindigkeit.",1,102,1,40,{},{}},
        {31,"el_ki_7","Bewusste KI","Autonome Schiffe.",2,201,7,3260,{21},{}}
    };
    const std::vector<FPaxResearchViewState> States = {
        {11,EPaxResearchViewStatus::Complete},{12,EPaxResearchViewStatus::Locked},
        {21,EPaxResearchViewStatus::Available},{31,EPaxResearchViewStatus::Active}
    };
    FPaxResearchViewFilter Filter;
    auto Visible = FPaxResearchViewModel::Filter(Techs, States, Filter);
    TestEqual(TEXT("An unfiltered catalog includes available, locked and completed projects"), static_cast<int32>(Visible.size()), 4);
    Filter.CategoryId = 1;
    Filter.LineId = 101;
    Visible = FPaxResearchViewModel::Filter(Techs, States, Filter);
    TestTrue(TEXT("Category and line intersect without dropping future tiers"), Visible == std::vector<int32_t>({11,12}));
    Filter.Query = "WAF_LASER_8";
    TestTrue(TEXT("Original source ID search is case insensitive"), FPaxResearchViewModel::Filter(Techs, States, Filter) == std::vector<int32_t>({12}));
    Filter.Query = "KOHÄRENZ";
    TestTrue(TEXT("German uppercase names match their actual display names"), FPaxResearchViewModel::Filter(Techs, States, Filter) == std::vector<int32_t>({11}));
    Filter.Query = "kohaerenz";
    TestTrue(TEXT("ASCII umlaut spelling also finds the German project"), FPaxResearchViewModel::Filter(Techs, States, Filter) == std::vector<int32_t>({11}));
    Filter.Query.clear();
    Filter.Status = EPaxResearchViewStatus::Locked;
    Visible = FPaxResearchViewModel::Filter(Techs, States, Filter);
    TestTrue(TEXT("Locked filtering uses supplied authoritative availability"), Visible == std::vector<int32_t>({12}));
    Filter.CategoryId = Filter.LineId = 0;
    Filter.Status = EPaxResearchViewStatus::Active;
    Filter.Query = "  BEWUSSTE  ";
    TestTrue(TEXT("Status and trimmed name query intersect across the whole catalog"), FPaxResearchViewModel::Filter(Techs, States, Filter) == std::vector<int32_t>({31}));
    TestEqual(TEXT("A visible selection survives re-filtering"), FPaxResearchViewModel::SelectVisible({11,12},12), 12);
    TestEqual(TEXT("A filtered-out selection moves to the first visible project"), FPaxResearchViewModel::SelectVisible({21,31},12), 21);
    TestEqual(TEXT("An empty result has no stale detail selection"), FPaxResearchViewModel::SelectVisible({},12), 0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxBuildingRaceOffersTest,"Pax.Campaign.UI.RuntimeBuildingRaceOffers",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxBuildingRaceOffersTest::RunTest(const FString& Parameters)
{
    UGameInstance* Instance=NewObject<UGameInstance>(GetTransientPackage());
    UPaxCampaignSubsystem* Session=NewObject<UPaxCampaignSubsystem>(Instance);
    FPaxCampaignSetup Setup;Setup.bExpandedCatalog=true;Setup.VisualStyle=0;
    if (!Session->NewCampaign(Setup)) {return false;}
    auto* Shell=CreateWidget<UPaxAppShellWidget>(Instance,UPaxAppShellWidget::StaticClass());
    Shell->BindCampaign(Session);Shell->ShowScreen(EPaxAppScreen::Planet);
    auto Find=[Shell](FName Action,int32 Id=0)->UPaxShellActionButton*
    {
        TArray<UWidget*> Widgets;Shell->WidgetTree->GetAllWidgets(Widgets);
        for (UWidget* Widget:Widgets) {auto* Button=Cast<UPaxShellActionButton>(Widget);if (Button&&Button->Action==Action&&Button->Id==Id) {return Button;}}
        return nullptr;
    };
    auto* Locked=Find(TEXT("BuildingLocked"));if (!TestNotNull(TEXT("Locked offers can be inspected"),Locked)) {return false;}Locked->OnClicked.Broadcast();
    TSet<int32> Offered;
    for (int32 Page=0;Page<32;++Page)
    {
        TArray<UWidget*> Widgets;Shell->WidgetTree->GetAllWidgets(Widgets);
        for (UWidget* Widget:Widgets) {auto* Button=Cast<UPaxShellActionButton>(Widget);if (Button&&Button->Action==TEXT("Build")) {Offered.Add(Button->Id);}}
        auto* Next=Find(TEXT("BuildingPage"),1);if (!Next||!Next->GetIsEnabled()) {break;}Next->OnClicked.Broadcast();
    }
    TestTrue(TEXT("The runtime filter retains actual building offers"),Offered.Num()>0);
    const auto* LaserBunker=FPaxResearchCatalog::BuildingByKey("pb_abwehr_2");
    if (!TestNotNull(TEXT("The canonical laser bunker exists"),LaserBunker)) {return false;}
    TestFalse(TEXT("Terran locked-offer pages exclude the inherited crystalline laser bunker"),Offered.Contains(LaserBunker->Id));
    const std::string Race=Session->GetCampaign()->GetEmpireRaceKey(0);
    for (int32 Id:Offered)
    {
        const auto* Runtime=FPaxCampaignCatalog::Building(Id);
        TestTrue(TEXT("Every displayed offer follows the authoritative runtime race"),Runtime&&(Runtime->RaceKey.empty()||Runtime->RaceKey==Race));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxExpandedResearchFlowTest,"Pax.Campaign.UI.ExpandedResearchFlow",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FPaxExpandedResearchFlowTest::RunTest(const FString& Parameters)
{
    UGameInstance* Instance=NewObject<UGameInstance>(GetTransientPackage());
    UPaxCampaignSubsystem* Session=NewObject<UPaxCampaignSubsystem>(Instance);
    UPaxAppShellWidget* Shell=CreateWidget<UPaxAppShellWidget>(Instance,UPaxAppShellWidget::StaticClass());
    if (!TestNotNull(TEXT("Expanded native UI fixture"),Shell)) {return false;}
    Shell->BindCampaign(Session);
    const TSharedRef<SWidget> SlateRoot=Shell->TakeWidget();SlateRoot->SlatePrepass(1.f);
    auto Find=[Shell](FName Action,int32 Id=0)->UPaxShellActionButton*
    {
        TArray<UWidget*> Widgets;Shell->WidgetTree->GetAllWidgets(Widgets);
        for (UWidget* Widget:Widgets) {auto* Button=Cast<UPaxShellActionButton>(Widget);if (Button&&Button->Action==Action&&Button->Id==Id) {return Button;}}
        return nullptr;
    };
    auto* New=Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("TitleNew")));
    if (!TestNotNull(TEXT("Title new-game action"),New)) {return false;}New->OnClicked.Broadcast();
    auto* Race=Find(TEXT("Race"),4);
    if (!TestNotNull(TEXT("Crystalline race can be selected"),Race)) {return false;}Race->OnClicked.Broadcast();
    auto* Start=Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("StartCampaign")));
    if (!TestNotNull(TEXT("Actual setup start action"),Start)) {return false;}Start->OnClicked.Broadcast();
    if (!TestTrue(TEXT("New game creates the expanded ruleset"),Session->HasActiveGame()&&Session->GetCampaign()->GetState().Setup.bExpandedCatalog)) {return false;}
    TestEqual(TEXT("Selected crystalline style reaches the campaign state"),Session->GetCampaign()->GetState().Setup.VisualStyle,2);
    Shell->ShowScreen(EPaxAppScreen::Research);
    auto* Search=Cast<UEditableTextBox>(Shell->WidgetTree->FindWidget(TEXT("ResearchSearch")));
    auto* List=Cast<UVerticalBox>(Shell->WidgetTree->FindWidget(TEXT("ResearchProjectList")));
    auto* Graph=Cast<UPaxResearchGraphWidget>(Shell->WidgetTree->FindWidget(TEXT("ResearchTechTree")));
    if (!TestNotNull(TEXT("Real research search"),Search)||!TestNotNull(TEXT("Real project list"),List)
        ||!TestNotNull(TEXT("Real interactive research tree"),Graph)) {return false;}
    auto* Views=Cast<UWidgetSwitcher>(Graph->GetParent());
    if (!TestNotNull(TEXT("Tree and list can be switched"),Views)) {return false;}
    TestTrue(TEXT("Tech tree is the default research view"),Views->GetActiveWidget()==Graph);
    auto* OpenList=Find(TEXT("ResearchGraphView"),1);
    auto* OpenGraph=Find(TEXT("ResearchGraphView"),0);
    if (!TestNotNull(TEXT("Project-list tab"),OpenList)||!TestNotNull(TEXT("Tech-tree tab"),OpenGraph)) {return false;}
    OpenList->OnClicked.Broadcast();
    TestEqual(TEXT("Project-list tab opens the keyboard-friendly list"),Views->GetActiveWidgetIndex(),1);
    OpenGraph->OnClicked.Broadcast();
    TestTrue(TEXT("Tech-tree tab restores the graph"),Views->GetActiveWidget()==Graph);
    TestEqual(TEXT("All canonical projects are reachable in the native list"),List->GetChildrenCount(),static_cast<int32>(FPaxResearchCatalog::Technologies().size()));
    const auto* Foundation=FPaxResearchCatalog::TechByKey("ind_bergbau_1");
    const auto* Successor=FPaxResearchCatalog::TechByKey("ind_bergbau_2");
    const FPaxResearchTechDefinition* SwitchTech=nullptr;
    for (const auto& Candidate:FPaxResearchCatalog::Technologies())
    {
        if (Foundation&&Candidate.Id!=Foundation->Id&&!Session->GetCampaign()->HasTech(0,Candidate.Id)&&Session->GetCampaign()->CanResearch(0,Candidate.Id).Ok()) {SwitchTech=&Candidate;break;}
    }
    if (!TestNotNull(TEXT("Shared foundation exists"),Foundation)||!TestNotNull(TEXT("Shared successor exists"),Successor)||!TestNotNull(TEXT("Independent available project exists"),SwitchTech)) {return false;}
    if (!TestTrue(TEXT("The active graph is connected to project selection"),Graph->OnProjectSelected.IsBound())) {return false;}
    Graph->OnProjectSelected.Execute(Successor->Id);
    auto* GraphProject=Find(TEXT("Research"),Successor->Id);
    if (!TestNotNull(TEXT("Graph selection opens the exact project's existing research controls"),GraphProject)) {return false;}
    TestFalse(TEXT("Opening a locked project through the graph does not bypass its requirements"),GraphProject->GetIsEnabled());
    auto SearchFor=[Search](const TCHAR* Query) {const FText Text=FText::FromString(Query);Search->SetText(Text);Search->OnTextChanged.Broadcast(Text);};
    SearchFor(TEXT("ind_bergbau_2"));
    auto* Locked=Find(TEXT("Research"),Successor->Id);
    if (!TestNotNull(TEXT("Selected future-tier action"),Locked)) {return false;}
    TestFalse(TEXT("Missing real prerequisite keeps future tier locked"),Locked->GetIsEnabled());
    auto* Prerequisite=Find(TEXT("ResearchPrerequisite"),Foundation->Id);
    if (!TestNotNull(TEXT("Prerequisite is an actual navigable action"),Prerequisite)) {return false;}Prerequisite->OnClicked.Broadcast();
    TestEqual(TEXT("Prerequisite navigation alone starts no research"),Session->GetCampaign()->FindEmpire(0)->ResearchTechId,0);
    auto* Begin=Find(TEXT("Research"),Foundation->Id);
    if (!TestNotNull(TEXT("Navigated foundation has its own real start action"),Begin)||!TestTrue(TEXT("Foundation is researchable"),Begin->GetIsEnabled())) {return false;}
    Begin->OnClicked.Broadcast();
    UWidget* FirstRow=List->GetChildAt(0);
    const auto Before=Session->GetCampaign()->GetResearchWork(0,Foundation->Id);
    Session->AdvanceForTesting(1.0);Shell->Refresh();
    const auto Worked=Session->GetCampaign()->GetResearchWork(0,Foundation->Id);
    TestTrue(TEXT("Actual FP/min clock contributes fractional project work"),Worked>Before);
    const int32 Cost = Session->GetCampaign()->GetResearchCostFP(0,Foundation->Id);
    const float ExpectedProgress = static_cast<float>(Worked / (24LL * Cost)) / 1000.f;
    TestEqual(TEXT("The active graph node fills with the authoritative paid research percentage"),Graph->GetProjectProgress(Foundation->Id),ExpectedProgress);
    TestTrue(TEXT("Progress updates preserve the interactive tech tree"),Graph==Shell->WidgetTree->FindWidget(TEXT("ResearchTechTree")));

    TestTrue(TEXT("Progress preserves the live search widget"),Search==Shell->WidgetTree->FindWidget(TEXT("ResearchSearch")));
    TestTrue(TEXT("Progress preserves the live project-list container"),List==Shell->WidgetTree->FindWidget(TEXT("ResearchProjectList")));
    TestTrue(TEXT("Progress does not rebuild every project row"),FirstRow==List->GetChildAt(0));
    auto* Pause=Find(TEXT("ResearchControl"),Foundation->Id);
    if (!TestNotNull(TEXT("Research-specific pause action"),Pause)) {return false;}Pause->OnClicked.Broadcast();
    TestTrue(TEXT("Pause uses the actual domain control"),Session->GetCampaign()->IsResearchPaused(0));
    Session->AdvanceForTesting(1.0);Shell->Refresh();
    TestTrue(TEXT("Paused project preserves all paid work"),Session->GetCampaign()->GetResearchWork(0,Foundation->Id)==Worked);
    TestEqual(TEXT("Paused node keeps its visible paid percentage"),Graph->GetProjectProgress(Foundation->Id),ExpectedProgress);
    const FString SwitchQuery=UTF8_TO_TCHAR(SwitchTech->Key.c_str());SearchFor(*SwitchQuery);
    auto* Switch=Find(TEXT("Research"),SwitchTech->Id);
    if (!TestNotNull(TEXT("Independent project can be selected for a switch"),Switch)||!TestTrue(TEXT("Actual switch is available"),Switch->GetIsEnabled())) {return false;}Switch->OnClicked.Broadcast();
    TestEqual(TEXT("The UI changes the authoritative active project"),Session->GetCampaign()->FindEmpire(0)->ResearchTechId,SwitchTech->Id);
    TestTrue(TEXT("Switching projects retains earlier work"),Session->GetCampaign()->GetResearchWork(0,Foundation->Id)==Worked);
    SearchFor(TEXT("ind_bergbau_1"));
    auto* Return=Find(TEXT("Research"),Foundation->Id);
    if (!TestNotNull(TEXT("Interrupted project can be resumed"),Return)) {return false;}Return->OnClicked.Broadcast();
    TestTrue(TEXT("Returning to the original project never resets work"),Session->GetCampaign()->GetResearchWork(0,Foundation->Id)==Worked);
    Session->SetAutoPauseMaskForTesting(0);
    Session->SetEmpireAIForTesting(1,false);
    for(int32 Tick=0;Tick<8192&&!Session->GetCampaign()->HasTech(0,Foundation->Id);++Tick)
    { Session->AdvanceForTesting(FPaxCampaign::TickSeconds); }
    Shell->Refresh();
    TestTrue(TEXT("The original node's project completes through the real research clock"),Session->GetCampaign()->HasTech(0,Foundation->Id));
    TestEqual(TEXT("A completed technology fills its entire green node"),Graph->GetProjectProgress(Foundation->Id),1.f);

    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxResearchGoalBannerTest,"Pax.Campaign.UI.ResearchGoalAndBanner",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FPaxResearchGoalBannerTest::RunTest(const FString& Parameters)
{
    UGameInstance* Instance=NewObject<UGameInstance>(GetTransientPackage());
    UPaxCampaignSubsystem* Session=NewObject<UPaxCampaignSubsystem>(Instance);
    FPaxCampaignSetup Setup;Setup.bExpandedCatalog=true;Setup.VisualStyle=0;
    if(!TestTrue(TEXT("Research goal fixture starts"),Session->NewCampaign(Setup))){return false;}
    Session->SetAutoPauseMaskForTesting(0);Session->SetEmpireAIForTesting(1,false);
    auto* Shell=CreateWidget<UPaxAppShellWidget>(Instance,UPaxAppShellWidget::StaticClass());
    if(!TestNotNull(TEXT("Research goal shell"),Shell)){return false;}
    Shell->BindCampaign(Session);Shell->ShowScreen(EPaxAppScreen::Research);
    const TSharedRef<SWidget> SlateRoot=Shell->TakeWidget();SlateRoot->SlatePrepass(1.f);
    auto Find=[Shell](FName Action,int32 Id=0)->UPaxShellActionButton*
    {
        TArray<UWidget*> Widgets;Shell->WidgetTree->GetAllWidgets(Widgets);
        for(UWidget* Widget:Widgets){auto* Button=Cast<UPaxShellActionButton>(Widget);if(Button&&Button->Action==Action&&Button->Id==Id){return Button;}}
        return nullptr;
    };
    const auto* Goal=FPaxResearchCatalog::TechByKey("ind_bergbau_3");
    if(!TestNotNull(TEXT("Locked multi-step goal exists"),Goal)){return false;}
    const auto Path=Session->GetCampaign()->GetResearchGoalPath(0,Goal->Id);
    if(!TestTrue(TEXT("Goal path contains several prerequisites before the target"),Path.size()>=3&&Path.back()==Goal->Id)){return false;}
    auto* Graph=Cast<UPaxResearchGraphWidget>(Shell->WidgetTree->FindWidget(TEXT("ResearchTechTree")));
    if(!TestNotNull(TEXT("Research graph selects the locked goal"),Graph)){return false;}
    Graph->OnProjectSelected.Execute(Goal->Id);
    auto* SetGoal=Find(TEXT("ResearchGoal"),Goal->Id);
    if(!TestNotNull(TEXT("Locked project has an enabled goal action"),SetGoal)||!TestTrue(TEXT("Locked project can be chosen as goal"),SetGoal->GetIsEnabled())){return false;}
    SetGoal->OnClicked.Broadcast();
    TestEqual(TEXT("Goal is stored in the authoritative campaign"),Session->GetCampaign()->FindEmpire(0)->ResearchGoalTechId,Goal->Id);
    TestEqual(TEXT("First prerequisite starts without an extra click"),Session->GetCampaign()->FindEmpire(0)->ResearchTechId,Path.front());
    Shell->Refresh();
    auto* Title=Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CurrentResearchTitle")));
    auto* Meta=Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CurrentResearchMeta")));
    if(!TestNotNull(TEXT("Top-center research title exists"),Title)||!TestNotNull(TEXT("Top-center research meta exists"),Meta)){return false;}
    const auto* First=FPaxResearchCatalog::Tech(Path.front());
    TestTrue(TEXT("Top-center title shows the current research"),Title->GetText().ToString().Contains(UTF8_TO_TCHAR(First->Name.c_str())));
    TestTrue(TEXT("Top-center research is rendered large"),Title->GetFont().Size>=20.f);
    TestTrue(TEXT("Top-center meta names the active goal"),Meta->GetText().ToString().Contains(TEXT("Ziel:"))&&Meta->GetText().ToString().Contains(UTF8_TO_TCHAR(Goal->Name.c_str())));
    Shell->ShowScreen(EPaxAppScreen::Galaxy);Shell->Refresh();
    auto* GalaxyTitle=Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CurrentResearchTitle")));
    if(!TestNotNull(TEXT("Current research remains visible on other screens"),GalaxyTitle)){return false;}
    TestTrue(TEXT("Galaxy header keeps the active project name"),GalaxyTitle->GetText().ToString().Contains(UTF8_TO_TCHAR(First->Name.c_str())));
    for(int32 Tick=0;Tick<8192&&!Session->GetCampaign()->HasTech(0,Path.front());++Tick)
    { Session->AdvanceForTesting(FPaxCampaign::TickSeconds); }
    Shell->Refresh();
    TestTrue(TEXT("First path project completes through the real research clock"),Session->GetCampaign()->HasTech(0,Path.front()));
    TestEqual(TEXT("Next path project starts automatically"),Session->GetCampaign()->FindEmpire(0)->ResearchTechId,Path[1]);
    const auto* Next=FPaxResearchCatalog::Tech(Path[1]);
    auto* NextTitle=Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CurrentResearchTitle")));
    TestTrue(TEXT("Top-center title advances to the next prerequisite"),NextTitle&&Next&&NextTitle->GetText().ToString().Contains(UTF8_TO_TCHAR(Next->Name.c_str())));
    TestEqual(TEXT("Goal stays selected until the target completes"),Session->GetCampaign()->FindEmpire(0)->ResearchGoalTechId,Goal->Id);
    return true;
}

namespace
{
    bool ChainBoundsInTree(const TSharedRef<SWidget>& Root, const FGeometry& Geometry,
        const TSharedRef<SWidget>& Target, FBox2D& Bounds, int32 Depth = 0)
    {
        if (Depth > 90) { return false; }
        if (Root == Target)
        {
            Bounds = FBox2D(Geometry.LocalToAbsolute(FVector2D::ZeroVector),
                Geometry.LocalToAbsolute(Geometry.GetLocalSize()));
            return true;
        }
        FArrangedChildren Children(EVisibility::Visible);
        Root->ArrangeChildren(Geometry, Children);
        for (int32 Index = 0; Index < Children.Num(); ++Index)
        {
            const FArrangedWidget& Child = Children[Index];
            if (ChainBoundsInTree(Child.Widget, Child.Geometry, Target, Bounds, Depth + 1)) { return true; }
        }
        return false;
    }

    bool ChainActualBounds(const TSharedRef<SWidget>& Root, UWidget* Target, FBox2D& Bounds, FVector2D Viewport)
    {
        if (!Target || !Target->GetCachedWidget().IsValid()) { return false; }
        Root->SlatePrepass(1.f);
        return ChainBoundsInTree(Root, FGeometry::MakeRoot(Viewport, FSlateLayoutTransform()),
            Target->GetCachedWidget().ToSharedRef(), Bounds);
    }

    bool ChainDisplayed(const UWidget* Widget)
    {
        for (const UWidget* Branch = Widget; Branch; Branch = Branch->GetParent())
        {
            if (!Branch->IsVisible()) { return false; }
            if (const auto* Switch = Cast<UWidgetSwitcher>(Branch->GetParent()))
            {
                if (Switch->GetActiveWidget() != Branch) { return false; }
            }
        }
        return true;
    }
}

// Plays the complete goal chain through the real campaign clock. One click on
// a locked target must start every prerequisite in turn and update the
// top-center banner without any further input or manual refresh.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxResearchGoalChainTest, "Pax.Campaign.UI.ResearchGoalChainAutomation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxResearchGoalChainTest::RunTest(const FString& Parameters)
{
    UGameInstance* Instance = NewObject<UGameInstance>(GetTransientPackage());
    UPaxCampaignSubsystem* Session = NewObject<UPaxCampaignSubsystem>(Instance);
    FPaxCampaignSetup Setup; Setup.bExpandedCatalog = true; Setup.VisualStyle = 0;
    if (!TestTrue(TEXT("Research goal chain fixture starts"), Session->NewCampaign(Setup))) { return false; }
    // Keep the default auto-pause on research completion enabled: a running goal
    // chain must not stop itself after each prerequisite.
    Session->SetAutoPauseMaskForTesting(1u << static_cast<uint32>(EPaxCampaignEventKind::ResearchCompleted));
    Session->SetEmpireAIForTesting(1, false);
    auto* Shell = CreateWidget<UPaxAppShellWidget>(Instance, UPaxAppShellWidget::StaticClass());
    if (!TestNotNull(TEXT("Research goal chain shell exists"), Shell)) { return false; }
    Shell->BindCampaign(Session);
    Shell->SkipStudioIntro();
    Shell->ShowScreen(EPaxAppScreen::Research);
    const TSharedRef<SWidget> SlateRoot = Shell->TakeWidget();
    const FVector2D Viewport(1280., 720.);
    const FGeometry Geometry = FGeometry::MakeRoot(Viewport, FSlateLayoutTransform());
    SlateRoot->SlatePrepass(1.f);
    Shell->NativeTick(Geometry, .016f);
    SlateRoot->SlatePrepass(1.f);

    const auto* Goal = FPaxResearchCatalog::TechByKey("ind_bergbau_3");
    if (!TestNotNull(TEXT("A multi-step unresearched goal exists"), Goal)) { return false; }
    const auto Path = Session->GetCampaign()->GetResearchGoalPath(0, Goal->Id);
    if (!TestTrue(TEXT("Goal path contains several unresearched steps ending at the target"),
        Path.size() >= 3 && Path.back() == Goal->Id)) { return false; }
    for (int32 TechId : Path)
    {
        TestFalse(TEXT("No project on the goal path is researched before the single click"),
            Session->GetCampaign()->HasTech(0, TechId));
    }

    auto* Graph = Cast<UPaxResearchGraphWidget>(Shell->WidgetTree->FindWidget(TEXT("ResearchTechTree")));
    if (!TestNotNull(TEXT("Research graph selects the locked goal"), Graph)) { return false; }
    Graph->OnProjectSelected.Execute(Goal->Id);
    Shell->NativeTick(Geometry, .016f);
    SlateRoot->SlatePrepass(1.f);
    auto FindGoalButton = [Shell, GoalId = Goal->Id]() -> UPaxShellActionButton*
    {
        TArray<UWidget*> Widgets;
        Shell->WidgetTree->GetAllWidgets(Widgets);
        for (UWidget* Widget : Widgets)
        {
            auto* Button = Cast<UPaxShellActionButton>(Widget);
            if (Button && Button->Action == TEXT("ResearchGoal") && Button->Id == GoalId) { return Button; }
        }
        return nullptr;
    };
    auto* SetGoal = FindGoalButton();
    if (!TestNotNull(TEXT("Locked goal exposes its selection action"), SetGoal)
        || !TestTrue(TEXT("Locked goal action is enabled"), SetGoal->GetIsEnabled())) { return false; }
    SetGoal->OnClicked.Broadcast();
    auto* EmpireAfterClick = Session->GetCampaign()->FindEmpire(0);
    if (!TestTrue(TEXT("The single click stores the unresearched goal and starts the first step"),
        EmpireAfterClick && EmpireAfterClick->ResearchGoalTechId == Goal->Id
        && EmpireAfterClick->ResearchTechId == Path.front())) { return false; }

    auto* Banner = Shell->WidgetTree->FindWidget(TEXT("CurrentResearchBanner"));
    auto* Title = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CurrentResearchTitle")));
    auto* Meta = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CurrentResearchMeta")));
    if (!TestNotNull(TEXT("The large current-research banner exists"), Banner)
        || !TestNotNull(TEXT("The large current-research title exists"), Title)
        || !TestNotNull(TEXT("The banner meta line exists"), Meta)) { return false; }

    const FString GoalName = UTF8_TO_TCHAR(Goal->Name.c_str());
    auto NameOf = [](int32 TechId)
    {
        const auto* Tech = FPaxResearchCatalog::Tech(TechId);
        return Tech ? FString(UTF8_TO_TCHAR(Tech->Name.c_str())) : FString();
    };
    auto VerifyBanner = [&](const TCHAR* Phase, int32 ExpectedActive)
    {
        Shell->NativeTick(Geometry, .016f);
        SlateRoot->SlatePrepass(1.f);
        TestTrue(TEXT("The banner stays displayed during the chain"), ChainDisplayed(Banner));
        TestTrue(TEXT("The banner title stays large during the chain"), Title->GetFont().Size >= 20.f);
        TestTrue(FString::Printf(TEXT("%s: the banner title names the active project"), Phase),
            Title->GetText().ToString().Contains(NameOf(ExpectedActive)));
        TestTrue(FString::Printf(TEXT("%s: the banner meta names the stored research goal"), Phase),
            Meta->GetText().ToString().Contains(TEXT("Ziel:")) && Meta->GetText().ToString().Contains(GoalName));
        FBox2D BannerRect, TitleRect, MetaRect;
        const bool bBanner = ChainActualBounds(SlateRoot, Banner, BannerRect, Viewport);
        const bool bTitle = ChainActualBounds(SlateRoot, Title, TitleRect, Viewport);
        const bool bMeta = ChainActualBounds(SlateRoot, Meta, MetaRect, Viewport);
        TestTrue(TEXT("The banner has arranged bounds"), bBanner);
        TestTrue(TEXT("The banner title has arranged bounds"), bTitle);
        TestTrue(TEXT("The banner meta line has arranged bounds"), bMeta);
        if (bBanner && bTitle && bMeta)
        {
            TestTrue(TEXT("The banner stays centered at the top of the viewport"),
                FMath::Abs(BannerRect.GetCenter().X - Viewport.X * .5) <= 2.
                && BannerRect.Min.Y >= 0. && BannerRect.Max.Y <= 160.
                && BannerRect.Min.X >= -1. && BannerRect.Max.X <= Viewport.X + 1.);
            TestTrue(TEXT("The banner title stays centered inside the banner"),
                FMath::Abs(TitleRect.GetCenter().X - Viewport.X * .5) <= 2.
                && TitleRect.Min.X >= BannerRect.Min.X - 1. && TitleRect.Max.X <= BannerRect.Max.X + 1.
                && TitleRect.Min.Y >= BannerRect.Min.Y - 1. && TitleRect.Max.Y <= BannerRect.Max.Y + 1.);
            TestTrue(TEXT("The banner meta line stays below the title"),
                MetaRect.Min.Y >= TitleRect.Max.Y - 1. && MetaRect.Max.Y <= BannerRect.Max.Y + 1.);
        }
        AddInfo(FString::Printf(TEXT("ResearchGoalChain %s: active=%s (%d) | title='%s' font=%.0f | meta='%s' | bannerX=%.1f..%.1f y=%.1f..%.1f | titleY=%.1f..%.1f"),
            Phase, *NameOf(ExpectedActive), ExpectedActive, *Title->GetText().ToString(), Title->GetFont().Size,
            *Meta->GetText().ToString(), BannerRect.Min.X, BannerRect.Max.X, BannerRect.Min.Y, BannerRect.Max.Y,
            TitleRect.Min.Y, TitleRect.Max.Y));
    };

    int32 CompletedSteps = 0;
    uint64 TotalTicks = 0;
    while (true)
    {
        auto* Empire = Session->GetCampaign()->FindEmpire(0);
        if (!Empire || Empire->ResearchTechId == 0) { break; }
        const int32 Active = Empire->ResearchTechId;
        if (!TestEqual(TEXT("The automatically started project follows the authoritative goal path"),
            Active, Path[CompletedSteps])) { return false; }
        VerifyBanner(TEXT("in progress"), Active);
        const int64 Eta = Session->GetCampaign()->GetResearchEtaTicks(0);
        if (!TestTrue(TEXT("The active research step has a finite remaining duration"), Eta > 0)) { return false; }
        Session->AdvanceForTesting((Eta + 1) * FPaxCampaign::TickSeconds);
        TotalTicks += static_cast<uint64>(Eta + 1);
        if (!Session->GetCampaign()->HasTech(0, Active))
        {
            Session->AdvanceForTesting(FPaxCampaign::TickSeconds);
            ++TotalTicks;
        }
        if (!TestTrue(TEXT("The active project completes through the real campaign clock"),
            Session->GetCampaign()->HasTech(0, Active))) { return false; }
        ++CompletedSteps;
        Empire = Session->GetCampaign()->FindEmpire(0);
        if (CompletedSteps < static_cast<int32>(Path.size()))
        {
            // No click and no manual Refresh: the campaign clock alone starts
            // the next project and the completion event updates the banner.
            TestEqual(TEXT("The next path project starts automatically without another click"),
                Empire->ResearchTechId, Path[CompletedSteps]);
            TestEqual(TEXT("The research goal stays stored while prerequisites finish"),
                Empire->ResearchGoalTechId, Goal->Id);
            TestTrue(TEXT("The banner title advances automatically to the next project"),
                Title->GetText().ToString().Contains(NameOf(Path[CompletedSteps])));
            TestFalse(TEXT("The research-completion auto-pause does not stop the running goal chain"),
                Session->IsPaused());
            AddInfo(FString::Printf(TEXT("ResearchGoalChain completed step %d/%d: %s -> next=%s | totalTicks=%llu | title='%s'"),
                CompletedSteps, static_cast<int32>(Path.size()), *NameOf(Active), *NameOf(Path[CompletedSteps]),
                static_cast<unsigned long long>(TotalTicks), *Title->GetText().ToString()));
        }
        else
        {
            TestEqual(TEXT("Completing the target clears the stored research goal"), Empire->ResearchGoalTechId, 0);
            TestEqual(TEXT("Completing the target leaves no automatic follow-up project"), Empire->ResearchTechId, 0);
            TestTrue(TEXT("The final banner reports that no research is active"),
                Title->GetText().ToString().Contains(TEXT("Keine Forschung aktiv")));
            AddInfo(FString::Printf(TEXT("ResearchGoalChain completed %d/%d: %s (target) | totalTicks=%llu (%.1f simulated s) | title='%s' | meta='%s'"),
                CompletedSteps, static_cast<int32>(Path.size()), *NameOf(Active),
                static_cast<unsigned long long>(TotalTicks), TotalTicks * FPaxCampaign::TickSeconds,
                *Title->GetText().ToString(), *Meta->GetText().ToString()));
        }
    }
    TestEqual(TEXT("Every project on the goal path was completed by the automatic chain"),
        CompletedSteps, static_cast<int32>(Path.size()));
    return true;
}

// Starts a campaign through the real title and setup controls under a wall-clock
// budget, then selects an unresearched goal right away. A blocked start, a
// non-returning tick, or a banner that ignores the first goal must fail here.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxResearchGoalStartFlowTest, "Pax.Campaign.UI.ResearchGoalStartFlow",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxResearchGoalStartFlowTest::RunTest(const FString& Parameters)
{
    UGameInstance* Instance = NewObject<UGameInstance>(GetTransientPackage());
    UPaxCampaignSubsystem* Session = NewObject<UPaxCampaignSubsystem>(Instance);
    UPaxAppShellWidget* Shell = CreateWidget<UPaxAppShellWidget>(Instance, UPaxAppShellWidget::StaticClass());
    if (!TestNotNull(TEXT("Research goal start shell exists"), Shell)) { return false; }
    Shell->BindCampaign(Session);
    const TSharedRef<SWidget> SlateRoot = Shell->TakeWidget();
    const FVector2D Viewport(1280., 720.);
    const FGeometry Geometry = FGeometry::MakeRoot(Viewport, FSlateLayoutTransform());
    SlateRoot->SlatePrepass(1.f);
    Shell->NativeTick(Geometry, .016f);
    auto Find = [Shell](FName Action, int32 Id = 0) -> UPaxShellActionButton*
    {
        TArray<UWidget*> Widgets;
        Shell->WidgetTree->GetAllWidgets(Widgets);
        for (UWidget* Widget : Widgets)
        {
            auto* Button = Cast<UPaxShellActionButton>(Widget);
            if (Button && Button->Action == Action && Button->Id == Id) { return Button; }
        }
        return nullptr;
    };

    const double StartBegin = FPlatformTime::Seconds();
    auto* New = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("TitleNew")));
    if (!TestNotNull(TEXT("Title new-game action exists"), New)) { return false; }
    New->OnClicked.Broadcast();
    auto* Start = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("StartCampaign")));
    if (!TestNotNull(TEXT("Actual setup start action exists"), Start)
        || !TestTrue(TEXT("Actual setup start action is enabled"), Start->GetIsEnabled())) { return false; }
    Start->OnClicked.Broadcast();
    const double StartSeconds = FPlatformTime::Seconds() - StartBegin;
    if (!TestTrue(TEXT("New game start opens the strategy page without freezing"),
        Session->HasActiveGame() && Shell->GetScreen() == EPaxAppScreen::Galaxy)) { return false; }
    TestTrue(TEXT("New game start returns within the responsiveness budget"), StartSeconds < 5.);
    if (!TestTrue(TEXT("Started campaign uses the expanded research catalog"),
        Session->GetCampaign()->GetState().Setup.bExpandedCatalog)) { return false; }
    Session->SetAutoPauseMaskForTesting(0);
    Session->SetEmpireAIForTesting(1, false);
    Shell->ShowScreen(EPaxAppScreen::Research);

    const double TickBegin = FPlatformTime::Seconds();
    for (int32 Tick = 0; Tick < 20; ++Tick)
    {
        Session->AdvanceForTesting(FPaxCampaign::TickSeconds);
        Shell->NativeTick(Geometry, .016f);
    }
    SlateRoot->SlatePrepass(1.f);
    TestTrue(TEXT("The running campaign and shell stay responsive after start"),
        FPlatformTime::Seconds() - TickBegin < 5.);

    auto* Graph = Cast<UPaxResearchGraphWidget>(Shell->WidgetTree->FindWidget(TEXT("ResearchTechTree")));
    if (!TestNotNull(TEXT("The research graph is available right after start"), Graph)) { return false; }
    const auto* Goal = FPaxResearchCatalog::TechByKey("ind_bergbau_3");
    if (!TestNotNull(TEXT("Unresearched multi-step goal exists after start"), Goal)) { return false; }
    TestFalse(TEXT("The chosen goal is not researched yet"), Session->GetCampaign()->HasTech(0, Goal->Id));
    const auto Path = Session->GetCampaign()->GetResearchGoalPath(0, Goal->Id);
    if (!TestTrue(TEXT("The goal still has missing prerequisites after start"),
        Path.size() >= 3 && Path.back() == Goal->Id)) { return false; }
    Graph->OnProjectSelected.Execute(Goal->Id);
    Shell->NativeTick(Geometry, .016f);
    SlateRoot->SlatePrepass(1.f);
    auto* SetGoal = Find(TEXT("ResearchGoal"), Goal->Id);
    if (!TestNotNull(TEXT("Unresearched goal exposes its selection action after start"), SetGoal)
        || !TestTrue(TEXT("Unresearched goal action is enabled after start"), SetGoal->GetIsEnabled())) { return false; }
    SetGoal->OnClicked.Broadcast();
    auto* Empire = Session->GetCampaign()->FindEmpire(0);
    if (!TestTrue(TEXT("Selecting the goal right after start begins the first prerequisite"),
        Empire && Empire->ResearchGoalTechId == Goal->Id && Empire->ResearchTechId == Path.front())) { return false; }

    Shell->NativeTick(Geometry, .016f);
    SlateRoot->SlatePrepass(1.f);
    auto* Title = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CurrentResearchTitle")));
    auto* Meta = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CurrentResearchMeta")));
    const auto* First = FPaxResearchCatalog::Tech(Path.front());
    if (!TestNotNull(TEXT("Start-flow banner title exists"), Title)
        || !TestNotNull(TEXT("Start-flow banner meta exists"), Meta)
        || !TestNotNull(TEXT("The first goal step has a catalog entry"), First)) { return false; }
    const int64 WorkBefore = Session->GetCampaign()->GetResearchWork(0, First->Id);
    for (int32 Tick = 0; Tick < 10; ++Tick) { Session->AdvanceForTesting(FPaxCampaign::TickSeconds); }
    Shell->NativeTick(Geometry, .016f);
    SlateRoot->SlatePrepass(1.f);
    TestTrue(TEXT("The first prerequisite advances through the real clock after start"),
        Session->GetCampaign()->GetResearchWork(0, First->Id) > WorkBefore);
    TestTrue(TEXT("The top-center banner names the active research after start"),
        Title->GetText().ToString().Contains(UTF8_TO_TCHAR(First->Name.c_str())));
    TestTrue(TEXT("The start-flow banner stays large and names the stored goal"),
        Title->GetFont().Size >= 20.f && Meta->GetText().ToString().Contains(TEXT("Ziel:"))
        && Meta->GetText().ToString().Contains(UTF8_TO_TCHAR(Goal->Name.c_str())));
    return true;
}

// A save taken while a goal chain is running has to resume the same chain on a
// fresh start. The remaining steps run through the real clock without manual
// clicks, and the research auto-pause must not stop them between steps.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxResearchGoalSaveResumeTest, "Pax.Campaign.UI.ResearchGoalSaveResume",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxResearchGoalSaveResumeTest::RunTest(const FString& Parameters)
{
    UGameInstance* Instance = NewObject<UGameInstance>(GetTransientPackage());
    UPaxCampaignSubsystem* Source = NewObject<UPaxCampaignSubsystem>(Instance);
    FPaxCampaignSetup Setup; Setup.bExpandedCatalog = true; Setup.VisualStyle = 0;
    if (!TestTrue(TEXT("Goal resume source campaign starts"), Source->NewCampaign(Setup))) { return false; }
    Source->SetAutoPauseMaskForTesting(1u << static_cast<uint32>(EPaxCampaignEventKind::ResearchCompleted));
    Source->SetEmpireAIForTesting(1, false);
    const auto* Goal = FPaxResearchCatalog::TechByKey("ind_bergbau_3");
    if (!TestNotNull(TEXT("Resume goal exists"), Goal)) { return false; }
    const auto Path = Source->GetCampaign()->GetResearchGoalPath(0, Goal->Id);
    if (!TestTrue(TEXT("Resume goal path has several steps ending at the target"),
        Path.size() >= 3 && Path.back() == Goal->Id)) { return false; }
    FPaxCampaignCommand GoalCommand;
    GoalCommand.Kind = EPaxCampaignCommandKind::ResearchControl;
    GoalCommand.EmpireId = 0;
    GoalCommand.X = 3;
    GoalCommand.DefinitionId = Goal->Id;
    if (!TestTrue(TEXT("Goal selection starts the chain before saving"),
        Source->ApplyAuthorityCommand(GoalCommand, 0).Ok()
        && Source->GetCampaign()->FindEmpire(0)->ResearchTechId == Path.front())) { return false; }
    const int64 FirstEta = Source->GetCampaign()->GetResearchEtaTicks(0);
    if (!TestTrue(TEXT("The first goal step has a finite duration"), FirstEta > 0)) { return false; }
    Source->AdvanceForTesting((FirstEta + 1) * FPaxCampaign::TickSeconds);
    if (!TestTrue(TEXT("The running chain reaches the second step before saving"),
        Source->GetCampaign()->HasTech(0, Path.front())
        && Source->GetCampaign()->FindEmpire(0)->ResearchTechId == Path[1]
        && !Source->IsPaused())) { return false; }
    const FString Directory = FPaths::ProjectSavedDir() / TEXT("QualityUpgrade/ResearchGoalResume") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
    Source->SetSaveDirectoryForTesting(Directory);
    if (!TestTrue(TEXT("A running goal chain can be saved"), Source->SaveSlot(1))) { AddError(Source->GetLastError()); return false; }

    // The second subsystem is a fresh game start that loads the saved campaign.
    UGameInstance* RestartInstance = NewObject<UGameInstance>(GetTransientPackage());
    UPaxCampaignSubsystem* Loaded = NewObject<UPaxCampaignSubsystem>(RestartInstance);
    Loaded->SetSaveDirectoryForTesting(Directory);
    if (!TestTrue(TEXT("The saved goal chain loads on a fresh start"), Loaded->LoadSlot(1))) { AddError(Loaded->GetLastError()); return false; }
    Loaded->SetAutoPauseMaskForTesting(1u << static_cast<uint32>(EPaxCampaignEventKind::ResearchCompleted));
    Loaded->SetEmpireAIForTesting(1, false);
    const FPaxCampaignEmpire* Empire = Loaded->GetCampaign()->FindEmpire(0);
    if (!TestTrue(TEXT("Loading restores the goal and its running step"),
        Empire && Empire->ResearchGoalTechId == Goal->Id && Empire->ResearchTechId == Path[1])) { return false; }

    const double Begin = FPlatformTime::Seconds();
    int32 Completed = 1;
    for (int32 Guard = 0; Guard <= static_cast<int32>(Path.size()) && Empire && Empire->ResearchTechId != 0; ++Guard)
    {
        const int32 Active = Empire->ResearchTechId;
        if (!TestEqual(TEXT("The loaded chain resumes at the expected path step"), Active, Path[Completed])) { return false; }
        const int64 Eta = Loaded->GetCampaign()->GetResearchEtaTicks(0);
        if (!TestTrue(TEXT("The resumed step has a finite duration"), Eta > 0)) { return false; }
        Loaded->AdvanceForTesting((Eta + 1) * FPaxCampaign::TickSeconds);
        if (!TestTrue(TEXT("The resumed step completes through the real clock"), Loaded->GetCampaign()->HasTech(0, Active))) { return false; }
        ++Completed;
        Empire = Loaded->GetCampaign()->FindEmpire(0);
        if (Completed < static_cast<int32>(Path.size()))
        {
            TestEqual(TEXT("The next goal step starts automatically after loading"), Empire->ResearchTechId, Path[Completed]);
            TestEqual(TEXT("The loaded goal stays stored while prerequisites finish"), Empire->ResearchGoalTechId, Goal->Id);
            TestFalse(TEXT("The research-completion auto-pause does not stop the resumed chain"), Loaded->IsPaused());
        }
    }
    TestEqual(TEXT("The loaded goal chain completes every step"), Completed, static_cast<int32>(Path.size()));
    TestTrue(TEXT("The loaded goal chain finishes without a blocking tick loop"),
        FPlatformTime::Seconds() - Begin < 5.);
    if (Empire)
    {
        TestEqual(TEXT("The finished goal is cleared after reload"), Empire->ResearchGoalTechId, 0);
        TestEqual(TEXT("No extra project runs after the loaded goal finished"), Empire->ResearchTechId, 0);
    }
    return true;
}
