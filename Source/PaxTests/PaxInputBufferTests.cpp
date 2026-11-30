#include "Misc/AutomationTest.h"

#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxInputBuffer.h"
#include "PaxShellActionButton.h"
#include "PaxUiTestSettings.h"
#include "Blueprint/WidgetTree.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "Misc/ScopeExit.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SVirtualWindow.h"

/**
 * A press that arrives while the shell cannot accept it is held for exactly one
 * execution once the lock ends, and a press whose window runs out is dropped. The
 * shell half drives the real Slate path: a focused row receives a real Enter key,
 * the button gate holds or runs it, and a flush goes through the same click
 * multicast the game uses. Programmatic activations and other rows stay live.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxInputBufferTest, "Pax.Campaign.Visual.UiMotion.InputBuffer",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxInputBufferTest::RunTest(const FString&)
{
    {
        FPaxInputBuffer Buffer;
        Buffer.Press(1, 10.0);
        TestTrue(TEXT("A fresh press is pending"), Buffer.HasPending(10.1));
        TestEqual(TEXT("The held serial is returned once"), Buffer.Take(10.1), 1);
        TestEqual(TEXT("A consumed press cannot run twice"), Buffer.Take(10.1), 0);

        Buffer.Press(2, 20.0);
        TestFalse(TEXT("A press expiring before the lock ends is gone"),
            Buffer.HasPending(20.0 + FPaxInputBuffer::WindowSeconds() + .01));
        TestEqual(TEXT("An expired press never runs late"), Buffer.Take(21.0), 0);

        Buffer.Press(3, 30.0);
        Buffer.Press(4, 30.05);
        TestEqual(TEXT("A newer press replaces the held one"), Buffer.Take(30.1), 4);
        TestEqual(TEXT("The replacement is counted"), Buffer.GetReplacedCount(), 1);
        TestTrue(TEXT("The buffer window stays inside a few hundred milliseconds"),
            FPaxInputBuffer::WindowSeconds() > 0. && FPaxInputBuffer::WindowSeconds() <= .3);
        TestTrue(TEXT("A row cooldown is shorter than the buffer window"),
            FPaxInputBuffer::ActionLockSeconds() < FPaxInputBuffer::WindowSeconds());
    }

    if (!GEngine || !FSlateApplication::IsInitialized()) { return false; }
    TStrongObjectPtr<UGameUserSettings> PreviousSettings(GEngine->GameUserSettings);
    TStrongObjectPtr<UPaxUiTestSettings> Settings(NewObject<UPaxUiTestSettings>());
    GEngine->GameUserSettings = Settings.Get();
    Settings->SetInterfaceTheme(0);
    Settings->SetReducedMenuMotion(false);
    ON_SCOPE_EXIT { GEngine->GameUserSettings = PreviousSettings.Get(); };

    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>());
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(), UPaxAppShellWidget::StaticClass()));
    if (!TestNotNull(TEXT("Real shared game shell"), Shell.Get())) { return false; }
    Shell->BindCampaign(Session.Get());
    Shell->SkipStudioIntro();
    auto Window = SNew(SVirtualWindow).Size(FVector2D(1280, 720));
    Window->SetIsFocusable(true);
    Window->SetContent(Shell->TakeWidget());
    FSlateApplication& App = FSlateApplication::Get();
    App.RegisterVirtualWindow(Window);
    ON_SCOPE_EXIT
    {
        App.ClearKeyboardFocus();
        App.UnregisterVirtualWindow(Window);
    };

    const auto FindRow = [&Shell](FName Action, int32 Id) -> UPaxShellActionButton*
    {
        TArray<UWidget*> All;
        Shell->WidgetTree->GetAllWidgets(All);
        for (UWidget* Widget : All)
        {
            auto* Row = Cast<UPaxShellActionButton>(Widget);
            if (Row && Row->Action == Action && Row->Id == Id) { return Row; }
        }
        return nullptr;
    };
    const auto PressEnter = [&App]()
    {
        const FKeyEvent Down(EKeys::Enter, FModifierKeysState(), 0, false, 0, 0);
        App.ProcessKeyDownEvent(Down);
        const FKeyEvent Up(EKeys::Enter, FModifierKeysState(), 0, false, 0, 0);
        App.ProcessKeyUpEvent(Up);
    };

    Shell->SetCueClockForTesting(1.0);
    Shell->ShowScreen(EPaxAppScreen::Options);
    Window->SlatePrepass(1.f);
    const FGeometry Geometry = Shell->GetCachedGeometry();
    Shell->NativeTick(Geometry, .016f);
    if (!TestEqual(TEXT("Options is the live page"), Shell->GetScreen(), EPaxAppScreen::Options)) { return false; }

    auto* Audio = FindRow(TEXT("AudioVolume"), 0);
    auto* Theme = FindRow(TEXT("InterfaceTheme"), 1);
    if (!TestNotNull(TEXT("Real options audio row"), Audio)
        || !TestNotNull(TEXT("Real options theme row"), Theme)) { return false; }
    if (!TestTrue(TEXT("The audio row takes real keyboard focus"), App.SetKeyboardFocus(Audio->TakeWidget()))) { return false; }
    Shell->ResetValuePulseCountForTesting();

    // A double tap on the same row: the first runs, the second waits for the row
    // cooldown and then runs exactly once.
    const int32 ExecutedStart = Shell->GetExecutedBufferedPressCountForTesting();
    const int32 BufferedStart = Shell->GetBufferedPressCountForTesting();
    Shell->SetCueClockForTesting(1.20);
    PressEnter();
    TestEqual(TEXT("The first real press runs at once"), Shell->GetValuePulseCountForTesting(), 1);
    Shell->SetCueClockForTesting(1.25);
    PressEnter();
    TestEqual(TEXT("A press inside the row cooldown does not slip through"), Shell->GetValuePulseCountForTesting(), 1);
    TestEqual(TEXT("It is held as one press"), Shell->GetBufferedPressCountForTesting(), BufferedStart + 1);
    Shell->SetCueClockForTesting(1.40);
    Shell->NativeTick(Geometry, .016f);
    TestEqual(TEXT("The held press runs once the cooldown ends"), Shell->GetValuePulseCountForTesting(), 2);
    TestEqual(TEXT("The flush is counted once"), Shell->GetExecutedBufferedPressCountForTesting(), ExecutedStart + 1);
    Shell->SetCueClockForTesting(2.00);
    Shell->NativeTick(Geometry, .016f);
    TestEqual(TEXT("A flushed press never repeats"), Shell->GetValuePulseCountForTesting(), 2);

    // Hammering: one legitimate press, one held press, no cascade afterwards.
    Shell->SetCueClockForTesting(2.60);
    const int32 BufferedBurst = Shell->GetBufferedPressCountForTesting();
    PressEnter();
    PressEnter();
    PressEnter();
    TestEqual(TEXT("The first press of the burst runs"), Shell->GetValuePulseCountForTesting(), 3);
    TestEqual(TEXT("Only the extra presses are held"), Shell->GetBufferedPressCountForTesting(), BufferedBurst + 2);
    Shell->SetCueClockForTesting(2.80);
    Shell->NativeTick(Geometry, .016f);
    TestEqual(TEXT("Hammering produces exactly one extra execution"), Shell->GetValuePulseCountForTesting(), 4);
    Shell->SetCueClockForTesting(3.40);
    Shell->NativeTick(Geometry, .016f);
    TestEqual(TEXT("No repeat cascade follows the burst"), Shell->GetValuePulseCountForTesting(), 4);

    // A long blocking confirmation outlives the buffer window: the press expires.
    Shell->SetCueClockForTesting(3.60);
    Shell->BlockUserInputFor(.5f);
    const int32 ExecutedExpiry = Shell->GetExecutedBufferedPressCountForTesting();
    PressEnter();
    TestEqual(TEXT("A blocked press never runs while the lock holds"), Shell->GetValuePulseCountForTesting(), 4);
    Shell->SetCueClockForTesting(4.20);
    Shell->NativeTick(Geometry, .016f);
    TestEqual(TEXT("An expired press is dropped, not run late"), Shell->GetValuePulseCountForTesting(), 4);
    TestEqual(TEXT("Expiry is not an execution"), Shell->GetExecutedBufferedPressCountForTesting(), ExecutedExpiry);

    // A neighbouring row is never frozen by the first row's cooldown.
    Shell->SetCueClockForTesting(5.00);
    PressEnter();
    TestEqual(TEXT("The audio row runs again after its cooldown"), Shell->GetValuePulseCountForTesting(), 5);
    Shell->SetCueClockForTesting(5.05);
    if (!TestTrue(TEXT("The theme row takes real keyboard focus"), App.SetKeyboardFocus(Theme->TakeWidget()))) { return false; }
    PressEnter();
    TestEqual(TEXT("Another row stays live during the neighbour's cooldown"), Shell->GetValuePulseCountForTesting(), 6);

    // Programmatic activation keeps its old contract: never gated, never buffered.
    Shell->SetCueClockForTesting(6.00);
    Shell->BlockUserInputFor(.5f);
    const int32 ExecutedProgrammatic = Shell->GetExecutedBufferedPressCountForTesting();
    Audio->OnClicked.Broadcast();
    TestEqual(TEXT("Programmatic activation is never gated"), Shell->GetValuePulseCountForTesting(), 7);
    TestEqual(TEXT("Programmatic activation is never buffered"), Shell->GetExecutedBufferedPressCountForTesting(), ExecutedProgrammatic);

    // Held key repeats are swallowed before the button can press at all.
    Shell->SetCueClockForTesting(7.00);
    Shell->NativeTick(Geometry, .016f);
    const FKeyEvent Repeat(EKeys::Enter, FModifierKeysState(), 0, true, 0, 0);
    App.ProcessKeyDownEvent(Repeat);
    const FKeyEvent Release(EKeys::Enter, FModifierKeysState(), 0, false, 0, 0);
    App.ProcessKeyUpEvent(Release);
    TestEqual(TEXT("A held key repeat never activates the row"), Shell->GetValuePulseCountForTesting(), 7);
    return true;
}
