#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxGalaxyMapActor.h"
#include "PaxOrbitCamera.h"
#include "PaxShellActionButton.h"
#include "Tests/AutomationEditorCommon.h"
#include "UObject/Script.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSalvageScreenTest, "Pax.Campaign.UI.SalvageDecision",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxSalvageScreenTest::RunTest(const FString& Parameters)
{
    for (int32 RacePreset=2;RacePreset<=4;++RacePreset)
    {
    FEditorScriptExecutionGuard ScriptExecution;
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (!World) { return false; }
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog = true;
    Setup.PhysicalWorldVersion = 1;
    Setup.CombatFeedbackVersion = 1;
    Setup.ResearchPacingVersion = 1;
    Setup.SalvageVersion = 1;
    Setup.PlayerRace = *FPaxCampaignCatalog::RacePreset(RacePreset);
    if (!Session->NewCampaign(Setup))
    {
        AddError(TEXT("Campaign with salvage could not start: ") + Session->GetLastError());
        return false;
    }
    Session->SetAutoPauseMaskForTesting(0);
    Session->SetEmpireAIForTesting(1, false);
    const FPaxCampaign* Domain = Session->GetCampaign();
    const int32 Player = Session->GetPlayerEmpireId();
    const auto Sites = Domain->GetVisibleSalvageSites(Player);
    if (!TestTrue(TEXT("A local signal has been reported"), !Sites.empty())) { return false; }
    const int32 SystemId = Sites.front().SystemId;
    FPaxCampaignCommand Move;
    Move.Kind = EPaxCampaignCommandKind::Move;
    Move.EmpireId = Player;
    Move.DestinationSystemId = SystemId;
    int32 HomeId = 0;
    for (const auto& Ship : Domain->GetState().Ships)
    {
        if (Ship.OwnerEmpireId != Player || Ship.Hull <= 0) { continue; }
        Move.ShipId = Ship.Id;
        if (Domain->CanCommand(Move)) { HomeId = Ship.SystemId; break; }
    }
    if (!TestTrue(TEXT("A local ship can jump to the reported signal"), HomeId > 0)) { return false; }

    // A reported signal is a coordinate, not knowledge of its star system.
    // Scout it and return through authority commands so the remote-panel checks
    // cover a legitimately explored site with no own ship currently on station.
    Session->SetUserPaused(false);
    if (!TestTrue(TEXT("The scouting trip uses the actual movement command"),Session->SubmitCommand(Move))) { return false; }
    Session->AdvanceForTesting(90.0);
    if (!TestTrue(TEXT("Scout arrival discovers the salvage system"),Domain->IsSystemDiscovered(Player,SystemId))) { return false; }
    FPaxCampaignCommand Return=Move;Return.DestinationSystemId=HomeId;
    if (!TestTrue(TEXT("The scout can return home before the remote-panel checks"),Session->SubmitCommand(Return))) { return false; }
    Session->AdvanceForTesting(90.0);
    const auto* Returned=Domain->FindShip(Move.ShipId);
    if (!TestTrue(TEXT("The remote site has been explored and its scout has really left"),Returned&&Returned->SystemId==HomeId&&Returned->TransitTicks==0)) { return false; }
    Session->SetUserPaused(true);

    auto* Map = World->SpawnActor<APaxGalaxyMapActor>();
    auto* Rig = World->SpawnActor<APaxGalaxyCameraRig>();
    if (!Map || !Rig) { return false; }
    Map->BuildGalaxy(Setup.Seed, Setup.SystemCount);
    Map->BindCampaign(Session.Get());
    Map->SetOrbitCamera(Rig->GetOrbitComponent());
    TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(), UPaxAppShellWidget::StaticClass()));
    if (!TestNotNull(TEXT("Campaign shell"), Shell.Get())) { return false; }
    Shell->BindCampaign(Session.Get());
    Shell->SkipStudioIntro();
    Shell->ShowScreen(EPaxAppScreen::Galaxy);
    auto* Signal = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("SalvageSignal")));
    if (!TestNotNull(TEXT("Known signal has a galaxy overview shortcut"), Signal)) { return false; }
    auto* SignalHint=Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("SalvageSignalHint")));
    if (TestNotNull(TEXT("Signal previews the decision before travel"),SignalHint))
    {
        const FString Preview=SignalHint->GetText().ToString();
        TestTrue(TEXT("The signal explains a ship is needed and compares the real reward alternatives"),
            Preview.Contains(TEXT("Schiff")) && Preview.Contains(TEXT("100 Energie"))
            && Preview.Contains(TEXT("70 Leg.")) && Preview.Contains(TEXT("20 FP/Min")) && Preview.Contains(TEXT("ODER")));
    }
    int32 FocusRequested = 0;
    Shell->OnSystemFocusRequested.AddLambda([&FocusRequested](int32 Id) { FocusRequested = Id; });
    Signal->OnClicked.Broadcast();
    TestEqual(TEXT("Shortcut uses the existing system navigation route"), FocusRequested, SystemId);
    Map->EnterSystemView(SystemId);
    Shell->SetHoloContext(Map, Rig->GetOrbitComponent(), nullptr, nullptr);
    const TSharedRef<SWidget> SlateRoot = Shell->TakeWidget();

    auto* Panel = Shell->WidgetTree->FindWidget(TEXT("SalvagePanel"));
    auto* Materials = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("SalvageMaterials")));
    auto* Research = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("SalvageResearch")));
    auto* Status = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("SalvageStatus")));
    auto* ChoiceNotice=Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("SalvageChoiceNotice")));
    auto* ResearchHint=Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("SalvageResearchHint")));
    if (!TestNotNull(TEXT("Actual signal panel"), Panel)
        || !TestNotNull(TEXT("Actual resource action"), Materials)
        || !TestNotNull(TEXT("Actual research action"), Research)
        || !TestNotNull(TEXT("Actual status readout"), Status)
        || !TestNotNull(TEXT("The choice is explained"),ChoiceNotice)
        || !TestNotNull(TEXT("The research timer is explained"),ResearchHint)) { return false; }
    TestTrue(TEXT("The two alternatives are explicitly mutually exclusive"),ChoiceNotice->GetText().ToString().Contains(TEXT("Nur eine")));
    TestTrue(TEXT("The timer warns when no project is running"),ResearchHint->GetText().ToString().Contains(TEXT("Keine Forschung aktiv")));
    TestTrue(TEXT("Reported remote find is visible"), Panel->IsVisible());
    TestFalse(TEXT("Resource option waits for a ship"), Materials->GetIsEnabled());
    TestFalse(TEXT("Research option waits for a ship"), Research->GetIsEnabled());
    TestTrue(TEXT("Remote find explains the missing ship"), Status->GetText().ToString().Contains(TEXT("Schiff")));

    Map->EnterSystemView(HomeId);
    Shell->SetHoloContext(Map, Rig->GetOrbitComponent(), nullptr, nullptr);
    TestFalse(TEXT("An unrelated system does not show the signal"), Panel->IsVisible());
    Map->EnterSystemView(SystemId);
    Shell->SetHoloContext(Map, Rig->GetOrbitComponent(), nullptr, nullptr);
    if (!TestTrue(TEXT("The campaign accepts the real move order"), Session->SubmitCommand(Move))) { return false; }
    Session->SetUserPaused(false);
    Session->AdvanceForTesting(90.0);
    const auto* Ship = Domain->FindShip(Move.ShipId);
    if (!TestTrue(TEXT("The ship has actually arrived"), Ship && Ship->SystemId == SystemId && Ship->TransitTicks == 0)) { return false; }
    Map->LeaveSystemView();
    Shell->SetHoloContext(Map, Rig->GetOrbitComponent(), nullptr, nullptr);
    TestTrue(TEXT("The overview explains the next step once a ship is ready on site"),
        SignalHint->GetText().ToString().Contains(TEXT("Schiff bereit"))
        && SignalHint->GetText().ToString().Contains(TEXT("System öffnen")));
    Map->EnterSystemView(SystemId);
    Shell->SetHoloContext(Map, Rig->GetOrbitComponent(), nullptr, nullptr);
    TestTrue(TEXT("Both decisions are available on arrival"), Materials->GetIsEnabled() && Research->GetIsEnabled());

    FPaxCampaignCommand StartResearch;StartResearch.Kind=EPaxCampaignCommandKind::Research;StartResearch.EmpireId=Player;
    for (const auto& Tech:FPaxCampaignCatalog::Technologies())
    {if (Domain->CanResearch(Player,Tech.Id).Ok()) {StartResearch.DefinitionId=Tech.Id;break;}}
    if (!TestTrue(TEXT("A real research project can be started before choosing the bonus"),
        StartResearch.DefinitionId>0 && Session->SubmitCommand(StartResearch))) {return false;}
    TestTrue(TEXT("The warning updates when research is running"),ResearchHint->GetText().ToString().Contains(TEXT("laufender Forschung")));

    Research->OnClicked.Broadcast();
    const auto Claimed = Domain->GetVisibleSalvageSites(Player);
    if (!TestTrue(TEXT("Claim remains readable after resolving the find"), !Claimed.empty())) { return false; }
    TestEqual(TEXT("Click sent the research choice to the authoritative campaign"),
        static_cast<int32>(Claimed.front().Choice), static_cast<int32>(EPaxSalvageChoice::Research));
    const auto Remaining = Domain->GetSalvageResearchTicksRemaining(Player);
    TestTrue(TEXT("On-site analysis shows the timed research gain"), Remaining > 0 && Status->GetText().ToString().Contains(TEXT("FP/Min")));
    TestFalse(TEXT("A resolved find disables the alternative"), Materials->GetIsEnabled());
    Materials->OnClicked.Broadcast();
    TestEqual(TEXT("A stale click does not change the grant"), Domain->GetSalvageResearchTicksRemaining(Player), Remaining);

    Map->LeaveSystemView();
    Shell->SetHoloContext(Map, Rig->GetOrbitComponent(), nullptr, nullptr);
    TestFalse(TEXT("Galaxy overview does not show system-local controls"), Panel->IsVisible());
    }
    return true;
}
