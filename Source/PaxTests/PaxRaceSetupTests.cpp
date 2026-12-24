#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "Engine/GameInstance.h"
#include "Blueprint/WidgetTree.h"
#include "Components/ComboBoxString.h"
#include "Components/EditableTextBox.h"
#include "Components/TextBlock.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxShellActionButton.h"

// Exercise real setup controls and resulting authoritative racial state.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxNewGameRaceSetupTest,"Pax.Campaign.UI.RaceSetup",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FPaxNewGameRaceSetupTest::RunTest(const FString& Parameters)
{
    UGameInstance* Instance=NewObject<UGameInstance>(GetTransientPackage());
    UPaxCampaignSubsystem* Session=NewObject<UPaxCampaignSubsystem>(Instance);
    auto* Shell=CreateWidget<UPaxAppShellWidget>(Instance,UPaxAppShellWidget::StaticClass());
    if (!TestNotNull(TEXT("Actual race setup shell"),Shell)) {return false;}
    Shell->BindCampaign(Session);Shell->ShowScreen(EPaxAppScreen::NewGame);
    auto Find=[Shell](FName Action,int32 Id=0)->UPaxShellActionButton*
    {
        TArray<UWidget*> Widgets;Shell->WidgetTree->GetAllWidgets(Widgets);
        for (UWidget* Widget:Widgets)
        {auto* Button=Cast<UPaxShellActionButton>(Widget);if (Button&&Button->Action==Action&&Button->Id==Id) {return Button;}}
        return nullptr;
    };
    TestEqual(TEXT("New-game catalog provides exactly the three canonical races"),static_cast<int32>(FPaxCampaignCatalog::ExpandedRaces().size()),3);
    for (const auto& Race:FPaxCampaignCatalog::ExpandedRaces())
    {TestNotNull(TEXT("Every actual catalog race has its own setup action"),Find(TEXT("Race"),Race.PresetId));}
    for (int32 Style=0;Style<3;++Style)
    {TestNull(TEXT("Race and ship style are not independent controls"),Find(TEXT("VisualStyle"),Style));}
    const TCHAR* Keys[]={TEXT("terran"),TEXT("organisch"),TEXT("kristallin")};
    UPaxShellActionButton* Start=nullptr;
    for (const auto& Race:FPaxCampaignCatalog::ExpandedRaces())
    {
        Shell->ShowScreen(EPaxAppScreen::NewGame);
        auto* Choice=Find(TEXT("Race"),Race.PresetId);
        if (!TestNotNull(TEXT("Actual canonical race choice"),Choice)) {return false;}
        Choice->OnClicked.Broadcast();const bool WasActive=Session->HasActiveGame();
        Start=Find(TEXT("AskStart"));if (!TestNotNull(TEXT("Actual campaign start action"),Start)) {return false;}Start->OnClicked.Broadcast();
        if (WasActive)
        {
            auto* Replace=Find(TEXT("StartNow"));if (!TestNotNull(TEXT("Starting over requests a real confirmation"),Replace)) {return false;}
            Replace->OnClicked.Broadcast();
        }
        if (!TestTrue(TEXT("A chosen canonical race starts a real campaign"),Session->HasActiveGame())) {return false;}
        TestEqual(TEXT("Ordinary new-game setup enables the current salvage profile"),
            Session->GetCampaign()->GetState().Setup.SalvageVersion, 1);
        TestEqual(TEXT("Ordinary new-game setup uses direct flight without propulsion costs"),
            Session->GetCampaign()->GetState().Setup.FreeTravelVersion, 1);
        TestEqual(TEXT("Ordinary new games start without the optional frontier colony"),
            Session->GetCampaign()->GetState().Setup.FrontierSectorVersion, 0);
        int32 OwnedColonies=0;
        for (const auto& Planet:Session->GetCampaign()->GetState().Planets)
        { if (Planet.OwnerEmpireId==0&&!Planet.bDestroyed) {++OwnedColonies;} }
        TestEqual(TEXT("A default new game owns exactly its home colony"),OwnedColonies,1);
        TestEqual(TEXT("Ordinary new-game setup enables individual distance tactics"),
            Session->GetCampaign()->GetState().Setup.RangeTacticsVersion, 1);
        TestEqual(TEXT("New campaigns enable individual escort orders"), Session->GetCampaign()->GetState().Setup.EscortVersion, 1);
        TestEqual(TEXT("Ordinary new games have no planned fleet waypoints"),
            Session->GetCampaign()->GetState().Setup.FleetRoutingVersion, 0);
        TestFalse(TEXT("Every canonical race starts with a visible salvage signal"),
            Session->GetCampaign()->GetVisibleSalvageSites(0).empty());
        const int32 Style=Race.PresetId-2;
        TestEqual(TEXT("Canonical race controls the effective racial rules"),FString(UTF8_TO_TCHAR(Session->GetCampaign()->GetEmpireRaceKey(0).c_str())),FString(Keys[Style]));
        TestEqual(TEXT("Canonical race controls ship visuals"),Session->GetCampaign()->GetEmpireVisualStyle(0),Style);
    }
    Shell->ShowScreen(EPaxAppScreen::NewGame);
    auto* Custom=Find(TEXT("Race"),-1);if (!TestNotNull(TEXT("Custom race keeps explicit access"),Custom)) {return false;}Custom->OnClicked.Broadcast();
    auto* Basis=Cast<UComboBoxString>(Shell->WidgetTree->FindWidget(TEXT("CustomBaseRace")));
    auto* Name=Cast<UEditableTextBox>(Shell->WidgetTree->FindWidget(TEXT("CustomRaceName")));
    if (!TestNotNull(TEXT("Custom race chooses one canonical base race"),Basis)||!TestNotNull(TEXT("Custom race keeps its own name"),Name)) {return false;}
    TestEqual(TEXT("The base selector contains exactly three canonical bases"),Basis->GetOptionCount(),3);
    Basis->SetSelectedOption(TEXT("Organische"));
    Name->SetText(FText::FromString(TEXT("Abnahme-Kollektiv")));
    Start=Find(TEXT("AskStart"));if (!TestNotNull(TEXT("Custom setup can be started"),Start)) {return false;}Start->OnClicked.Broadcast();
    auto* Confirm=Find(TEXT("StartNow"));if (!TestNotNull(TEXT("Replacing the active campaign requires the actual confirmation"),Confirm)) {return false;}Confirm->OnClicked.Broadcast();
    const auto* Empire=Session->GetCampaign()->FindEmpire(0);
    if (!TestNotNull(TEXT("Custom player empire exists"),Empire)) {return false;}
    TestEqual(TEXT("The custom race preserves the chosen name"),FString(UTF8_TO_TCHAR(Empire->Race.Name.c_str())),FString(TEXT("Abnahme-Kollektiv")));
    TestEqual(TEXT("The organic base applies actual organic rules"),FString(UTF8_TO_TCHAR(Session->GetCampaign()->GetEmpireRaceKey(0).c_str())),FString(TEXT("organisch")));
    TestEqual(TEXT("The organic base applies organic ship visuals"),Session->GetCampaign()->GetEmpireVisualStyle(0),1);
    Shell->ShowScreen(EPaxAppScreen::NewGame);
    auto* Frontier=Find(TEXT("FrontierSetup"));
    if (!TestNotNull(TEXT("The optional frontier scenario has its own setup control"),Frontier)) {return false;}
    Frontier->OnClicked.Broadcast();
    Start=Find(TEXT("AskStart"));if (!TestNotNull(TEXT("The toggled setup can still start"),Start)) {return false;}Start->OnClicked.Broadcast();
    Confirm=Find(TEXT("StartNow"));if (!TestNotNull(TEXT("The toggled setup asks before replacing the active campaign"),Confirm)) {return false;}Confirm->OnClicked.Broadcast();
    TestEqual(TEXT("The explicit toggle enables the frontier scenario"),
        Session->GetCampaign()->GetState().Setup.FrontierSectorVersion,1);
    TestEqual(TEXT("The enabled scenario creates exactly one frontier site"),
        static_cast<int32>(Session->GetCampaign()->GetState().FrontierSectors.size()),1);
    int32 FrontierColonies=0;
    for (const auto& Planet:Session->GetCampaign()->GetState().Planets)
    { if (Planet.OwnerEmpireId==0&&!Planet.bDestroyed) {++FrontierColonies;} }
    TestEqual(TEXT("The enabled frontier scenario adds exactly one second colony"),FrontierColonies,2);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxPlanningPauseTest,"Pax.Campaign.UI.PlanningPause",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FPaxPlanningPauseTest::RunTest(const FString& Parameters)
{
    UGameInstance* Instance=NewObject<UGameInstance>(GetTransientPackage());
    UPaxCampaignSubsystem* Session=NewObject<UPaxCampaignSubsystem>(Instance);
    auto* Shell=CreateWidget<UPaxAppShellWidget>(Instance,UPaxAppShellWidget::StaticClass());
    if (!TestNotNull(TEXT("Actual shell for the planning pause"),Shell)) {return false;}
    Shell->BindCampaign(Session);Shell->ShowScreen(EPaxAppScreen::NewGame);
    auto FindAction=[Shell](FName Action)->UPaxShellActionButton*
    {
        TArray<UWidget*> Widgets;Shell->WidgetTree->GetAllWidgets(Widgets);
        for (UWidget* Widget:Widgets)
        {auto* Button=Cast<UPaxShellActionButton>(Widget);if (Button&&Button->Action==Action) {return Button;}}
        return nullptr;
    };
    auto* Start=FindAction(TEXT("AskStart"));
    if (!TestNotNull(TEXT("Real start action"),Start)) {return false;}
    Start->OnClicked.Broadcast();
    if (!TestTrue(TEXT("Interactive start creates the campaign"),Session->HasActiveGame())) {return false;}
    TestTrue(TEXT("Interactive start opens paused for planning"),Session->IsPaused());
    TestTrue(TEXT("Planning marker is set on the session"),Session->IsPlanningPausePending());
    TestEqual(TEXT("Planning opens on the galaxy workspace"),Shell->GetScreen(),EPaxAppScreen::Galaxy);
    auto* Overlay=Shell->WidgetTree->FindWidget(TEXT("PlanningPauseOverlay"));
    if (!TestNotNull(TEXT("Planning card exists in the shell"),Overlay)) {return false;}
    TestTrue(TEXT("Planning card is visible while time is paused"),Overlay->IsVisible());
    auto* PauseTitle=Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("PlanningPauseTitle")));
    TestTrue(TEXT("The planning body explains the pause"),PauseTitle&&!PauseTitle->GetText().ToString().IsEmpty());
    auto* StartClock=FindAction(TEXT("StartClock"));
    if (!TestNotNull(TEXT("Planning card offers the start-time action"),StartClock)) {return false;}
    TestTrue(TEXT("Start-time action is enabled"),StartClock->GetIsEnabled());
    StartClock->OnClicked.Broadcast();
    TestFalse(TEXT("Start time resumes the campaign clock"),Session->IsPaused());
    TestFalse(TEXT("Start time clears the planning marker"),Session->IsPlanningPausePending());
    TestFalse(TEXT("Planning card hides after time starts"),Overlay->IsVisible());
    auto* Pause=FindAction(TEXT("Pause"));
    if (!TestNotNull(TEXT("Header keeps its manual pause control"),Pause)) {return false;}
    Pause->OnClicked.Broadcast();
    TestTrue(TEXT("Manual pause still works after planning"),Session->IsPaused());
    TestFalse(TEXT("A manual pause does not reopen the planning card"),Overlay->IsVisible());
    Pause->OnClicked.Broadcast();
    TestFalse(TEXT("Manual pause toggles back to running time"),Session->IsPaused());
    // Direct subsystem starts keep their unpaused default for tests and LAN clients.
    FPaxCampaignSetup Setup;Setup.bExpandedCatalog=true;Setup.PhysicalWorldVersion=Setup.CombatFeedbackVersion=Setup.ResearchPacingVersion=1;
    Setup.PlayerRace=*FPaxCampaignCatalog::RacePreset(2);
    TestTrue(TEXT("Direct campaign start succeeds"),Session->NewCampaign(Setup));
    TestFalse(TEXT("Direct NewCampaign stays unpaused"),Session->IsPaused());
    TestFalse(TEXT("Direct NewCampaign sets no planning marker"),Session->IsPlanningPausePending());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxFrontierReplayToggleTest,"Pax.Campaign.UI.RaceSetup.FrontierReplayToggle",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FPaxFrontierReplayToggleTest::RunTest(const FString& Parameters)
{
    UGameInstance* Instance=NewObject<UGameInstance>(GetTransientPackage());
    UPaxCampaignSubsystem* Session=NewObject<UPaxCampaignSubsystem>(Instance);
    auto* Shell=CreateWidget<UPaxAppShellWidget>(Instance,UPaxAppShellWidget::StaticClass());
    if (!TestNotNull(TEXT("Actual replay setup shell"),Shell)) {return false;}
    Shell->BindCampaign(Session);Shell->ShowScreen(EPaxAppScreen::NewGame);
    auto Find=[Shell](FName Action)->UPaxShellActionButton*
    {
        TArray<UWidget*> Widgets;Shell->WidgetTree->GetAllWidgets(Widgets);
        for (UWidget* Widget:Widgets)
        {auto* Button=Cast<UPaxShellActionButton>(Widget);if (Button&&Button->Action==Action) {return Button;}}
        return nullptr;
    };
    auto* Frontier=Find(TEXT("FrontierSetup"));
    if (!TestNotNull(TEXT("Replay helper sees the actual frontier control"),Frontier)) {return false;}
    TestFalse(TEXT("Replay setup starts from the ordinary one-colony default"),Frontier->IsSelectionMarked());
    bool bChanged=false;FString Error;
    if (!TestTrue(TEXT("The same toggle path used by the playthrough succeeds"),Shell->EnsureFrontierScenarioEnabled(bChanged,Error)))
    {AddError(Error);return false;}
    TestTrue(TEXT("The first replay call actually flips the visible toggle"),bChanged);
    Frontier=Find(TEXT("FrontierSetup"));
    if (!TestNotNull(TEXT("The rebuilt page keeps the frontier control"),Frontier)) {return false;}
    TestTrue(TEXT("The visible control now reads enabled"),Frontier->IsSelectionMarked());
    bChanged=true;Error.Reset();
    if (!TestTrue(TEXT("A second replay call remains valid"),Shell->EnsureFrontierScenarioEnabled(bChanged,Error)))
    {AddError(Error);return false;}
    TestFalse(TEXT("An already enabled toggle is not clicked twice"),bChanged);
    auto* Start=Find(TEXT("AskStart"));
    if (!TestNotNull(TEXT("The replay setup can be started"),Start)) {return false;}
    Start->OnClicked.Broadcast();
    if (!TestTrue(TEXT("The replay setup starts a real campaign"),Session->HasActiveGame())) {return false;}
    TestEqual(TEXT("The replay helper enables the frontier scenario"),
        Session->GetCampaign()->GetState().Setup.FrontierSectorVersion,1);
    TestEqual(TEXT("The helper produces exactly one frontier site"),
        static_cast<int32>(Session->GetCampaign()->GetState().FrontierSectors.size()),1);
    int32 OwnedColonies=0;
    for (const auto& Planet:Session->GetCampaign()->GetState().Planets)
    { if (Planet.OwnerEmpireId==0&&!Planet.bDestroyed) {++OwnedColonies;} }
    TestEqual(TEXT("The helper produces the frontier colony beside Sol"),OwnedColonies,2);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxShipyardRaceOffersTest,"Pax.Campaign.UI.ShipyardRaceOffers",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FPaxShipyardRaceOffersTest::RunTest(const FString& Parameters)
{
    UGameInstance* Instance=NewObject<UGameInstance>(GetTransientPackage());
    UPaxCampaignSubsystem* Session=NewObject<UPaxCampaignSubsystem>(Instance);
    auto* Shell=CreateWidget<UPaxAppShellWidget>(Instance,UPaxAppShellWidget::StaticClass());
    if (!TestNotNull(TEXT("Actual shipyard shell"),Shell)) {return false;}
    Shell->BindCampaign(Session);
    auto HullActions=[Shell]()
    {
        TMap<int32,UPaxShellActionButton*> Actions;
        TArray<UWidget*> Widgets;Shell->WidgetTree->GetAllWidgets(Widgets);
        for (UWidget* Widget:Widgets)
        {
            auto* Button=Cast<UPaxShellActionButton>(Widget);
            if (Button&&Button->Action==TEXT("Hull")) {Actions.Add(Button->Id,Button);}
        }
        return Actions;
    };
    for (const auto& Race:FPaxCampaignCatalog::ExpandedRaces())
    {
        FPaxCampaignSetup Setup;Setup.bExpandedCatalog=true;Setup.PlayerRace=Race;
        if (!TestTrue(TEXT("Real racial campaign starts for shipyard offers"),Session->NewCampaign(Setup))) {return false;}
        Shell->ShowScreen(EPaxAppScreen::Shipyard);
        const auto* Domain=Session->GetCampaign();
        const std::string RaceKey=Domain->GetEmpireRaceKey(Session->GetPlayerEmpireId());
        const auto Actions=HullActions();
        int32 ExpectedCount=0,LockedOwnCount=0;
        TArray<FString> ForeignOffers;
        for (const auto& Hull:FPaxCampaignCatalog::Hulls())
        {
            if (Hull.Id<1000) {continue;}
            const bool BelongsToRace=Hull.RaceKey.empty()||Hull.RaceKey==RaceKey;
            if (!BelongsToRace)
            {if (Actions.Contains(Hull.Id)) {ForeignOffers.Add(UTF8_TO_TCHAR(Hull.Key.c_str()));}continue;}
            ++ExpectedCount;
            auto* const* Offered=Actions.Find(Hull.Id);
            if (TestNotNull(*FString::Printf(TEXT("Own/shared hull %s remains visible for %s"),UTF8_TO_TCHAR(Hull.Key.c_str()),UTF8_TO_TCHAR(RaceKey.c_str())),Offered?*Offered:nullptr)
                &&!Domain->HasTech(Session->GetPlayerEmpireId(),Hull.RequiredTechId))
            {
                ++LockedOwnCount;
                TestFalse(TEXT("Own future hull classes stay visible and research-locked"),(*Offered)->GetIsEnabled());
            }
        }
        TestEqual(*FString::Printf(TEXT("Shipyard offers exactly own/shared classes for %s"),UTF8_TO_TCHAR(RaceKey.c_str())),Actions.Num(),ExpectedCount);
        TestTrue(*FString::Printf(TEXT("Foreign racial hull offers are absent for %s: %s"),UTF8_TO_TCHAR(RaceKey.c_str()),*FString::Join(ForeignOffers,TEXT(", "))),ForeignOffers.IsEmpty());
        TestTrue(TEXT("Fixture exercises visible but not yet researched own classes"),LockedOwnCount>0);
    }
    FPaxCampaignSetup Legacy;Legacy.bExpandedCatalog=false;
    if (!TestTrue(TEXT("Real legacy campaign remains startable"),Session->NewCampaign(Legacy))) {return false;}
    Shell->ShowScreen(EPaxAppScreen::Shipyard);const auto LegacyActions=HullActions();int32 LegacyCount=0;
    for (const auto& Hull:FPaxCampaignCatalog::Hulls())
    {
        if (Hull.Id>=1000) {continue;}++LegacyCount;
        TestTrue(TEXT("Legacy shipyard retains every original hull class"),LegacyActions.Contains(Hull.Id));
    }
    TestEqual(TEXT("Legacy shipyard contains exactly its original classes"),LegacyActions.Num(),LegacyCount);
    return true;
}
