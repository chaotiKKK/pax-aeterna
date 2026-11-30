#include "Misc/AutomationTest.h"
#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "Engine/GameInstance.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxShellActionButton.h"
#include "UObject/Package.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxFleetManagementTest, "Pax.Campaign.UI.FleetManagement",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxFleetManagementTest::RunTest(const FString& Parameters)
{
    auto* Instance = NewObject<UGameInstance>(GetTransientPackage());
    auto* Session = NewObject<UPaxCampaignSubsystem>(Instance);
    auto* Shell = CreateWidget<UPaxAppShellWidget>(Instance, UPaxAppShellWidget::StaticClass());
    if (!TestNotNull(TEXT("Fleet console exists"), Shell)) { return false; }
    Shell->BindCampaign(Session);
    Shell->SkipStudioIntro();
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog = true;
    Setup.PhysicalWorldVersion = 1;
    Setup.CombatFeedbackVersion = 1;
    Setup.ResearchPacingVersion = 1;
    Setup.SalvageVersion = 1;
    Setup.FreeTravelVersion = 1;
    if (!TestTrue(TEXT("The current direct travel campaign starts in the shell"), Session->NewCampaign(Setup))) { return false; }
    Shell->ShowScreen(EPaxAppScreen::Fleet);
    TArray<UWidget*> Widgets;
    Shell->WidgetTree->GetAllWidgets(Widgets);
    bool bDirectMapHelp = false;
    bool bShipList = false;
    bool bObsoleteLabel = false;
    bool bObsoleteAction = false;
    int32 FleetSlots = 0;
    for (const auto* Widget : Widgets)
    {
        if (const auto* Label = Cast<UTextBlock>(Widget))
        {
            const FString Caption = Label->GetText().ToString();
            bDirectMapHelp |= Caption.Contains(TEXT("rechtsklicken")) && Caption.Contains(TEXT("halten"));
            bObsoleteLabel |= Caption.Contains(TEXT("Sprungplanung")) || Caption.Contains(TEXT("Flottenroute"))
                || Caption.Contains(TEXT("Wegpunkt")) || Caption.Contains(TEXT("Treibstoff"));
        }
        if (const auto* Action = Cast<UPaxShellActionButton>(Widget))
        {
            const FString Kind = Action->Action.ToString();
            bObsoleteAction |= Kind.StartsWith(TEXT("FleetJump")) || Kind.StartsWith(TEXT("FleetRoute"));
            bShipList |= Action->Action == TEXT("SelectShip");
            FleetSlots += Action->Action == TEXT("FleetGroup") ? 1 : 0;
        }
    }
    TestTrue(TEXT("Direct mouse and touch instructions are shown"), bDirectMapHelp);
    TestFalse(TEXT("Fleet labels omit retired travel systems"), bObsoleteLabel);
    TestFalse(TEXT("Fleet route actions cannot be reached"), bObsoleteAction);
    TestTrue(TEXT("Normal ship selection is available"), bShipList);
    TestEqual(TEXT("All numbered fleet slots remain accessible"), FleetSlots, 9);

    Shell->ShowScreen(EPaxAppScreen::Research);
    Widgets.Reset();
    Shell->WidgetTree->GetAllWidgets(Widgets);
    UPaxShellActionButton* Fusion = nullptr;
    for (auto* Widget : Widgets)
    {
        auto* Button = Cast<UPaxShellActionButton>(Widget);
        if (Button && Button->Action == TEXT("ResearchSelect") && Button->Id == 1073) { Fusion = Button; break; }
    }
    if (!TestNotNull(TEXT("Fusion research project remains accessible"), Fusion)) { return false; }
    Fusion->OnClicked.Broadcast();
    Widgets.Reset();
    Shell->WidgetTree->GetAllWidgets(Widgets);
    bool bDepotVisible = false;
    bool bOldDepotVisible = false;
    for (auto* Widget : Widgets)
    {
        const auto* Label = Cast<UTextBlock>(Widget);
        if (!Label) { continue; }
        const FString Caption = Label->GetText().ToString();
        bDepotVisible |= Caption.Contains(TEXT("Versorgungsdepot"));
        bOldDepotVisible |= Caption.Contains(TEXT("Treibstoffdepot"));
    }
    TestTrue(TEXT("Research surfaces the same orbital unlock as a supply depot"), bDepotVisible);
    TestFalse(TEXT("The old fuel-specific name cannot leak through the research catalog"), bOldDepotVisible);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxFleetGroupTouchAssignmentTest, "Pax.Campaign.UI.FleetGroupTouchAssignment",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxFleetGroupTouchAssignmentTest::RunTest(const FString& Parameters)
{
    auto* Instance = NewObject<UGameInstance>(GetTransientPackage());
    auto* Session = NewObject<UPaxCampaignSubsystem>(Instance);
    auto* Shell = CreateWidget<UPaxAppShellWidget>(Instance, UPaxAppShellWidget::StaticClass());
    if (!TestNotNull(TEXT("Fleet console exists"), Shell)) { return false; }
    Shell->BindCampaign(Session);
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog = true;
    if (!TestTrue(TEXT("Standard campaign starts"), Session->NewCampaign(Setup))) { return false; }

    const auto* Domain = Session->GetCampaign();
    const int32 Player = Session->GetPlayerEmpireId();
    TArray<int32> Ships;
    for (const auto& Ship : Domain->GetState().Ships)
    {
        if (Ship.OwnerEmpireId == Player && Ship.Hull > 0) { Ships.Add(Ship.Id); }
    }
    if (!TestEqual(TEXT("Two local ships available"), Ships.Num(), 2)) { return false; }
    TArray<int32> Selection{Ships[0]};
    TArray<TPair<int32, bool>> Requests;
    Shell->OnFleetGroupRequested.AddLambda([&](int32 Number, bool bAssign)
    {
        Requests.Emplace(Number, bAssign);
        if (bAssign)
        {
            FPaxCampaignCommand Command;
            Command.Kind = EPaxCampaignCommandKind::FleetAssign;
            Command.DefinitionId = Number;
            Command.ShipIds.assign(Selection.begin(), Selection.end());
            TestTrue(TEXT("The ordinary session accepts the assignment"), Session->SubmitCommand(Command));
        }
    });

    Shell->ShowScreen(EPaxAppScreen::Fleet);
    Shell->SetFleetSelection(Selection);
    const auto Toggle = [&]() { return Cast<UPaxShellActionButton>(Shell->GetWidgetFromName(TEXT("FleetGroupAssignMode"))); };
    UPaxShellActionButton* Number = nullptr;
    TArray<UWidget*> Widgets;
    Shell->WidgetTree->GetAllWidgets(Widgets);
    for (auto* Widget : Widgets)
    {
        auto* Button = Cast<UPaxShellActionButton>(Widget);
        if (Button && Button->Action == TEXT("FleetGroup") && Button->Id == 3) { Number = Button; break; }
    }
    if (!TestNotNull(TEXT("Assignment mode uses a native action"), Toggle())
        || !TestNotNull(TEXT("Existing number-3 fleet button"), Number)) { return false; }

    const auto Tap = [&](bool bAssign)
    {
        const int32 PriorCount = Requests.Num();
        Number->OnClicked.Broadcast();
        return TestTrue(TEXT("Number button uses the existing fleet-request path"), Requests.Num() == PriorCount + 1
            && Requests.Last().Key == 3 && Requests.Last().Value == bAssign);
    };
    if (!Tap(false)) { return false; }
    Toggle()->OnClicked.Broadcast();
    const auto* Hint = Cast<UTextBlock>(Shell->GetWidgetFromName(TEXT("CampaignSelectionCount")));
    TestTrue(TEXT("Armed mode advertises how to choose a slot"), Hint && Hint->GetText().ToString().Contains(TEXT("1–9")));
    if (!Tap(true)) { return false; }
    const auto* Fleet = Domain->GetFleet(Player, 3);
    TestTrue(TEXT("Tap assigned the first ship to an empty slot"), Fleet && Fleet->ShipIds == std::vector<int32_t>{Ships[0]});
    if (!Tap(false)) { return false; }

    Selection = {Ships[1]};
    Shell->SetFleetSelection(Selection);
    Toggle()->OnClicked.Broadcast();
    if (!Tap(true)) { return false; }
    Fleet = Domain->GetFleet(Player, 3);
    TestTrue(TEXT("Explicit mode can also replace a populated slot"), Fleet && Fleet->ShipIds == std::vector<int32_t>{Ships[1]});

    Toggle()->OnClicked.Broadcast();
    Toggle()->OnClicked.Broadcast();
    if (!Tap(false)) { return false; }
    Toggle()->OnClicked.Broadcast();
    Shell->ShowScreen(EPaxAppScreen::Galaxy);
    Shell->ShowScreen(EPaxAppScreen::Fleet);
    if (!Tap(false)) { return false; }
    Toggle()->OnClicked.Broadcast();
    Shell->SetFleetSelection({});
    Shell->SetFleetSelection(Selection);
    return Tap(false);
}
