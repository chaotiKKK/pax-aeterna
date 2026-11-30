#include "Misc/AutomationTest.h"

#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxShellActionButton.h"
#include "PaxUiMotion.h"
#include "PaxUiTestSettings.h"
#include "Blueprint/WidgetTree.h"
#include "Components/EditableTextBox.h"
#include "Components/PanelWidget.h"
#include "Components/WidgetSwitcher.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/Events.h"
#include "InputCoreTypes.h"
#include "Misc/ScopeExit.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SVirtualWindow.h"

namespace
{
    /**
     * A shell painted inside a virtual window, with the on-screen branch forced on
     * so automation drives the very same tween the game runs. The real branch is
     * "owned by a player and painted"; forcing it keeps the animated path reachable
     * without a live viewport.
     */
    struct FAnimatedShell
    {
        TStrongObjectPtr<UPaxUiTestSettings> Settings;
        TStrongObjectPtr<UGameInstance> Instance;
        TStrongObjectPtr<UPaxCampaignSubsystem> Session;
        TStrongObjectPtr<UPaxAppShellWidget> Shell;
        TSharedPtr<SVirtualWindow> Window;
        FGeometry Viewport = FGeometry::MakeRoot(FVector2D(1280, 720), FSlateLayoutTransform());

        bool Build(FAutomationTestBase& Test)
        {
            if (GEngine == nullptr || !FSlateApplication::IsInitialized()) { return false; }
            Settings = TStrongObjectPtr<UPaxUiTestSettings>(NewObject<UPaxUiTestSettings>());
            Settings->SetInterfaceTheme(0);
            Settings->SetReducedMenuMotion(false);
            Instance = TStrongObjectPtr<UGameInstance>(NewObject<UGameInstance>());
            Session = TStrongObjectPtr<UPaxCampaignSubsystem>(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
            Shell = TStrongObjectPtr<UPaxAppShellWidget>(
                CreateWidget<UPaxAppShellWidget>(Instance.Get(), UPaxAppShellWidget::StaticClass()));
            if (!Test.TestNotNull(TEXT("Real campaign shell"), Shell.Get())) { return false; }
            Shell->BindCampaign(Session.Get());
            Shell->SkipStudioIntro();
            Window = SNew(SVirtualWindow).Size(FVector2D(1280, 720));
            Window->SetIsFocusable(true);
            Window->SetContent(Shell->TakeWidget());
            FSlateApplication::Get().RegisterVirtualWindow(Window.ToSharedRef());
            PaxUiMotion::SetSurfaceMotionOverrideForTesting(1);
            return true;
        }

        void Tick(float DeltaSeconds, int32 Steps = 1)
        {
            for (int32 Step = 0; Step < Steps; ++Step) { Shell->NativeTick(Viewport, DeltaSeconds); }
        }

        void Teardown()
        {
            FSlateApplication::Get().ClearKeyboardFocus();
            if (Window.IsValid()) { FSlateApplication::Get().UnregisterVirtualWindow(Window.ToSharedRef()); Window.Reset(); }
            PaxUiMotion::SetSurfaceMotionOverrideForTesting(-1);
            Shell.Reset();
            Session.Reset();
            Instance.Reset();
            Settings.Reset();
        }
    };

    UWidget* PageBody(UWidget* Page)
    {
        auto* Panel = Cast<UPanelWidget>(Page);
        return Panel && Panel->GetChildrenCount() > 0 ? Panel->GetChildAt(0) : nullptr;
    }

