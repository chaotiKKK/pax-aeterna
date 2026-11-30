#include "Misc/AutomationTest.h"

#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxShellActionButton.h"
#include "PaxUiMotion.h"
#include "PaxUiTestSettings.h"
#include "Blueprint/WidgetTree.h"
#include "Components/ScrollBox.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "Misc/ScopeExit.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SVirtualWindow.h"

namespace
{
bool FindArranged(const TSharedRef<SWidget>& Widget, const FGeometry& Geometry,
    const SWidget* Target, FGeometry& Out, int32 Depth = 0)
{
    if (&Widget.Get() == Target) { Out = Geometry; return true; }
    if (Depth > 64) { return false; }
    FArrangedChildren Children(EVisibility::Visible);
    Widget->ArrangeChildren(Geometry, Children);
    for (int32 Index = 0; Index < Children.Num(); ++Index)
    {
        if (FindArranged(Children[Index].Widget, Children[Index].Geometry, Target, Out, Depth + 1))
        { return true; }
    }
    return false;
}
}

/**
 * The navigation feel of a long menu deck: the first row wraps up to the last and
 * the last wraps down to the first, and a real keyboard navigation brings the newly
 * focused row fully inside the interactive section scroll with a margin beyond the
 * fade band. Both run through real Slate input and the real shell, and neither
 * changes layout or the four contract fixtures.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxNavigationFeelTest, "Pax.Campaign.Visual.UiMotion.NavigationFeel",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxNavigationFeelTest::RunTest(const FString&)
{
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
    auto Window = SNew(SVirtualWindow).Size(FVector2D(960, 540));
    Window->SetIsFocusable(true);
    Window->SetContent(Shell->TakeWidget());
    FSlateApplication& App = FSlateApplication::Get();
    App.RegisterVirtualWindow(Window);
    ON_SCOPE_EXIT
    {
        App.ClearKeyboardFocus();
        App.UnregisterVirtualWindow(Window);
    };

    const auto Press = [&App](FKey Key)
    {
        const FKeyEvent Down(Key, FModifierKeysState(), 0, false, 0, 0);
        App.ProcessKeyDownEvent(Down);
        const FKeyEvent Up(Key, FModifierKeysState(), 0, false, 0, 0);
        App.ProcessKeyUpEvent(Up);
    };

    Shell->SetCueClockForTesting(10.0);
    Shell->ShowScreen(EPaxAppScreen::Options);
    Shell->ForceLayoutPrepass();
    const FGeometry Geometry = FGeometry::MakeRoot(FVector2D(960.f, 540.f), FSlateLayoutTransform());
    Shell->NativeTick(Geometry, .016f);
    if (!TestEqual(TEXT("The compact options page is live"), Shell->GetScreen(), EPaxAppScreen::Options)) { return false; }

    TArray<UPaxShellActionButton*> Rows = Shell->GetMenuNavigationRowsForTesting();
    if (!TestTrue(TEXT("The page exposes an ordered menu deck"), Rows.Num() >= 4)) { return false; }
    UPaxShellActionButton* First = Rows[0];
    UPaxShellActionButton* Last = Rows.Last();

    // Wrap at both ends through real arrow keys.
    if (!TestTrue(TEXT("The first row takes real keyboard focus"), App.SetKeyboardFocus(First->TakeWidget()))) { return false; }
    Press(EKeys::Up);
    TestTrue(TEXT("Up on the first row wraps to the last row"),
        App.GetKeyboardFocusedWidget() == Last->GetCachedWidget());
    Press(EKeys::Down);
    TestTrue(TEXT("Down on the last row wraps to the first row"),
        App.GetKeyboardFocusedWidget() == First->GetCachedWidget());

    // Focus reveal inside the one interactive section scroll.
    UScrollBox* Scroll = Shell->GetMenuScrollOwner();
    if (!TestNotNull(TEXT("The pause section owns the interactive scroll"), Scroll)) { return false; }
    if (!TestTrue(TEXT("The section really overflows"), Scroll->GetScrollOffsetOfEnd() > 1.f)) { return false; }
    TArray<UPaxShellActionButton*> ScrollRows;
    UWidgetTree::ForWidgetAndChildren(Scroll, [&ScrollRows](UWidget* Widget)
    {
        if (auto* Row = Cast<UPaxShellActionButton>(Widget)) { ScrollRows.Add(Row); }
    });
    if (!TestTrue(TEXT("The section has a real row list"), ScrollRows.Num() >= 2)) { return false; }

    // A gamepad or keyboard arrival hands focus the EFocusCause::Navigation cause;
    // the shell reacts to exactly that cause. Focus the last row so the reveal has
    // to move the section, then let the tween finish.
    Scroll->SetScrollOffset(0.f);
    Shell->NativeTick(Geometry, .016f);
    App.ClearKeyboardFocus();
    const int32 RevealBaseline = Shell->GetFocusRevealCountForTesting();
    const float Before = Scroll->GetScrollOffset();
    double Clock = 20.0;
    Shell->SetCueClockForTesting(Clock);
    if (!    TestTrue(TEXT("The last section row takes navigation focus"),
        App.SetKeyboardFocus(ScrollRows.Last()->TakeWidget(), EFocusCause::Navigation))) { return false; }
    for (int32 Step = 0; Step < 12; ++Step)
    {
        Clock += .05;
        Shell->SetCueClockForTesting(Clock);
        Shell->NativeTick(Geometry, .05f);
    }
    TestTrue(TEXT("Keyboard navigation triggered the reveal"),
        Shell->GetFocusRevealCountForTesting() > RevealBaseline);
    TestTrue(TEXT("The section scroll actually moved"), Scroll->GetScrollOffset() > Before + .5f);

    const auto Arranged = [&](UWidget* Widget)
    {
        const TSharedRef<SWidget> Root = Shell->TakeWidget();
        Root->SlatePrepass(1.f);
        FGeometry Out;
        FindArranged(Root, Geometry, Widget->GetCachedWidget().Get(), Out);
        return Out;
    };
    UPaxShellActionButton* FocusedRow = ScrollRows.Last();
    if (!TestTrue(TEXT("The revealed row is the focused row"),
        FocusedRow->GetCachedWidget() == App.GetKeyboardFocusedWidget())) { return false; }
    const FGeometry ScrollGeometry = Arranged(Scroll);
    const FGeometry RowGeometry = Arranged(FocusedRow);
    const FVector2D RowShift(0.f, Scroll->GetScrollOffset());
    const float Top = ScrollGeometry.AbsoluteToLocal(RowGeometry.GetAbsolutePosition() - RowShift).Y;
    const float Bottom = ScrollGeometry.AbsoluteToLocal(RowGeometry.GetAbsolutePosition() + RowGeometry.GetAbsoluteSize() - RowShift).Y;
    const float Margin = PaxUiMotion::FocusRevealPadding();
    const float View = ScrollGeometry.GetLocalSize().Y;
    TestTrue(TEXT("The revealed row clears the top fade band"), Top >= Margin - 2.f);
    TestTrue(TEXT("The revealed row clears the bottom fade band"), Bottom <= View - Margin + 2.f);

    // Reduced motion reveals in one step instead of tweening.
    Settings->SetReducedMenuMotion(true);
    App.ClearKeyboardFocus();
    Scroll->SetScrollOffset(0.f);
    Shell->NativeTick(Geometry, .016f);
    const int32 ReducedBaseline = Shell->GetFocusRevealCountForTesting();
    Clock += 1.0;
    Shell->SetCueClockForTesting(Clock);
    if (!TestTrue(TEXT("The last section row takes navigation focus again"),
        App.SetKeyboardFocus(ScrollRows.Last()->TakeWidget(), EFocusCause::Navigation))) { return false; }
    Clock += .001;
    Shell->SetCueClockForTesting(Clock);
    Shell->NativeTick(Geometry, .016f);
    TestTrue(TEXT("Reduced motion still reveals the focused row"),
        Shell->GetFocusRevealCountForTesting() > ReducedBaseline);
    const FGeometry ReducedGeometry = Arranged(ScrollRows.Last());
    const FGeometry ReducedScroll = Arranged(Scroll);
    const FVector2D ReducedShift(0.f, Scroll->GetScrollOffset());
    const float ReducedTop = ReducedScroll.AbsoluteToLocal(ReducedGeometry.GetAbsolutePosition() - ReducedShift).Y;
    const float ReducedBottom = ReducedScroll.AbsoluteToLocal(ReducedGeometry.GetAbsolutePosition() + ReducedGeometry.GetAbsoluteSize() - ReducedShift).Y;
    TestTrue(TEXT("Reduced motion lands inside the top margin at once"), ReducedTop >= Margin - 2.f);
    TestTrue(TEXT("Reduced motion lands inside the bottom margin at once"), ReducedBottom <= ReducedScroll.GetLocalSize().Y - Margin + 2.f);
    return true;
}
