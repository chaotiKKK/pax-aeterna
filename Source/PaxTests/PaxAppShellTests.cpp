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
#include "Components/TextBlock.h"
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxShipyardModuleFilterTest, "Pax.Campaign.UI.ShipyardModuleFilter",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxShipyardModuleFilterTest::RunTest(const FString&)
{
    auto* Instance=NewObject<UGameInstance>(GetTransientPackage());
    auto* Session=NewObject<UPaxCampaignSubsystem>(Instance);
    auto* Shell=CreateWidget<UPaxAppShellWidget>(Instance,UPaxAppShellWidget::StaticClass());
    if (!TestNotNull(TEXT("Real shipyard filter fixture"),Shell)) {return false;}
    Shell->BindCampaign(Session);
    FPaxCampaignSetup Setup;Setup.bExpandedCatalog=true;
    if (!TestTrue(TEXT("Actual expanded campaign starts"),Session->NewCampaign(Setup))) {return false;}
    Shell->ShowScreen(EPaxAppScreen::Shipyard);
    const TSharedRef<SWidget> Root=Shell->TakeWidget();Root->SlatePrepass(1.f);
    const auto FindAction=[Shell](FName Action,int32 Id)
    {
        TArray<UWidget*> Widgets;Shell->WidgetTree->GetAllWidgets(Widgets);
        for (UWidget* Widget:Widgets)
        {
            auto* Control=Cast<UPaxShellActionButton>(Widget);
            if (Control&&Control->Action==Action&&Control->Id==Id) {return Control;}
        }
        return static_cast<UPaxShellActionButton*>(nullptr);
    };
    const auto ModuleButtons=[Shell]()
    {
        TArray<UPaxShellActionButton*> Result;TArray<UWidget*> Widgets;Shell->WidgetTree->GetAllWidgets(Widgets);
        for (UWidget* Widget:Widgets)
        {
            auto* Control=Cast<UPaxShellActionButton>(Widget);
            if (Control&&Control->Action==TEXT("Module")) {Result.Add(Control);}
        }
        return Result;
    };
    const auto Summary=[Shell]()
    {
        auto* Label=Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("ShipyardPartsSummary")));
        return Label?Label->GetText().ToString():FString();
    };
    int32 Expected[5]={};
    for (const auto& Module:FPaxCampaignCatalog::Modules())
    {
        if ((Module.Id>=1000)!=Setup.bExpandedCatalog) {continue;}
        ++Expected[0];
        if (Module.Kind==EPaxCampaignModuleKind::Weapon) {++Expected[1];}
        else if (Module.Kind==EPaxCampaignModuleKind::Shield||Module.Kind==EPaxCampaignModuleKind::Armour) {++Expected[2];}
        else if (Module.Kind==EPaxCampaignModuleKind::Engine) {++Expected[3];}
        else if (Module.Kind==EPaxCampaignModuleKind::Command||Module.Kind==EPaxCampaignModuleKind::Sensor) {++Expected[4];}
    }
    TestTrue(TEXT("The real expanded catalog has modules in every filter category"),Expected[0]>0&&Expected[1]>0&&Expected[2]>0&&Expected[3]>0&&Expected[4]>0);
    TestEqual(TEXT("The all-modules filter starts on the first page and reports the actual catalog size"),Summary(),
        FString::Printf(TEXT("Module 1–%d von %d · Filter Alle"),FMath::Min(12,Expected[0]),Expected[0]));
    for (int32 Filter=0;Filter<5;++Filter)
    {
        auto* Choice=FindAction(TEXT("PartsFilter"),Filter);
        if (!TestNotNull(TEXT("Every module filter has a real navigation control"),Choice)) {return false;}
        TestTrue(TEXT("Every module filter remains clickable"),Choice->GetIsEnabled());
    }
    if (Expected[0]>12)
    {
        auto* Next=FindAction(TEXT("PartsPage"),1);
        if (!TestNotNull(TEXT("The unrestricted module list offers its next page"),Next)) {return false;}
        Next->OnClicked.Broadcast();
        TestTrue(TEXT("The unrestricted list actually advances to page two"),Summary().StartsWith(TEXT("Module 13–")));
    }
    auto* Weapons=FindAction(TEXT("PartsFilter"),1);
    if (!TestTrue(TEXT("The weapons filter is available"),Weapons!=nullptr)) {return false;}
    Weapons->OnClicked.Broadcast();
    TestEqual(TEXT("Changing the filter resets pagination and reports the weapons count"),Summary(),
        FString::Printf(TEXT("Module 1–%d von %d · Filter Waffen"),FMath::Min(12,Expected[1]),Expected[1]));
    const auto WeaponButtons=ModuleButtons();
    TestEqual(TEXT("Only one page of weapons is rendered"),WeaponButtons.Num(),FMath::Min(12,Expected[1]));
    for (auto* Control:WeaponButtons)
    {
        const auto* Module=FPaxCampaignCatalog::Module(Control->Id);
        TestTrue(TEXT("The weapons filter never renders another module role"),Module&&Module->Kind==EPaxCampaignModuleKind::Weapon);
    }
    auto* Protection=FindAction(TEXT("PartsFilter"),2);
    if (!TestTrue(TEXT("The protection filter is available"),Protection!=nullptr)) {return false;}
    Protection->OnClicked.Broadcast();
    TestEqual(TEXT("The protection filter counts shields and armour together"),Summary(),
        FString::Printf(TEXT("Module 1–%d von %d · Filter Schutz"),FMath::Min(12,Expected[2]),Expected[2]));
    for (auto* Control:ModuleButtons())
    {
        const auto* Module=FPaxCampaignCatalog::Module(Control->Id);
        TestTrue(TEXT("The protection filter only renders defensive module roles"),Module&&(Module->Kind==EPaxCampaignModuleKind::Shield||Module->Kind==EPaxCampaignModuleKind::Armour));
    }
    for (const int32 Filter:{3,4})
    {
        auto* Choice=FindAction(TEXT("PartsFilter"),Filter);
        if (!TestTrue(TEXT("The remaining role filter is available"),Choice!=nullptr)) {return false;}
        Choice->OnClicked.Broadcast();
        const TCHAR* Label=Filter==3?TEXT("Antrieb"):TEXT("Spezial");
        TestEqual(TEXT("The remaining role filter reports its real catalog count"),Summary(),
            FString::Printf(TEXT("Module 1–%d von %d · Filter %s"),FMath::Min(12,Expected[Filter]),Expected[Filter],Label));
        const auto Rows=ModuleButtons();
        TestTrue(TEXT("Every role filter renders at least its first page"),Rows.Num()>0);
        for (auto* Control:Rows)
        {
            const auto* Module=FPaxCampaignCatalog::Module(Control->Id);
            const bool bExpected=Module&&(Filter==3?Module->Kind==EPaxCampaignModuleKind::Engine
                :(Module->Kind==EPaxCampaignModuleKind::Command||Module->Kind==EPaxCampaignModuleKind::Sensor));
            TestTrue(TEXT("The remaining role filters never render another module role"),bExpected);
        }
    }
    if (Expected[2]>12)
    {
        auto* ProtectionAgain=FindAction(TEXT("PartsFilter"),2);
        if (!TestTrue(TEXT("The paginated protection filter is available again"),ProtectionAgain!=nullptr)) {return false;}
        ProtectionAgain->OnClicked.Broadcast();
        auto* Next=FindAction(TEXT("PartsPage"),1);
        if (!TestNotNull(TEXT("The filtered list keeps its own next page"),Next)) {return false;}
        Next->OnClicked.Broadcast();
        TestTrue(TEXT("Filtered pagination reports the filtered range"),Summary().StartsWith(TEXT("Module 13–")));
        auto* WeaponsAgain=FindAction(TEXT("PartsFilter"),1);
        if (!TestTrue(TEXT("A second filter change is available"),WeaponsAgain!=nullptr)) {return false;}
        WeaponsAgain->OnClicked.Broadcast();
        TestTrue(TEXT("Changing filters from a later page returns to its first page"),Summary().StartsWith(TEXT("Module 1–")));
    }
    auto* All=FindAction(TEXT("PartsFilter"),0);
    if (!TestTrue(TEXT("The all filter remains available after filtering"),All!=nullptr)) {return false;}
    All->OnClicked.Broadcast();
    TestTrue(TEXT("Returning to all modules restores the unrestricted first page"),Summary().StartsWith(TEXT("Module 1–")));
    return true;
}