    UPaxShellActionButton* FindAction(UUserWidget* Shell, FName Action)
    {
        UPaxShellActionButton* Found = nullptr;
        Shell->WidgetTree->ForEachWidget([&](UWidget* Widget)
        {
            if (auto* Candidate = Cast<UPaxShellActionButton>(Widget); Candidate && Candidate->Action == Action)
            {
                Found = Candidate;
            }
        });
        return Found;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSurfaceCloseMotionTest, "Pax.Campaign.UI.SurfaceCloseMotion",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxSurfaceCloseMotionTest::RunTest(const FString&)
{
    TStrongObjectPtr<UGameUserSettings> PreviousSettings(GEngine ? GEngine->GameUserSettings : nullptr);
    ON_SCOPE_EXIT { if (GEngine) { GEngine->GameUserSettings = PreviousSettings.Get(); } };

    FAnimatedShell Rig;
    if (!Rig.Build(*this)) { Rig.Teardown(); return false; }
    ON_SCOPE_EXIT { Rig.Teardown(); };
    GEngine->GameUserSettings = Rig.Settings.Get();

    auto& Slate = FSlateApplication::Get();
    TestTrue(TEXT("The painted shell reports itself on screen"), Rig.Shell->IsRenderedOnScreen());
    TestTrue(TEXT("A painted shell animates its surfaces"), Rig.Shell->SurfaceMotionOn());

    auto* Quit = FindAction(Rig.Shell.Get(), TEXT("AskQuit"));
    auto* Modal = Rig.Shell->GetWidgetFromName(TEXT("ShellConfirmation"));
    auto* Layer = Rig.Shell->GetWidgetFromName(TEXT("ShellConfirmationLayer"));
    if (!TestNotNull(TEXT("Real confirmation frame"), Modal)
        || !TestNotNull(TEXT("Real confirmation layer"), Layer)
        || !TestNotNull(TEXT("Real title quit action"), Quit)) { return false; }

    Quit->OnClicked.Broadcast();
    Rig.Tick(.02f, 2);
    TestTrue(TEXT("The confirmation opens"), Modal->IsVisible());
    // Park focus on the shell itself so the return to the invoking action is observable.
    Slate.SetKeyboardFocus(Rig.Shell->TakeWidget());
    TestFalse(TEXT("Focus starts away from the invoking action"), Quit->HasAnyUserFocus());
    const int32 Baseline = Rig.Shell->GetCloseCollapseCount();

    const FKeyEvent Escape(EKeys::Escape, FModifierKeysState(), 0, false, 0, 0);
    Rig.Shell->TakeWidget()->OnPreviewKeyDown(FGeometry(), Escape);
    TestEqual(TEXT("A closing dialog leaves hit-testing at once"),
        Modal->GetVisibility(), ESlateVisibility::HitTestInvisible);
    TestEqual(TEXT("The layer stops taking input at once"),
        Layer->GetVisibility(), ESlateVisibility::HitTestInvisible);
    TestEqual(TEXT("The dialog is not collapsed before its out-tween ran"),
        Rig.Shell->GetCloseCollapseCount(), Baseline);

    Rig.Tick(.05f);
    const float Mid = Modal->GetRenderOpacity();
    TestTrue(TEXT("The dialog is visibly half faded mid-close"), Mid > 0.f && Mid < 1.f);
    TestEqual(TEXT("The collapsing dialog still cannot take input"),
        Modal->GetVisibility(), ESlateVisibility::HitTestInvisible);
    TestEqual(TEXT("The collapse callback has not run before the end"),
        Rig.Shell->GetCloseCollapseCount(), Baseline);
    TestFalse(TEXT("Keyboard focus has not returned before the collapse"), Quit->HasAnyUserFocus());

    Rig.Tick(.05f);
    Rig.Tick(.10f);
    TestEqual(TEXT("The dialog is collapsed after its table duration"),
        Modal->GetVisibility(), ESlateVisibility::Collapsed);
    TestEqual(TEXT("The confirmation layer is collapsed with it"), Layer->GetVisibility(), ESlateVisibility::Collapsed);
    TestEqual(TEXT("The collapse callback ran exactly once"), Rig.Shell->GetCloseCollapseCount(), Baseline + 1);
    TestTrue(TEXT("Keyboard focus returns to the invoking action after the collapse"), Quit->HasAnyUserFocus());

    Rig.Tick(.20f);
    TestEqual(TEXT("Extra frames never collapse twice"), Rig.Shell->GetCloseCollapseCount(), Baseline + 1);

    // Re-opening during the out-tween must not leave a half faded dialog.
    Quit->OnClicked.Broadcast();
    Rig.Tick(.20f);
    TestTrue(TEXT("The confirmation re-opens"), Modal->IsVisible());
    Rig.Shell->TakeWidget()->OnPreviewKeyDown(FGeometry(), Escape);
    Rig.Tick(.04f);
    TestTrue(TEXT("The re-opened dialog was mid-fade when it was reopened"),
        Modal->GetRenderOpacity() < 1.f);
    Quit->OnClicked.Broadcast();
    TestEqual(TEXT("Re-opening restores interactivity immediately"),
        Modal->GetVisibility(), ESlateVisibility::Visible);
    Rig.Tick(.25f);
    TestEqual(TEXT("The cancelled close never collapsed the dialog"),
        Rig.Shell->GetCloseCollapseCount(), Baseline + 1);
    TestTrue(TEXT("The reopened dialog is fully opaque again"), Modal->IsVisible()
        && FMath::IsNearlyEqual(Modal->GetRenderOpacity(), 1.f));

    // Reduced motion: the same close collapses in the same call, output and all.
    Rig.Settings->SetReducedMenuMotion(true);
    Rig.Shell->TakeWidget()->OnPreviewKeyDown(FGeometry(), Escape);
    TestEqual(TEXT("Reduced motion collapses the dialog immediately"),
        Modal->GetVisibility(), ESlateVisibility::Collapsed);
    TestEqual(TEXT("Reduced motion still runs the collapse exactly once"),
        Rig.Shell->GetCloseCollapseCount(), Baseline + 2);
    TestTrue(TEXT("Reduced motion hands focus back in the same call"), Quit->HasAnyUserFocus());

    // Forcing the off-screen branch must snap too, even with motion enabled.
    Rig.Settings->SetReducedMenuMotion(false);
    PaxUiMotion::SetSurfaceMotionOverrideForTesting(0);
    TestFalse(TEXT("The forced off-screen branch reports no surface motion"), Rig.Shell->SurfaceMotionOn());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxKeypadCloseMotionTest, "Pax.Campaign.UI.KeypadCloseMotion",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxKeypadCloseMotionTest::RunTest(const FString&)
{
    TStrongObjectPtr<UGameUserSettings> PreviousSettings(GEngine ? GEngine->GameUserSettings : nullptr);
    ON_SCOPE_EXIT { if (GEngine) { GEngine->GameUserSettings = PreviousSettings.Get(); } };

    FAnimatedShell Rig;
    if (!Rig.Build(*this)) { Rig.Teardown(); return false; }
    ON_SCOPE_EXIT { Rig.Teardown(); };
    GEngine->GameUserSettings = Rig.Settings.Get();

    auto& Slate = FSlateApplication::Get();
    Rig.Shell->ShowScreen(EPaxAppScreen::NewGame);
    Rig.Tick(.05f);
    Rig.Tick(.05f);
    Rig.Tick(.10f);
    FPaxScreenSwitchTestAccess::BeginFrame(*Rig.Shell);
    TestEqual(TEXT("The setup page is active"), Rig.Shell->GetScreen(), EPaxAppScreen::NewGame);

    auto* Seed = Cast<UEditableTextBox>(Rig.Shell->GetWidgetFromName(TEXT("SetupSeed")));
    if (!TestNotNull(TEXT("Real setup seed field"), Seed)) { return false; }
    Slate.SetKeyboardFocus(Seed->TakeWidget());
    if (!TestTrue(TEXT("The controller keypad opens over a focused field"), Rig.Shell->OpenGamepadTextEntry()))
    {
        return false;
    }
    Rig.Tick(.02f);
    auto* Keypad = Rig.Shell->GetWidgetFromName(TEXT("ControllerTextKeyboard"));
    if (!TestNotNull(TEXT("Real controller keypad layer"), Keypad)) { return false; }
    TestTrue(TEXT("The keypad is visible while editing"), Keypad->IsVisible());

    const int32 Baseline = Rig.Shell->GetCloseCollapseCount();
    Rig.Shell->CloseGamepadTextEntry(false);
    TestEqual(TEXT("A closing keypad refuses input at once"),
        Keypad->GetVisibility(), ESlateVisibility::HitTestInvisible);
    Rig.Tick(.05f);
    TestTrue(TEXT("The keypad is visibly half faded"),
        Keypad->GetRenderOpacity() > 0.f && Keypad->GetRenderOpacity() < 1.f);
    TestEqual(TEXT("The keypad is not collapsed yet"), Keypad->GetVisibility(), ESlateVisibility::HitTestInvisible);
    TestEqual(TEXT("The keypad collapse has not run yet"), Rig.Shell->GetCloseCollapseCount(), Baseline);

    Rig.Tick(.05f);
    Rig.Tick(.10f);
    TestEqual(TEXT("The keypad is collapsed after its table duration"), Keypad->GetVisibility(), ESlateVisibility::Collapsed);
    TestEqual(TEXT("The keypad collapse ran exactly once"), Rig.Shell->GetCloseCollapseCount(), Baseline + 1);
    TestTrue(TEXT("Focus returns to the edited field only after the collapse"),
        Seed->HasAnyUserFocus() || Seed->HasFocusedDescendants());

    Rig.Settings->SetReducedMenuMotion(true);
    Slate.SetKeyboardFocus(Seed->TakeWidget());
    if (!TestTrue(TEXT("The keypad can be reopened"), Rig.Shell->OpenGamepadTextEntry())) { return false; }
    Rig.Shell->CloseGamepadTextEntry(false);
    TestEqual(TEXT("Reduced motion collapses the keypad in the same call"),
        Keypad->GetVisibility(), ESlateVisibility::Collapsed);
    TestEqual(TEXT("Reduced motion collapses it exactly once"), Rig.Shell->GetCloseCollapseCount(), Baseline + 2);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxScreenSwitchMotionTest, "Pax.Campaign.UI.ScreenSwitchMotion",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxScreenSwitchMotionTest::RunTest(const FString&)
{
    TStrongObjectPtr<UGameUserSettings> PreviousSettings(GEngine ? GEngine->GameUserSettings : nullptr);
    ON_SCOPE_EXIT { if (GEngine) { GEngine->GameUserSettings = PreviousSettings.Get(); } };

    FAnimatedShell Rig;
    if (!Rig.Build(*this)) { Rig.Teardown(); return false; }
    ON_SCOPE_EXIT { Rig.Teardown(); };
    GEngine->GameUserSettings = Rig.Settings.Get();

    auto* Pages = Cast<UWidgetSwitcher>(Rig.Shell->GetWidgetFromName(TEXT("ShellPages")));
    if (!TestNotNull(TEXT("Single page host"), Pages)) { return false; }
    UWidget* Outgoing = Pages->GetActiveWidget();
    if (!TestNotNull(TEXT("The title page is active"), Outgoing)) { return false; }
    UWidget* OutgoingBody = PageBody(Outgoing);
    if (!TestNotNull(TEXT("The title page has content"), OutgoingBody)) { return false; }
    const int32 Baseline = Rig.Shell->GetCloseCollapseCount();

    Rig.Shell->ShowScreen(EPaxAppScreen::NewGame);
    TestEqual(TEXT("The switch waits while the outgoing page leaves"), Rig.Shell->GetScreen(), EPaxAppScreen::Title);
    TestEqual(TEXT("The switcher has not changed yet"), Pages->GetActiveWidget(), Outgoing);
    TestEqual(TEXT("The leaving page refuses input at once"),
        OutgoingBody->GetVisibility(), ESlateVisibility::HitTestInvisible);
    TestEqual(TEXT("No collapse happened before the out-tween ran"),
        Rig.Shell->GetCloseCollapseCount(), Baseline);

    Rig.Tick(.05f);
    TestTrue(TEXT("The leaving page is visibly half faded"),
        OutgoingBody->GetRenderOpacity() > 0.f && OutgoingBody->GetRenderOpacity() < 1.f);
    TestEqual(TEXT("The screen is still the old one mid-fade"), Rig.Shell->GetScreen(), EPaxAppScreen::Title);

    Rig.Tick(.05f);
    Rig.Tick(.06f);
    TestEqual(TEXT("The close completion tick still belongs to the outgoing screen"), Rig.Shell->GetScreen(), EPaxAppScreen::Title);
    TestEqual(TEXT("The active page is stable during the close completion tick"), Pages->GetActiveWidget(), Outgoing);
    TestEqual(TEXT("The completed close stays hidden until the frame boundary"),
        OutgoingBody->GetVisibility(), ESlateVisibility::Collapsed);
    TestEqual(TEXT("The page host refuses input until the frame boundary"),
        Pages->GetVisibility(), ESlateVisibility::HitTestInvisible);

    FPaxScreenSwitchTestAccess::BeginFrame(*Rig.Shell);
    TestEqual(TEXT("The switcher changes at the next frame boundary"), Rig.Shell->GetScreen(), EPaxAppScreen::NewGame);
    TestEqual(TEXT("The new page is active"), Pages->GetActiveWidget(), Rig.Shell->GetWidgetFromName(TEXT("NewGamePage")));
    TestEqual(TEXT("The outgoing page keeps its authored visibility"),
        Outgoing->GetVisibility(), ESlateVisibility::SelfHitTestInvisible);
    TestTrue(TEXT("The outgoing page is restored to full opacity"), FMath::IsNearlyEqual(OutgoingBody->GetRenderOpacity(), 1.f));
    TestTrue(TEXT("The switch ran at least one surface collapse"),
        Rig.Shell->GetCloseCollapseCount() > Baseline);

    UWidget* Incoming = Pages->GetActiveWidget();
    if (!TestNotNull(TEXT("The incoming page exists"), Incoming)) { return false; }
    UWidget* IncomingBody = PageBody(Incoming);
    if (!TestNotNull(TEXT("The incoming page has content"), IncomingBody)) { return false; }
    TestTrue(TEXT("The incoming page enters below full opacity"), IncomingBody->GetRenderOpacity() < 1.f);
    Rig.Tick(.20f);
    TestTrue(TEXT("The incoming page settles fully opaque"), FMath::IsNearlyEqual(IncomingBody->GetRenderOpacity(), 1.f));

    // Aborting a switch mid-way must not leave anything half faded.
    Rig.Shell->ShowScreen(EPaxAppScreen::Title);
    Rig.Tick(.04f);
    TestTrue(TEXT("The page is mid-fade when the switch is aborted"), IncomingBody->GetRenderOpacity() < 1.f);
    Rig.Shell->ShowScreen(EPaxAppScreen::NewGame);
    TestEqual(TEXT("Switching back keeps the screen"), Rig.Shell->GetScreen(), EPaxAppScreen::NewGame);
    TestEqual(TEXT("The active page keeps its authored visibility"),
        IncomingBody->GetVisibility(), ESlateVisibility::SelfHitTestInvisible);
    TestTrue(TEXT("An aborted switch restores full opacity"), FMath::IsNearlyEqual(IncomingBody->GetRenderOpacity(), 1.f));
    const int32 AfterAbort = Rig.Shell->GetCloseCollapseCount();
    Rig.Tick(.25f);
    TestEqual(TEXT("An aborted switch never completes"), Rig.Shell->GetCloseCollapseCount(), AfterAbort);
    TestEqual(TEXT("The screen never changed during the abort"), Rig.Shell->GetScreen(), EPaxAppScreen::NewGame);

    Rig.Shell->ShowScreen(EPaxAppScreen::Title);
    Rig.Tick(.20f);
    TestEqual(TEXT("The pending page stays collapsed until it can be published"),
        IncomingBody->GetVisibility(), ESlateVisibility::Collapsed);
    Rig.Shell->ShowScreen(EPaxAppScreen::NewGame);
    TestEqual(TEXT("Canceling a completed close restores the active body"),
        IncomingBody->GetVisibility(), ESlateVisibility::SelfHitTestInvisible);
    TestEqual(TEXT("Canceling a completed close restores page input"), Pages->GetVisibility(), ESlateVisibility::Visible);
    FPaxScreenSwitchTestAccess::BeginFrame(*Rig.Shell);
    TestEqual(TEXT("The canceled frame callback does not switch pages"),
        Rig.Shell->GetScreen(), EPaxAppScreen::NewGame);

    Rig.Shell->ShowScreen(EPaxAppScreen::Title);
    Rig.Tick(.20f);
    Rig.Shell->ShowScreen(EPaxAppScreen::Options);
    TestEqual(TEXT("Retargeting still waits for the frame boundary"), Rig.Shell->GetScreen(), EPaxAppScreen::NewGame);
    FPaxScreenSwitchTestAccess::BeginFrame(*Rig.Shell);
    TestEqual(TEXT("The frame callback commits the latest destination"), Rig.Shell->GetScreen(), EPaxAppScreen::Options);

    // Reduced motion switches in the same call, without a timed fade.
    const int32 BeforeReducedMotion = Rig.Shell->GetCloseCollapseCount();
    Rig.Settings->SetReducedMenuMotion(true);
    Rig.Shell->ShowScreen(EPaxAppScreen::Title);
    TestEqual(TEXT("Reduced motion switches in the same call"), Rig.Shell->GetScreen(), EPaxAppScreen::Title);
    TestEqual(TEXT("Reduced motion moves the switcher immediately"),
        Pages->GetActiveWidget(), Rig.Shell->GetWidgetFromName(TEXT("TitlePage")));
    TestEqual(TEXT("Reduced motion does not run a close tween"),
        Rig.Shell->GetCloseCollapseCount(), BeforeReducedMotion);
    return true;
}
