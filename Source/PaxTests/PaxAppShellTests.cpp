#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "Engine/GameInstance.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/WidgetSwitcher.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxShellActionButton.h"
#include "Components/EditableTextBox.h"
#include "Components/Border.h"
#include "InputCoreTypes.h"
#include "Input/Events.h"
#include "Widgets/SWidget.h"

// A miswired New/Back action, an enabled Save without a campaign, or simultaneous
// pages must break this fixture. Reflection allows the same fixture to run RED
// before the new shell class is introduced.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxAppShellRoutingTest, "Pax.Campaign.UI.TitleRouting",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxAppShellRoutingTest::RunTest(const FString& Parameters)
{
    UClass* ShellClass = FindObject<UClass>(nullptr, TEXT("/Script/PaxGame.PaxAppShellWidget"));
    if (!TestNotNull(TEXT("Native campaign shell is available"), ShellClass)) { return false; }
    UGameInstance* Instance = NewObject<UGameInstance>(GetTransientPackage());
    UUserWidget* Shell = CreateWidget<UUserWidget>(Instance, ShellClass);
    if (!TestNotNull(TEXT("Shell can be created without starting a campaign"), Shell)) { return false; }
    UFunction* Build = Shell->FindFunction(TEXT("EnsureBuilt"));
    if (!TestNotNull(TEXT("Shell supports native construction"), Build)) { return false; }
    Shell->ProcessEvent(Build, nullptr);
    UWidgetTree* Tree = Shell->WidgetTree;
    if (!TestNotNull(TEXT("Shell has a real widget tree"), Tree)) { return false; }
    UWidgetSwitcher* Pages = Cast<UWidgetSwitcher>(Tree->FindWidget(TEXT("ShellPages")));
    UButton* NewGame = Cast<UButton>(Tree->FindWidget(TEXT("TitleNew")));
    UButton* Save = Cast<UButton>(Tree->FindWidget(TEXT("TitleSave")));
    if (!TestNotNull(TEXT("Single page host"), Pages)
        || !TestNotNull(TEXT("New campaign action"), NewGame)
        || !TestNotNull(TEXT("Save campaign action"), Save)) { return false; }
    TestFalse(TEXT("No campaign cannot be saved"), Save->GetIsEnabled());
    TestEqual(TEXT("Normal startup presents the title"), Pages->GetActiveWidget()->GetFName(), FName(TEXT("TitlePage")));
    NewGame->OnClicked.Broadcast();
    TestEqual(TEXT("New opens setup rather than starting immediately"), Pages->GetActiveWidget()->GetFName(), FName(TEXT("NewGamePage")));
    UButton* Back = Cast<UButton>(Tree->FindWidget(TEXT("NewGameBack")));
    if (!TestNotNull(TEXT("Setup can be cancelled"), Back)) { return false; }
    Back->OnClicked.Broadcast();
    TestEqual(TEXT("Cancel returns to title"), Pages->GetActiveWidget()->GetFName(), FName(TEXT("TitlePage")));
    TestFalse(TEXT("Cancelled setup did not create a campaign"), Save->GetIsEnabled());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxAppShellCommandFlowTest, "Pax.Campaign.UI.CommandFlow",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxAppShellCommandFlowTest::RunTest(const FString& Parameters)
{
    UGameInstance* Instance = NewObject<UGameInstance>(GetTransientPackage());
    UPaxCampaignSubsystem* Session = NewObject<UPaxCampaignSubsystem>(Instance);
    UPaxAppShellWidget* Shell = CreateWidget<UPaxAppShellWidget>(Instance, UPaxAppShellWidget::StaticClass());
    if (!TestNotNull(TEXT("Real campaign UI fixture"), Shell)) { return false; }
    Shell->BindCampaign(Session);
    auto FindAction = [Shell](FName Action, int32 Id = 0) -> UPaxShellActionButton*
    {
        TArray<UWidget*> Widgets;
        Shell->WidgetTree->GetAllWidgets(Widgets);
        for (UWidget* Widget : Widgets)
        {
            auto* Control = Cast<UPaxShellActionButton>(Widget);
            if (Control && Control->Action == Action && Control->Id == Id) { return Control; }
        }
        return nullptr;
    };
    // Preserve the original paid-command/revision regression under its original
    // ruleset. New-game setup and the expanded flow have their own fixture.
    FPaxCampaignSetup LegacySetup;LegacySetup.bExpandedCatalog=false;
    if (!TestTrue(TEXT("Original ruleset fixture starts"),Session->NewCampaign(LegacySetup))) {return false;}
    Shell->ShowScreen(EPaxAppScreen::Galaxy);
    TestTrue(TEXT("Successful start opens Galaxy"), Shell->GetScreen() == EPaxAppScreen::Galaxy);
    Shell->ShowScreen(EPaxAppScreen::Shipyard);
    auto* Flagship = FindAction(TEXT("Hull"), 5);
    if (!TestNotNull(TEXT("Locked command hull remains visible"), Flagship)) { return false; }
    TestFalse(TEXT("Unresearched flagship cannot be equipped"), Flagship->GetIsEnabled());
    auto OpenShipyardView = [this,&FindAction](int32 Id)
    {
        auto* View=FindAction(TEXT("ShipyardView"),Id);
        if (!TestNotNull(TEXT("Actual local shipyard tab"),View)) {return false;}
        View->OnClicked.Broadcast();return true;
    };
    if (!OpenShipyardView(1)) {return false;}
    auto* BuildShip = FindAction(TEXT("BuildShip"));
    if (!TestNotNull(TEXT("Actual ship build control"), BuildShip)) { return false; }
    TestFalse(TEXT("Shipbuilding is gated before industry and a yard"), BuildShip->GetIsEnabled());
    Shell->ShowScreen(EPaxAppScreen::Research);
    auto* Industry = FindAction(TEXT("Research"), 1);
    if (!TestNotNull(TEXT("Industry research control"), Industry)) { return false; }
    if (!TestTrue(TEXT("Industry is initially researchable"), Industry->GetIsEnabled())) { return false; }
    Industry->OnClicked.Broadcast();
    TestEqual(TEXT("The button starts actual industry research"), Session->GetCampaign()->FindEmpire(0)->ResearchTechId, 1);
    Session->AdvanceForTesting(3.0);
    if (!TestTrue(TEXT("Actual research completes through the campaign clock"), Session->GetCampaign()->HasTech(0, 1))) { return false; }
    Shell->Refresh();
    auto* Pause = FindAction(TEXT("Pause"));
    if (!TestNotNull(TEXT("The header can acknowledge research autopause"), Pause)) { return false; }
    if (Session->IsPaused()) { Pause->OnClicked.Broadcast(); }
    Shell->ShowScreen(EPaxAppScreen::Planet);
    auto* Yard = FindAction(TEXT("Build"), 5);
    if (!TestNotNull(TEXT("Planet yard construction control"), Yard)) { return false; }
    if (!TestTrue(TEXT("Industry unlocks the real yard construction"), Yard->GetIsEnabled())) { return false; }
    Yard->OnClicked.Broadcast();
    Session->AdvanceForTesting(6.0);
    TestTrue(TEXT("Completed yard permits actual ship commands"), Session->GetCampaign()->CanShip(0, Shell->GetSelectedPlanetId(), 1).Ok());
    Shell->ShowScreen(EPaxAppScreen::Shipyard);
    if (!OpenShipyardView(0)) {return false;}
    auto* Name = Cast<UEditableTextBox>(Shell->WidgetTree->FindWidget(TEXT("CampaignDesignName")));
    if (!TestNotNull(TEXT("Editable own design name"), Name)) { return false; }
    const FText DesignName = FText::FromString(TEXT("Pruefflotte"));
    Name->SetText(DesignName);
    Name->OnTextCommitted.Broadcast(DesignName, ETextCommit::OnEnter);
    auto* SaveDesign = FindAction(TEXT("SaveDesign"));
    if (!TestNotNull(TEXT("Save own design control"), SaveDesign)) { return false; }
    SaveDesign->OnClicked.Broadcast();
    const int32 DesignId = Shell->GetDraftDesign().Id;
    if (!TestTrue(TEXT("The saved draft receives a stable ID"), DesignId > 0)) { return false; }
    TestEqual(TEXT("The first UI-saved revision is one"), Shell->GetDraftDesign().Revision, 1);
    if (!OpenShipyardView(1)) {return false;}
    BuildShip = FindAction(TEXT("BuildShip"));
    if (!TestNotNull(TEXT("Build control after saving"), BuildShip) || !TestTrue(TEXT("Saved researched design can be built at the yard"), BuildShip->GetIsEnabled())) { return false; }
    BuildShip->OnClicked.Broadcast();
    if (!OpenShipyardView(0)) {return false;}
    auto* AddKinetic = FindAction(TEXT("Module"), 1);
    if (!TestNotNull(TEXT("Add another researched kinetic module"), AddKinetic)) { return false; }
    AddKinetic->OnClicked.Broadcast();
    SaveDesign = FindAction(TEXT("SaveDesign"));
    if (!TestNotNull(TEXT("Revision save control"), SaveDesign)) { return false; }
    SaveDesign->OnClicked.Broadcast();
    TestEqual(TEXT("Editing after ordering creates revision two"), Shell->GetDraftDesign().Revision, 2);
    bool BoundOldRevision = false;
    for (const auto& Job : Session->GetCampaign()->GetState().Jobs)
    {
        if (Job.Kind == EPaxCampaignJobKind::Ship && Job.OwnerEmpireId == 0 && Job.DesignId == DesignId)
        {
            BoundOldRevision = true;
            TestEqual(TEXT("The accepted order keeps revision one"), Job.DesignRevision, 1);
        }
    }
    TestTrue(TEXT("The UI created an actual paid ship order"), BoundOldRevision);
    Session->AdvanceForTesting(6.0);
    bool BuiltOldRevision = false;
    for (const auto& Ship : Session->GetCampaign()->GetState().Ships)
    {
        if (Ship.OwnerEmpireId == 0 && Ship.DesignId == DesignId && Ship.Hull > 0)
        {
            BuiltOldRevision = true;
            TestEqual(TEXT("The completed ship uses the ordered revision"), Ship.DesignRevision, 1);
        }
    }
    TestTrue(TEXT("The real clock completes the UI-ordered ship"), BuiltOldRevision);
    return true;
}

// The native preview-key boundary is what receives Escape in UIOnly mode,
// including when a text field/button owns focus. A PC key binding cannot do so.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxAppShellEscapeTest, "Pax.Campaign.UI.EscapeAndPause",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxAppShellEscapeTest::RunTest(const FString& Parameters)
{
    UGameInstance* Instance = NewObject<UGameInstance>(GetTransientPackage());
    UPaxCampaignSubsystem* Session = NewObject<UPaxCampaignSubsystem>(Instance);
    UPaxAppShellWidget* Shell = CreateWidget<UPaxAppShellWidget>(Instance, UPaxAppShellWidget::StaticClass());
    if (!TestNotNull(TEXT("Native shell fixture"), Shell)) { return false; }
    Shell->BindCampaign(Session);
    TestTrue(TEXT("UIOnly can give keyboard focus to the shell"), Shell->TakeWidget()->SupportsKeyboardFocus());
    const FKeyEvent Escape(EKeys::Escape, FModifierKeysState(), 0, false, 0, 0);
    Shell->ShowScreen(EPaxAppScreen::NewGame);
    TestTrue(TEXT("The real native preview-key path consumes Escape"), Shell->TakeWidget()->OnPreviewKeyDown(FGeometry(), Escape).IsEventHandled());
    TestTrue(TEXT("Escape cancels setup to title"), Shell->GetScreen() == EPaxAppScreen::Title);
    TestFalse(TEXT("Cancelling setup did not start a campaign"), Session->HasActiveGame());
    Shell->ShowScreen(EPaxAppScreen::Options);
    Shell->TakeWidget()->OnPreviewKeyDown(FGeometry(), Escape);
    TestTrue(TEXT("Options opened from title returns to title"), Shell->GetScreen() == EPaxAppScreen::Title);
    TArray<UWidget*> Widgets;
    Shell->WidgetTree->GetAllWidgets(Widgets);
    for (UWidget* Widget : Widgets)
    {
        auto* Control = Cast<UPaxShellActionButton>(Widget);
        if (Control && Control->Action == TEXT("AskQuit")) { Control->OnClicked.Broadcast(); break; }
    }
    auto* Modal = Cast<UBorder>(Shell->WidgetTree->FindWidget(TEXT("ShellConfirmation")));
    if (!TestNotNull(TEXT("Real confirmation overlay"), Modal)) { return false; }
    TestTrue(TEXT("Quit requests a confirmation"), Modal->GetVisibility() == ESlateVisibility::Visible);
    Shell->TakeWidget()->OnPreviewKeyDown(FGeometry(), Escape);
    TestTrue(TEXT("Escape dismisses only the confirmation"), Modal->GetVisibility() == ESlateVisibility::Collapsed && Shell->GetScreen() == EPaxAppScreen::Title);
    if (!TestTrue(TEXT("Real campaign starts"), Session->NewCampaign(FPaxCampaignSetup()))) { return false; }
    Shell->ShowScreen(EPaxAppScreen::Research);
    Session->SetUserPaused(true);
    Shell->ShowScreen(EPaxAppScreen::Options);
    Shell->TakeWidget()->OnPreviewKeyDown(FGeometry(), Escape);
    TestTrue(TEXT("Options opened from research returns to research"), Shell->GetScreen() == EPaxAppScreen::Research);
    TestTrue(TEXT("Closing a menu preserves user pause"), Session->IsPaused());
    Shell->TakeWidget()->OnPreviewKeyDown(FGeometry(), Escape);
    TestTrue(TEXT("A game page opens title on Escape"), Shell->GetScreen() == EPaxAppScreen::Title);
    Shell->ShowScreen(EPaxAppScreen::Options);
    Shell->TakeWidget()->OnPreviewKeyDown(FGeometry(), Escape);
    TestTrue(TEXT("Title-origin options still return to title with an active game"), Shell->GetScreen() == EPaxAppScreen::Title);
    Shell->TakeWidget()->OnPreviewKeyDown(FGeometry(), Escape);
    TestTrue(TEXT("Title resumes the previous game route"), Shell->GetScreen() == EPaxAppScreen::Research);
    TestTrue(TEXT("Resume preserves the separately requested manual pause"), Session->IsPaused());
    return true;
}
