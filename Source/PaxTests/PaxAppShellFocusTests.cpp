#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "Misc/ScopeExit.h"
#include "Engine/GameInstance.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/ComboBoxString.h"
#include "Components/EditableTextBox.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/Events.h"
#include "InputCoreTypes.h"
#include "Widgets/SVirtualWindow.h"
#include "Widgets/Input/SComboBox.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxShellActionButton.h"

// A virtual Slate window exercises real keyboard focus and tunnelling without
// creating or moving any desktop window. The clicked setup control must stop
// receiving Space after its page has been hidden by the successful start.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignStartFocusTest,"Pax.Campaign.UI.StartFocusAndSpace",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FPaxCampaignStartFocusTest::RunTest(const FString& Parameters)
{
    if (!TestTrue(TEXT("Slate is initialized"),FSlateApplication::IsInitialized())) {return false;}
    UGameInstance* Instance=NewObject<UGameInstance>(GetTransientPackage());
    UPaxCampaignSubsystem* Session=NewObject<UPaxCampaignSubsystem>(Instance);
    UPaxAppShellWidget* Shell=CreateWidget<UPaxAppShellWidget>(Instance,UPaxAppShellWidget::StaticClass());
    if (!TestNotNull(TEXT("Real campaign shell"),Shell)) {return false;}
    Shell->BindCampaign(Session);
    const TSharedRef<SWidget> SlateRoot=Shell->TakeWidget();
    const TSharedRef<SVirtualWindow> Window=SNew(SVirtualWindow).Size(FVector2D(1920,1080));
    Window->SetIsFocusable(true);Window->SetContent(SlateRoot);
    FSlateApplication& App=FSlateApplication::Get();
    const TSharedPtr<SWidget> PreviousFocus=App.GetKeyboardFocusedWidget();
    App.RegisterVirtualWindow(Window);
    ON_SCOPE_EXIT
    {
        App.ClearKeyboardFocus();App.UnregisterVirtualWindow(Window);
        if (PreviousFocus.IsValid()) {App.SetKeyboardFocus(PreviousFocus);}
    };
    auto* NewGame=Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("TitleNew")));
    if (!TestNotNull(TEXT("Actual title new-game control"),NewGame)) {return false;}
    NewGame->OnClicked.Broadcast();Window->SlatePrepass(1.f);
    auto* Start=Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("StartCampaign")));
    if (!TestNotNull(TEXT("Actual setup start control"),Start)) {return false;}
    if (!TestTrue(TEXT("The actual start button can own Slate keyboard focus"),App.SetKeyboardFocus(Start->TakeWidget()))) {return false;}
    TestTrue(TEXT("Setup button really owns focus before activation"),Start->HasAnyUserFocus()||Start->HasFocusedDescendants());
    Start->OnClicked.Broadcast();Window->SlatePrepass(1.f);
    TestTrue(TEXT("Click starts a real campaign and opens the strategy page"),Session->HasActiveGame()&&Shell->GetScreen()==EPaxAppScreen::Galaxy);
    TestFalse(TEXT("Hidden setup button loses focus after entering strategy"),Start->HasAnyUserFocus()||Start->HasFocusedDescendants());
    auto* StartClock=Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("PlanningPauseStart")));
    if (!TestNotNull(TEXT("Planning card offers the start-time action"),StartClock)) {return false;}
    TestTrue(TEXT("Interactive start opens paused for planning"),Session->IsPaused()&&Session->IsPlanningPausePending());
    StartClock->OnClicked.Broadcast();Window->SlatePrepass(1.f);
    TestFalse(TEXT("Starting the planning clock resumes the campaign"),Session->IsPaused());
    const FKeyEvent Space(EKeys::SpaceBar,FModifierKeysState(),0,false,0,0);
    App.ProcessKeyDownEvent(Space);App.ProcessKeyUpEvent(Space);
    auto* Modal=Cast<UBorder>(Shell->WidgetTree->FindWidget(TEXT("ShellConfirmation")));
    if (!TestNotNull(TEXT("Real confirmation overlay"),Modal)) {return false;}
    TestTrue(TEXT("The first Space pauses the campaign"),Session->IsPaused());
    TestTrue(TEXT("Space does not reactivate the hidden new-game button"),Modal->GetVisibility()==ESlateVisibility::Collapsed);
    const FKeyEvent Repeat(EKeys::SpaceBar,FModifierKeysState(),0,true,0,0);
    SlateRoot->OnPreviewKeyDown(FGeometry(),Repeat);
    TestTrue(TEXT("Holding Space cannot repeatedly toggle pause"),Session->IsPaused());
    App.ProcessKeyDownEvent(Space);App.ProcessKeyUpEvent(Space);
    TestFalse(TEXT("A second deliberate Space resumes through the same pause path"),Session->IsPaused());

    Shell->ShowScreen(EPaxAppScreen::Research);Window->SlatePrepass(1.f);
    auto* Search=Cast<UEditableTextBox>(Shell->WidgetTree->FindWidget(TEXT("ResearchSearch")));
    if (!TestNotNull(TEXT("Live research search field"),Search)) {return false;}
    TestTrue(TEXT("Editable research text can own keyboard focus"),App.SetKeyboardFocus(Search->TakeWidget()));
    TestFalse(TEXT("A focused edit field retains its Space input"),SlateRoot->OnPreviewKeyDown(FGeometry(),Space).IsEventHandled());
    TestFalse(TEXT("Typing spaces does not pause the campaign"),Session->IsPaused());
    Shell->ShowScreen(EPaxAppScreen::Research);Window->SlatePrepass(1.f);
    auto* Line=Cast<UComboBoxString>(Shell->WidgetTree->FindWidget(TEXT("ResearchLineChoice")));
    // Existing screens may not yet name the combo, so locate it by its stable
    // option instead of making the fixture depend on a cosmetic widget name.
    if (!Line)
    {
        TArray<UWidget*> Widgets;Shell->WidgetTree->GetAllWidgets(Widgets);
        for (UWidget* Widget:Widgets)
        {auto* Choice=Cast<UComboBoxString>(Widget);if (Choice&&Choice->FindOptionIndex(TEXT("Alle Linien"))!=INDEX_NONE) {Line=Choice;break;}}
    }
    if (!TestNotNull(TEXT("Actual research-line dropdown"),Line)) {return false;}
    const auto SlateLine=StaticCastSharedPtr<SComboBox<TSharedPtr<FString>>>(Line->GetCachedWidget());
    if (!TestTrue(TEXT("The dropdown has a live Slate control"),SlateLine.IsValid())) {return false;}
    SlateLine->SetIsOpen(true);
    TestTrue(TEXT("The real dropdown popup opens"),Line->IsOpen());
    TestFalse(TEXT("An open dropdown retains keyboard input"),SlateRoot->OnPreviewKeyDown(FGeometry(),Space).IsEventHandled());
    SlateLine->SetIsOpen(false);
    Shell->ShowScreen(EPaxAppScreen::Title);
    auto* Quit=Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("TitleQuit")));
    if (!TestNotNull(TEXT("Actual quit control"),Quit)) {return false;}Quit->OnClicked.Broadcast();
    TestFalse(TEXT("A modal keeps Space for its own controls"),SlateRoot->OnPreviewKeyDown(FGeometry(),Space).IsEventHandled());
    return true;
}
