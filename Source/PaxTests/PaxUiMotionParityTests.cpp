#include "Misc/AutomationTest.h"

#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxHullPanel.h"
#include "PaxShellActionButton.h"
#include "PaxUiMotion.h"
#include "PaxUiTestSettings.h"
#include "PaxUiTheme.h"
#include "Blueprint/WidgetTree.h"
#include "Components/ButtonSlot.h"
#include "Components/CheckBox.h"
#include "Components/ComboBoxString.h"
#include "Components/EditableTextBox.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Engine/GameInstance.h"
#include "Misc/ScopeExit.h"
#include "Engine/Engine.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformProcess.h"
#include "InputCoreTypes.h"
#include "Rendering/DrawElements.h"
#include "SlateGlobals.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SVirtualWindow.h"

namespace
{
    struct FMotionIntensityScope
    {
        explicit FMotionIntensityScope(float Intensity) { PaxUiMotion::SetIntensityOverrideForTesting(Intensity); }
        ~FMotionIntensityScope() { PaxUiMotion::SetIntensityOverrideForTesting(-1.f); }
    };

    bool Nearly(float A, float B, float Tolerance = .0005f) { return FMath::IsNearlyEqual(A, B, Tolerance); }

    /**
     * The hover fade exactly as the button and the card computed it before the two
     * copies were folded into FPaxHoverFade: the first frame starts at rest, the eased
     * value comes from the shared Hover entry, the settled frame snaps to the target,
     * and paint reads the live pointer/focus state whenever motion is reduced.
     * This is the parity oracle: the shipped fade has to reproduce it sample by sample.
     */
    struct FReferenceHover
    {
        float Value = 0.f;
        float From = 0.f;
        bool bTarget = false;
        double Started = 0.;

        bool Aim(bool bInTarget, bool bAnimated, double Now)
        {
            bTarget = bInTarget;
            const float Target = bTarget ? 1.f : 0.f;
            if (!bAnimated) { Value = Target; return false; }
            if (FMath::IsNearlyEqual(Value, Target)) { return false; }
            From = Value;
            Started = Now;
            return true;
        }

        void Advance(double Now, bool bAnimated)
        {
            const float Target = bTarget ? 1.f : 0.f;
            const float Alpha = bAnimated ? PaxUiMotion::Blend(EPaxMotion::Hover, float(Now - Started)) : 1.f;
            Value = Alpha >= 1.f ? Target : FMath::Lerp(From, Target, Alpha);
        }

        /** The old paint read: eased pose with motion, live input state without it. */
        float Paint(bool bLiveHovered, bool bAnimated) const
        {
            return bAnimated ? Value : (bLiveHovered ? 1.f : 0.f);
        }
    };

    struct FPaintedFrame
    {
        TArray<FColor> Colors;
        int32 HullDrawCount = 0;
        bool bCached = false;

        void Read(const FSlateDrawElementMap& Elements)
        {
            for (const auto& Hull : Elements.Get<static_cast<uint8>(EElementType::ET_CustomVerts)>())
            {
                ++HullDrawCount;
                for (const auto& Vertex : Hull.Vertices) { Colors.Add(Vertex.Color); }
            }
        }
    };

    FPaintedFrame ReadPaintedHull(const SWindow& Window, const SWidget& Owner)
    {
        FPaintedFrame Result;
        for (const auto& Cached : Window.GetCachedElements().GetCachedElementLists())
        {
            if (!Cached || Cached->OwningWidget != &Owner) continue;
            Result.bCached = true;
            Result.Read(Cached->DrawElements);
        }
        return Result;
    }

    int32 CountNear(const TArray<FColor>& Colors, const FColor& Expected, int32 Tolerance = 1)
    {
        int32 Count = 0;
        for (const FColor& Color : Colors)
        {
            if (FMath::Abs(Color.R - Expected.R) <= Tolerance && FMath::Abs(Color.G - Expected.G) <= Tolerance
                && FMath::Abs(Color.B - Expected.B) <= Tolerance && FMath::Abs(Color.A - Expected.A) <= Tolerance)
            {
                ++Count;
            }
        }
        return Count;
    }

    /**
     * One virtual window with its own user settings, so theme and reduced-motion can be
     * flipped live exactly the way the options screen does it, then repainted.
     */
    struct FPaintHarness
    {
        TStrongObjectPtr<UGameUserSettings> PreviousSettings;
        TStrongObjectPtr<UPaxUiTestSettings> Settings;
        TSharedPtr<SVirtualWindow> Window;
        bool bPreviousInvalidation = false;
        double Start = 0.;
        double Offset = 0.;

        FPaintHarness(FVector2D Size, bool bReducedMotion)
        {
            PreviousSettings.Reset(GEngine->GameUserSettings);
            Settings.Reset(NewObject<UPaxUiTestSettings>());
            GEngine->GameUserSettings = Settings.Get();
            Settings->SetInterfaceTheme(0);
            Settings->SetReducedMenuMotion(bReducedMotion);
            auto& Slate = FSlateApplication::Get();
            bPreviousInvalidation = GSlateEnableGlobalInvalidation;
            Slate.ToggleGlobalInvalidation(true);
            Window = SNew(SVirtualWindow).Size(Size);
            Window->SetAllowFastUpdate(true);
            Slate.RegisterVirtualWindow(Window.ToSharedRef());
            Start = Slate.GetCurrentTime();
        }

        ~FPaintHarness()
        {
            auto& Slate = FSlateApplication::Get();
            Slate.ClearKeyboardFocus();
            Slate.UnregisterVirtualWindow(Window.ToSharedRef());
            Slate.ToggleGlobalInvalidation(bPreviousInvalidation);
            GEngine->GameUserSettings = PreviousSettings.Get();
        }

        FPaintedFrame Paint(const SWidget& Owner)
        {
            auto& Slate = FSlateApplication::Get();
            Slate.Tick(ESlateTickType::Widgets);
            Window->ProcessWindowInvalidation();
            Window->SlatePrepass(1.f);
            FSlateWindowElementList Elements(Window);
            Window->PaintWindow(Start + (Offset += .008), .016f, Elements, FWidgetStyle(), true);
            return ReadPaintedHull(*Window, Owner);
        }

        void SetReducedMotion(bool bValue)
        {
            Settings->SetReducedMenuMotion(bValue);
        }
    };

    FPointerEvent PointerAt(float X, float Y)
    {
        const TSet<FKey> NoButtons;
        return FPointerEvent(FSlateApplicationBase::CursorPointerIndex, FVector2D(X, Y), FVector2D(X, Y),
            NoButtons, FKey(), 0.f, FModifierKeysState());
    }

    TStrongObjectPtr<UPaxShellActionButton> MakeParityButton()
    {
        TStrongObjectPtr<UPaxShellActionButton> Button(NewObject<UPaxShellActionButton>());
        Button->InitializeAction(TEXT("Parity"), 9);
        FPaxUiTheme::ApplyButton(Button.Get(), EPaxUiTone::Action);
        auto* Label = NewObject<UTextBlock>(Button.Get());
        Label->SetText(FText::FromString(TEXT("Parität")));
        FPaxUiTheme::ApplyText(Label, 14);
        Button->SetContent(Label);
        auto* Slot = CastChecked<UButtonSlot>(Button->GetContentSlot());
        Slot->SetHorizontalAlignment(HAlign_Fill);
        Slot->SetPadding(FMargin(10, 6));
        return Button;
    }

    TStrongObjectPtr<UPaxHullPanel> MakeParityCard()
    {
        TStrongObjectPtr<UPaxHullPanel> Panel(NewObject<UPaxHullPanel>());
        FPaxUiTheme::ApplyPanel(Panel.Get());
        Panel->SetHoverReactive(true);
        Panel->SetPadding(FMargin(12, 10));
        auto* Content = NewObject<UTextBlock>(Panel.Get());
        Content->SetText(FText::FromString(TEXT("Karte")));
        FPaxUiTheme::ApplyText(Content, 14);
        Panel->SetContent(Content);
        return Panel;
    }
}

/**
 * Pose parity for the shared hover fade. The old button/panel code is re-implemented
 * above as the oracle, so a future change to the duration, the curve, the settle snap
 * or the reduced-motion read shows up here even when no widget is painted.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxUiMotionHoverFadeParityTest, "Pax.Campaign.Visual.UiMotion.HoverFadeParity",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxUiMotionHoverFadeParityTest::RunTest(const FString&)
{
    const FMotionIntensityScope Motion(1.f);
    const float Duration = PaxUiMotion::DurationSeconds(EPaxMotion::Hover);
    TestTrue(TEXT("Hover is still the authored 120 ms fade"), Nearly(Duration, .12f));

    const double Start = 1000.;
    PaxUiMotion::FPaxHoverFade Fade;
    FReferenceHover Reference;

    TestTrue(TEXT("Entering starts a fade"), Fade.Aim(true, true, Start));
    TestTrue(TEXT("The reference starts the same fade"), Reference.Aim(true, true, Start));

    // The whole entrance, sampled on both implementations: identical pose everywhere.
    for (int32 Step = 0; Step <= 12; ++Step)
    {
        const double Now = Start + Duration * Step / 12.0;
        const bool bRunning = Fade.Advance(Now, true);
        Reference.Advance(Now, true);
        TestTrue(*FString::Printf(TEXT("Enter pose matches the old value at step %d"), Step),
            Nearly(Fade.Pose(true), Reference.Value, .000001f));
        if (Step > 0 && Step < 12)
        {
            TestTrue(*FString::Printf(TEXT("Step %d is a real mid-fade, not a snap"), Step),
                Fade.Pose(true) > 0.f && Fade.Pose(true) < 1.f);
        }
        TestEqual(*FString::Printf(TEXT("The fade still needs frames at step %d"), Step), bRunning, Step < 12);
    }
    TestEqual(TEXT("The settled entrance is exactly the full hover pose"), Fade.Pose(true), 1.f);
    {
        PaxUiMotion::FPaxHoverFade Half;
        Half.Aim(true, true, Start);
        Half.Advance(Start + Duration * .5, true);
        TestEqual(TEXT("Halfway through is the shared ease value"), Half.Pose(true), PaxUiMotion::Ease(.5f));
    }

    // A settled fade must not restart or drift when the pointer reports again.
    TestFalse(TEXT("An already settled hover does not start a second fade"), Fade.Aim(true, true, Start + 1.));
    TestEqual(TEXT("A repeat enter keeps the exact settled pose"), Fade.Pose(true), 1.f);

    // Live switch to reduced motion mid-entry: the old paint read the live hover state
    // and showed the full pose; the shared fade must still do that, not freeze halfway.
    {
        PaxUiMotion::FPaxHoverFade Switching;
        FReferenceHover Old;
        Switching.Aim(true, true, Start);
        Old.Aim(true, true, Start);
        Switching.Advance(Start + Duration * .5, true);
        Old.Advance(Start + Duration * .5, true);
        TestTrue(TEXT("The fade is genuinely mid-flight"), Switching.Pose(true) > 0.f && Switching.Pose(true) < 1.f);
        TestEqual(TEXT("Reduced motion mid-entry shows the full pose, like the old live read"),
            Switching.Pose(false), Old.Paint(true, false));
        TestEqual(TEXT("That pose is exactly the settled pose"), Switching.Pose(false), 1.f);
    }

    // Leaving mid-hover eases out from wherever the plate was, and a live switch while
    // leaving returns to rest instead of freezing a lifted plate.
    {
        PaxUiMotion::FPaxHoverFade Leaving;
        FReferenceHover Old;
        Leaving.Aim(true, true, Start);
        Old.Aim(true, true, Start);
        Leaving.Advance(Start + Duration * .5, true);
        Old.Advance(Start + Duration * .5, true);
        TestTrue(TEXT("Leaving starts a new fade from the painted pose"), Leaving.Aim(false, true, Start + Duration * .5));
        Old.Aim(false, true, Start + Duration * .5);
        for (int32 Step = 0; Step <= 6; ++Step)
        {
            const double Now = Start + Duration * .5 + Duration * .5 * Step / 6.0;
            Leaving.Advance(Now, true);
            Old.Advance(Now, true);
            TestTrue(*FString::Printf(TEXT("Leave pose matches the old value at step %d"), Step),
                Nearly(Leaving.Pose(true), Old.Value, .000001f));
        }
        PaxUiMotion::FPaxHoverFade SwitchedOut;
        SwitchedOut.Aim(true, true, Start);
        SwitchedOut.Advance(Start + Duration * .5, true);
        SwitchedOut.Aim(false, true, Start + Duration * .5);
        SwitchedOut.Advance(Start + Duration * .6, true);
        TestTrue(TEXT("The exit is genuinely mid-flight"), SwitchedOut.Pose(true) > 0.f);
        TestEqual(TEXT("Reduced motion mid-exit returns to rest, like the old live read"),
            SwitchedOut.Pose(false), 0.f);
    }

    // Reduced motion from the first frame: no fade, no frames, exactly the aimed pose.
    {
        PaxUiMotion::FPaxHoverFade Reduced;
        TestFalse(TEXT("Reduced motion never asks for a frame"), Reduced.Aim(true, false, Start));
        TestEqual(TEXT("Reduced motion shows the pose immediately"), Reduced.Pose(false), 1.f);
        TestFalse(TEXT("Nothing left to advance after it settles"), Reduced.Advance(Start + .5, false));
        TestEqual(TEXT("The settled reduced pose is exact"), Reduced.Pose(false), 1.f);
    }
    return true;
}

/**
 * Press parity: the plate used to snap into its pressed pose on the same frame as the
 * click. It now eases in over the shared Press entry, lands on exactly the old pose,
 * and unwinds on release; reduced motion still snaps, and the page settle stays a
 * small painted offset so it can never act as layout.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxUiMotionPressParityTest, "Pax.Campaign.Visual.UiMotion.PressParity",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxUiMotionPressParityTest::RunTest(const FString&)
{
    const FMotionIntensityScope Motion(1.f);
    const float Duration = PaxUiMotion::DurationSeconds(EPaxMotion::Press);
    TestTrue(TEXT("Press is still the authored 90 ms"), Nearly(Duration, .09f));

    const double Start = 2000.;
    PaxUiMotion::FPaxHoverFade Press;
    TestTrue(TEXT("Pressing starts a fade on the press entry"), Press.Aim(true, true, Start, EPaxMotion::Press));
    Press.Advance(Start + Duration * .5f, true);
    const float Mid = Press.Pose(true);
    TestTrue(TEXT("The press is genuinely mid-way, not a snap"), Mid > 0.f && Mid < 1.f);

    const float RestScale = PaxUiMotion::StateScale(false, true, true, 1.f, 0.f);
    const float FullScale = PaxUiMotion::StateScale(false, true, true, 1.f, 1.f);
    const float MidScale = PaxUiMotion::StateScale(false, true, true, 1.f, Mid);
    TestEqual(TEXT("A press that has not started paints the resting size"), RestScale, 1.f);
    TestTrue(TEXT("A full press is exactly the old pressed pose"), FullScale < 1.f);
    TestTrue(TEXT("A mid press sits between rest and the pressed pose"), MidScale < RestScale && MidScale > FullScale);
    TestEqual(TEXT("The press lands on the old pressed lift"),
        PaxUiMotion::StateLift(false, true, true, 1.f, 1.f), PaxUiMotion::StateLift(false, true, true));

    Press.Advance(Start + Duration, true);
    TestEqual(TEXT("The press settles on the exact pressed pose"), Press.Pose(true), 1.f);
    TestTrue(TEXT("Releasing starts a fade back"), Press.Aim(false, true, Start + Duration, EPaxMotion::Press));
    Press.Advance(Start + Duration * 1.5f, true);
    TestTrue(TEXT("The release unwinds instead of popping"), Press.Pose(true) > 0.f && Press.Pose(true) < 1.f);
    Press.Advance(Start + Duration * 2.f, true);
    TestEqual(TEXT("The release ends exactly at rest"), Press.Pose(true), 0.f);

    {
        const FMotionIntensityScope Reduced(0.f);
        PaxUiMotion::FPaxHoverFade Snapped;
        TestFalse(TEXT("Reduced motion never animates the press"), Snapped.Aim(true, false, Start, EPaxMotion::Press));
        TestEqual(TEXT("Reduced motion shows the pressed pose immediately"), Snapped.Pose(false), 1.f);
        // Reduced motion still neutralises the plate entirely, pressed or not.
        TestEqual(TEXT("Reduced motion keeps the plate at rest even while pressed"),
            PaxUiMotion::StateScale(false, true, true, 1.f, Snapped.Pose(false)), 1.f);
    }

    return true;
}

/**
 * Pixel parity for a real painted menu button. A hovered row under reduced motion is
 * the canonical full pose - exactly what the old code painted from the live pointer
 * state - so a live switch mid/after a fade has to land on that very same frame.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxUiMotionHoverPaintParityTest, "Pax.Campaign.Visual.UiMotion.HoverPaintParity",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxUiMotionHoverPaintParityTest::RunTest(const FString&)
{
    if (!GEngine || !FSlateApplication::IsInitialized()) return false;
    if (!TestTrue(TEXT("Standalone Slate paint on the game thread"),
        IsInGameThread() && !FSlateApplication::Get().IsTicking()
        && FSlateApplication::Get().GetRenderer() != nullptr)) return false;

    const FVector2D Size(360, 48);
    FPaintedFrame ReferenceIdle;
    FPaintedFrame ReferenceHover;
    {
        FPaintHarness Harness(Size, true);
        TStrongObjectPtr<UPaxShellActionButton> Button = MakeParityButton();
        const auto Row = Button->TakeWidget();
        Harness.Window->SetContent(Row);
        ReferenceIdle = Harness.Paint(Row.Get());
        if (!TestTrue(TEXT("The idle reference row submits one cached hull"),
            ReferenceIdle.bCached && ReferenceIdle.HullDrawCount == 1 && !ReferenceIdle.Colors.IsEmpty())) return false;
        Row->OnMouseEnter(Row->GetCachedGeometry(), PointerAt(24, 24));
        ReferenceHover = Harness.Paint(Row.Get());
    }
    TestTrue(TEXT("Reduced motion still shows a hover pose"), ReferenceHover.Colors != ReferenceIdle.Colors);

    FPaintedFrame Idle;
    FPaintedFrame Switched;
    FPaintedFrame Settled;
    {
        FPaintHarness Harness(Size, false);
        TStrongObjectPtr<UPaxShellActionButton> Button = MakeParityButton();
        const auto Row = Button->TakeWidget();
        Harness.Window->SetContent(Row);
        Idle = Harness.Paint(Row.Get());
        if (!TestTrue(TEXT("The animated row submits one cached hull"),
            Idle.bCached && Idle.HullDrawCount == 1 && !Idle.Colors.IsEmpty())) return false;
        TestTrue(TEXT("Both rows start from the identical idle frame"), Idle.Colors == ReferenceIdle.Colors);

        Row->OnMouseEnter(Row->GetCachedGeometry(), PointerAt(24, 24));
        // Repaint until the 120 ms entrance has run its course; the bound keeps a
        // stalled timer from turning this into an endless editor repaint.
        for (int32 Tick = 0; Tick < 24 && Settled.Colors != ReferenceHover.Colors; ++Tick)
        {
            FPlatformProcess::Sleep(.01);
            Settled = Harness.Paint(Row.Get());
        }

        // Live switch, exactly like the options screen: no pointer event, no rebuild.
        Harness.SetReducedMotion(true);
        Row->Invalidate(EInvalidateWidgetReason::Paint);
        Switched = Harness.Paint(Row.Get());
        TestTrue(TEXT("Switching reduced motion still paints the hull"),
            Switched.bCached && Switched.HullDrawCount == 1);
    }
    TestTrue(TEXT("Reduced motion mid-hover paints exactly the canonical hover frame"),
        Switched.Colors == ReferenceHover.Colors);
    TestTrue(TEXT("The eased entrance ends on that same canonical hover frame"),
        Settled.Colors == ReferenceHover.Colors);

    // Leaving under reduced motion returns to the settled rest pose.
    {
        FPaintHarness Harness(Size, true);
        TStrongObjectPtr<UPaxShellActionButton> Button = MakeParityButton();
        const auto Row = Button->TakeWidget();
        Harness.Window->SetContent(Row);
        Harness.Paint(Row.Get());
        Row->OnMouseEnter(Row->GetCachedGeometry(), PointerAt(24, 24));
        Row->OnMouseLeave(PointerAt(24, 24));
        const auto Rest = Harness.Paint(Row.Get());
        TestTrue(TEXT("Leaving returns to the idle row, even with motion reduced"), Rest.Colors == ReferenceIdle.Colors);
    }
    return true;
}

/**
 * The same pixel parity for a hover-reactive card panel: a live reduced-motion switch
 * has to paint the identical card glow the reduced-motion pose produces.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxUiMotionPanelPaintParityTest, "Pax.Campaign.Visual.UiMotion.PanelHoverPaintParity",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxUiMotionPanelPaintParityTest::RunTest(const FString&)
{
    if (!GEngine || !FSlateApplication::IsInitialized()) return false;
    if (!TestTrue(TEXT("Standalone Slate paint on the game thread"),
        IsInGameThread() && !FSlateApplication::Get().IsTicking()
        && FSlateApplication::Get().GetRenderer() != nullptr)) return false;

    const FVector2D Size(360, 120);
    FPaintedFrame ReferenceIdle;
    FPaintedFrame ReferenceHover;
    {
        FPaintHarness Harness(Size, true);
        TStrongObjectPtr<UPaxHullPanel> Panel = MakeParityCard();
        const auto Card = Panel->TakeWidget();
        Harness.Window->SetContent(Card);
        ReferenceIdle = Harness.Paint(Card.Get());
        if (!TestTrue(TEXT("The idle reference card submits one cached hull"),
            ReferenceIdle.bCached && ReferenceIdle.HullDrawCount == 1 && !ReferenceIdle.Colors.IsEmpty())) return false;
        Card->OnMouseEnter(Card->GetCachedGeometry(), PointerAt(24, 24));
        ReferenceHover = Harness.Paint(Card.Get());
    }
    TestTrue(TEXT("Reduced motion still shows the card accents"), ReferenceHover.Colors != ReferenceIdle.Colors);

    FPaintedFrame Switched;
    {
        FPaintHarness Harness(Size, false);
        TStrongObjectPtr<UPaxHullPanel> Panel = MakeParityCard();
        const auto Card = Panel->TakeWidget();
        Harness.Window->SetContent(Card);
        const auto Idle = Harness.Paint(Card.Get());
        if (!TestTrue(TEXT("The animated card submits one cached hull"),
            Idle.bCached && Idle.HullDrawCount == 1 && !Idle.Colors.IsEmpty())) return false;
        TestTrue(TEXT("Both cards start from the identical idle frame"), Idle.Colors == ReferenceIdle.Colors);

        Card->OnMouseEnter(Card->GetCachedGeometry(), PointerAt(24, 24));
        FPaintedFrame Settled;
        for (int32 Tick = 0; Tick < 24 && Settled.Colors != ReferenceHover.Colors; ++Tick)
        {
            FPlatformProcess::Sleep(.01);
            Settled = Harness.Paint(Card.Get());
        }
        Harness.SetReducedMotion(true);
        Card->Invalidate(EInvalidateWidgetReason::Paint);
        Switched = Harness.Paint(Card.Get());
        TestTrue(TEXT("The eased card entrance ends on the canonical hover frame"),
            Settled.Colors == ReferenceHover.Colors);
    }
    TestTrue(TEXT("Reduced motion mid-hover paints exactly the canonical card frame"),
        Switched.Colors == ReferenceHover.Colors);
    return true;
}

/**
 * The focus ring is painted from the shared hull, not from a private widget path:
 * with reduced motion it must appear at full glow, exactly four one pixel edges, and
 * it must be absent when the row is not focused.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxUiMotionFocusRingParityTest, "Pax.Campaign.Visual.UiMotion.FocusRingParity",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxUiMotionFocusRingParityTest::RunTest(const FString&)
{
    if (!GEngine || !FSlateApplication::IsInitialized()) return false;
    if (!TestTrue(TEXT("Standalone Slate paint on the game thread"),
        IsInGameThread() && !FSlateApplication::Get().IsTicking()
        && FSlateApplication::Get().GetRenderer() != nullptr)) return false;

    // Reduced motion keeps the ring at its settled alpha, which is the pose the old
    // live focus read produced as well.
    FPaintHarness Harness(FVector2D(360, 48), true);
    TStrongObjectPtr<UPaxShellActionButton> Button = MakeParityButton();
    const auto Row = Button->TakeWidget();
    Harness.Window->SetContent(Row);

    const auto Unfocused = Harness.Paint(Row.Get());
    if (!TestTrue(TEXT("The unfocused row submits one cached hull"),
        Unfocused.bCached && Unfocused.HullDrawCount == 1 && !Unfocused.Colors.IsEmpty())) return false;

    const FButtonStyle& Style = Button->GetStyle();
    const FLinearColor Edge = Style.Hovered.OutlineSettings.Color.GetSpecifiedColor();
    // Focused rows paint the hull at full glow: the ring is the edge colour at 90%.
    const FColor Ring = Edge.CopyWithNewOpacity(Edge.A * .90f).ToFColor(true);
    TestEqual(TEXT("An unfocused row paints no focus ring"), CountNear(Unfocused.Colors, Ring), 0);

    if (!TestTrue(TEXT("Keyboard focus reaches the row"),
        FSlateApplication::Get().SetKeyboardFocus(Row, EFocusCause::Navigation)
        && Row->HasKeyboardFocus())) return false;
    Row->Invalidate(EInvalidateWidgetReason::Paint);
    const auto Focused = Harness.Paint(Row.Get());
    TestTrue(TEXT("Focus repaints the row"), Focused.Colors != Unfocused.Colors);

    // Four one pixel edges (16 vertices) plus the two active-state brackets (8 vertices).
    TestEqual(TEXT("Focus adds exactly the ring and the active brackets"),
        Focused.Colors.Num() - Unfocused.Colors.Num(), 24);
    TestEqual(TEXT("The ring is drawn as four full edges"), CountNear(Focused.Colors, Ring), 16);
    return true;
}

/**
 * Stagger parity: the entrance the simplification had to keep is 220 ms per row,
 * 28 ms apart, in ascending row order, with every row settled at the end — and with
 * reduced motion every row is settled on the first frame, which is why the removed
 * second switch-off branch could never be reached.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxUiMotionStaggerParityTest, "Pax.Campaign.Visual.UiMotion.StaggerParity",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxUiMotionStaggerParityTest::RunTest(const FString&)
{
    const FMotionIntensityScope Motion(1.f);
    const float RowSeconds = PaxUiMotion::DurationSeconds(EPaxMotion::Stagger);
    const float StepSeconds = PaxUiMotion::StaggerStepSeconds();
    TestTrue(TEXT("A row still takes 220 ms"), Nearly(RowSeconds, .22f));
    TestTrue(TEXT("Rows are still 28 ms apart"), Nearly(StepSeconds, .028f));

    constexpr int32 Rows = 6;
    for (int32 Index = 0; Index < Rows; ++Index)
    {
        const float Delay = Index * StepSeconds;
        TestEqual(*FString::Printf(TEXT("Row %d is hidden on the first frame"), Index),
            PaxUiMotion::StaggerBlend(Index, 0.f), 0.f);
        TestEqual(*FString::Printf(TEXT("Row %d waits for its own slot"), Index),
            PaxUiMotion::StaggerBlend(Index, FMath::Max(0.f, Delay - .001f)), 0.f);
        TestEqual(*FString::Printf(TEXT("Row %d starts exactly on its slot"), Index),
            PaxUiMotion::StaggerBlend(Index, Delay), 0.f);
        TestTrue(*FString::Printf(TEXT("Row %d is visibly entering after its slot"), Index),
            PaxUiMotion::StaggerBlend(Index, Delay + StepSeconds * .5f) > 0.f);
    }

    // Ascending order holds for the whole entrance, never a later row ahead of an earlier one.
    for (float Age = 0.f; Age <= RowSeconds + Rows * StepSeconds; Age += .01f)
    {
        for (int32 Index = 0; Index + 1 < Rows; ++Index)
        {
            TestTrue(TEXT("Rows enter in order, never out of sequence"),
                PaxUiMotion::StaggerBlend(Index, Age) >= PaxUiMotion::StaggerBlend(Index + 1, Age) - .0001f);
        }
    }

    TestEqual(TEXT("A row uses the shared entrance curve"),
        PaxUiMotion::StaggerBlend(0, RowSeconds * .5f), PaxUiMotion::Ease(.5f));
    const float Total = RowSeconds + (Rows - 1) * StepSeconds;
    TestTrue(TEXT("The last row is still entering just before the end"),
        PaxUiMotion::StaggerBlend(Rows - 1, Total - .001f) < 1.f);
    for (int32 Index = 0; Index < Rows; ++Index)
    {
        TestEqual(*FString::Printf(TEXT("Row %d is settled when the entrance ends"), Index),
            PaxUiMotion::StaggerBlend(Index, Total), 1.f);
    }

    // Long lists must not spend a visible second on the entrance: the step compresses
    // until the last row starts inside the budget.
    TestEqual(TEXT("Short lists keep the authored step"),
        PaxUiMotion::StaggerStepSeconds(Rows), PaxUiMotion::StaggerStepSeconds());
    constexpr int32 LongRows = 24;
    const float LongStep = PaxUiMotion::StaggerStepSeconds(LongRows);
    TestTrue(TEXT("Long lists compress the step"), LongStep < PaxUiMotion::StaggerStepSeconds());
    TestTrue(TEXT("The last long-list row still starts inside the delay budget"),
        (LongRows - 1) * LongStep <= .26f + .0001f);
    TestTrue(TEXT("A long entrance settles well inside half a second"),
        RowSeconds + (LongRows - 1) * LongStep <= .5f);
    TestEqual(TEXT("The compressed step still hides row 0 on the first frame"),
        PaxUiMotion::StaggerBlend(0, 0.f, LongStep), 0.f);
    TestTrue(TEXT("The compressed step still orders the rows"),
        PaxUiMotion::StaggerBlend(0, .4f, LongStep) >= PaxUiMotion::StaggerBlend(LongRows - 1, .4f, LongStep));

    // Reduced motion settles every row on the first frame; completion is then the only
    // exit TickMenuStagger needs, so the removed switch-off check was unreachable.
    {
        const FMotionIntensityScope Reduced(0.f);
        for (int32 Index = 0; Index < Rows; ++Index)
        {
            TestEqual(*FString::Printf(TEXT("Reduced motion settles row %d immediately"), Index),
                PaxUiMotion::StaggerBlend(Index, 0.f), 1.f);
        }
    }
    return true;
}

/**
 * The native engine controls have to speak the same focus language as the Pax rows:
 * a visible ring on the control itself, the same context light on its card, one cue
 * per focus change, and a throttled value cue while a stick is held on a slider.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxNativeFocusLanguageTest, "Pax.Campaign.Visual.UiMotion.NativeFocusLanguage",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxNativeFocusLanguageTest::RunTest(const FString&)
{
    {
        PaxUiMotion::FPaxCueThrottle Throttle;
        TestTrue(TEXT("The first slider tick is audible"), Throttle.Consume(10.0));
        TestFalse(TEXT("A repeat inside the window is silent"), Throttle.Consume(10.05));
        TestFalse(TEXT("The window is not a per-frame toggle"), Throttle.Consume(10.17));
        TestTrue(TEXT("A repeat after the window is audible again"), Throttle.Consume(10.30));
        TestFalse(TEXT("The window restarts at the last emitted tick"), Throttle.Consume(10.40));
    }
    TestEqual(TEXT("The slider window is still 180 ms"), PaxUiMotion::FPaxCueThrottle::DefaultInterval, .18);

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
    FSlateApplication::Get().RegisterVirtualWindow(Window);
    ON_SCOPE_EXIT
    {
        FSlateApplication::Get().ClearKeyboardFocus();
        FSlateApplication::Get().UnregisterVirtualWindow(Window);
    };

    Shell->ShowScreen(EPaxAppScreen::NewGame);
    Window->SlatePrepass(1.f);
    const FGeometry Geometry = Shell->GetCachedGeometry();
    Shell->NativeTick(Geometry, .016f);
    Shell->ResetNativeCueCountForTesting();

    auto* Choice = Cast<UComboBoxString>(Shell->GetWidgetFromName(TEXT("SetupSystemCount")));
    if (!TestNotNull(TEXT("Real setup system combo"), Choice)) { return false; }
    FSlateApplication::Get().SetKeyboardFocus(Choice->GetCachedWidget());
    Shell->NativeTick(Geometry, .016f);
    TestTrue(TEXT("The combo carries the Pax focus frame"), Shell->IsNativeFocusFrameVisibleForTesting());
    TestTrue(TEXT("The frame sits on the combo's own bounds, not a card's"),
        (Shell->GetNativeFocusFrameSizeForTesting() - Choice->GetCachedGeometry().GetAbsoluteSize()).IsNearlyZero(1.f));
    TestEqual(TEXT("One focus change is exactly one cue"), Shell->GetNativeCueCountForTesting(), 1);
    Shell->NativeTick(Geometry, .016f);
    TestEqual(TEXT("Holding focus never repeats the cue"), Shell->GetNativeCueCountForTesting(), 1);

    auto* Seed = Cast<UEditableTextBox>(Shell->GetWidgetFromName(TEXT("SetupSeed")));
    if (!TestNotNull(TEXT("Real setup seed field"), Seed)) { return false; }
    FSlateApplication::Get().SetKeyboardFocus(Seed->GetCachedWidget());
    Shell->NativeTick(Geometry, .016f);
    TestEqual(TEXT("Moving focus to the text field cues exactly once"), Shell->GetNativeCueCountForTesting(), 2);
    TestTrue(TEXT("The text field carries the same frame"), Shell->IsNativeFocusFrameVisibleForTesting());
    TestTrue(TEXT("The frame follows the newly focused control"),
        (Shell->GetNativeFocusFrameSizeForTesting() - Seed->GetCachedGeometry().GetAbsoluteSize()).IsNearlyZero(1.f));

    // A slider is not used by the shipped pages yet, but the language and the
    // throttle are part of the contract, so drive a real one through the shell.
    auto* Slider = NewObject<USlider>(Shell.Get());
    Slider->SetMinValue(0.f);
    Slider->SetMaxValue(1.f);
    Slider->SetValue(.1f);
    auto* Box = NewObject<USizeBox>(Shell.Get());
    Box->SetWidthOverride(220.f);
    Box->SetHeightOverride(24.f);
    Box->SetContent(Slider);
    auto* Root = Cast<UOverlay>(Shell->WidgetTree->RootWidget);
    if (!TestNotNull(TEXT("Shell root overlay"), Root)) { return false; }
    auto* SliderSlot = Root->AddChildToOverlay(Box);
    SliderSlot->SetHorizontalAlignment(HAlign_Left);
    SliderSlot->SetVerticalAlignment(VAlign_Top);
    Box->TakeWidget();
    Slider->TakeWidget();
    Shell->ForceLayoutPrepass();
    // A freshly added UMG child only receives tick-space geometry on the next paint,
    // and the ring reads exactly that geometry.
    FSlateApplication::Get().Tick(ESlateTickType::Widgets);
    Window->ProcessWindowInvalidation();
    Window->SlatePrepass(1.f);
    {
        FSlateWindowElementList Elements(Window);
        Window->PaintWindow(FSlateApplication::Get().GetCurrentTime(), .016f, Elements, FWidgetStyle(), true);
    }

    FSlateApplication::Get().SetKeyboardFocus(Slider->GetCachedWidget());
    Window->SlatePrepass(1.f);
    Shell->NativeTick(Geometry, .016f);
    TestTrue(TEXT("The slider carries the same frame"), Shell->IsNativeFocusFrameVisibleForTesting());
    AddInfo(FString::Printf(TEXT("Slider frame %.1fx%.1f, slider cached %.1fx%.1f, box desired %.1fx%.1f"),
        Shell->GetNativeFocusFrameSizeForTesting().X, Shell->GetNativeFocusFrameSizeForTesting().Y,
        Slider->GetCachedGeometry().GetAbsoluteSize().X, Slider->GetCachedGeometry().GetAbsoluteSize().Y,
        Box->GetCachedGeometry().GetAbsoluteSize().X, Box->GetCachedGeometry().GetAbsoluteSize().Y));
    TestTrue(TEXT("The slider frame matches the slider width"),
        FMath::IsNearlyEqual(Shell->GetNativeFocusFrameSizeForTesting().X, 220.f, 1.5f));

    Shell->ResetNativeCueCountForTesting();
    Shell->SetCueClockForTesting(0.0);
    Slider->SetValue(.2f);
    Shell->SetCueClockForTesting(.05);
    Slider->SetValue(.4f);
    TestEqual(TEXT("A held slider emits one cue per window, not per frame"),
        Shell->GetNativeCueCountForTesting(), 1);
    Shell->SetCueClockForTesting(.30);
    Slider->SetValue(.6f);
    TestEqual(TEXT("The next window emits exactly one more cue"),
        Shell->GetNativeCueCountForTesting(), 2);

    // The checkbox takes the same frame and cue path as the slider.
    auto* Check = NewObject<UCheckBox>(Shell.Get());
    auto* CheckBox = NewObject<USizeBox>(Shell.Get());
    CheckBox->SetWidthOverride(220.f);
    CheckBox->SetHeightOverride(24.f);
    CheckBox->SetContent(Check);
    auto* CheckSlot = Root->AddChildToOverlay(CheckBox);
    CheckSlot->SetHorizontalAlignment(HAlign_Left);
    CheckSlot->SetVerticalAlignment(VAlign_Top);
    CheckSlot->SetPadding(FMargin(0.f, 40.f, 0.f, 0.f));
    CheckBox->TakeWidget();
    Check->TakeWidget();
    Shell->ForceLayoutPrepass();
    FSlateApplication::Get().Tick(ESlateTickType::Widgets);
    Window->ProcessWindowInvalidation();
    Window->SlatePrepass(1.f);
    {
        FSlateWindowElementList Elements(Window);
        Window->PaintWindow(FSlateApplication::Get().GetCurrentTime(), .016f, Elements, FWidgetStyle(), true);
    }
    FSlateApplication::Get().SetKeyboardFocus(Check->GetCachedWidget());
    Window->SlatePrepass(1.f);
    Shell->NativeTick(Geometry, .016f);
    TestTrue(TEXT("The checkbox carries the same frame"), Shell->IsNativeFocusFrameVisibleForTesting());
    TestTrue(TEXT("The checkbox frame matches the checkbox width"),
        FMath::IsNearlyEqual(Shell->GetNativeFocusFrameSizeForTesting().X, 220.f, 1.5f));
    Shell->ResetNativeValuePulseCountForTesting();
    const int32 BeforeCheckCue = Shell->GetNativeCueCountForTesting();
    Check->OnCheckStateChanged.Broadcast(true);
    TestEqual(TEXT("One checkbox toggle emits exactly one cue"),
        Shell->GetNativeCueCountForTesting(), BeforeCheckCue + 1);
    TestEqual(TEXT("One native value change pulses its row exactly once"),
        Shell->GetNativeValuePulseCountForTesting(), 1);

    // The combo is not focused, so a programmatic assignment must stay silent even
    // though another native control currently owns the focus.
    const int32 BeforeProgrammatic = Shell->GetNativeValuePulseCountForTesting();
    if (Choice->GetOptionCount() > 0) { Choice->SetSelectedOption(Choice->GetOptionAtIndex(0)); }
    TestEqual(TEXT("A programmatic native refresh never pulses"),
        Shell->GetNativeValuePulseCountForTesting(), BeforeProgrammatic);
    return true;
}

/**
 * The option rows answer a real value change with one short pulse on the existing
 * plate paint. A refresh that merely re-reads the settings must stay silent, so the
 * pulse can be trusted as input feedback rather than decoration.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxOptionsValuePulseTest, "Pax.Campaign.Visual.UiMotion.OptionsValuePulse",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxOptionsValuePulseTest::RunTest(const FString&)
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
    auto Window = SNew(SVirtualWindow).Size(FVector2D(1280, 720));
    Window->SetIsFocusable(true);
    Window->SetContent(Shell->TakeWidget());
    FSlateApplication::Get().RegisterVirtualWindow(Window);
    ON_SCOPE_EXIT
    {
        FSlateApplication::Get().ClearKeyboardFocus();
        FSlateApplication::Get().UnregisterVirtualWindow(Window);
    };

    const auto FindAudioRow = [&Shell]() -> UPaxShellActionButton*
    {
        TArray<UWidget*> All;
        Shell->WidgetTree->GetAllWidgets(All);
        for (UWidget* Widget : All)
        {
            auto* Action = Cast<UPaxShellActionButton>(Widget);
            if (Action && Action->Action == TEXT("AudioVolume") && Action->Id == 0) { return Action; }
        }
        return nullptr;
    };

    Shell->ShowScreen(EPaxAppScreen::Options);
    Window->SlatePrepass(1.f);
    const FGeometry Geometry = Shell->GetCachedGeometry();
    Shell->NativeTick(Geometry, .016f);

    auto* Audio = FindAudioRow();
    if (!TestNotNull(TEXT("Real options audio row"), Audio)) { return false; }
    Shell->ResetValuePulseCountForTesting();
    TestEqual(TEXT("A fresh page has no pulse"), Shell->GetValuePulseCountForTesting(), 0);

    Audio->OnClicked.Broadcast();
    TestEqual(TEXT("A real option change pulses exactly once"), Shell->GetValuePulseCountForTesting(), 1);
    TestTrue(TEXT("The pulse is live on the changed row"), Audio->IsValuePulseActive());

    Shell->RefreshOptionsForTesting();
    TestEqual(TEXT("A programmatic refresh never pulses"), Shell->GetValuePulseCountForTesting(), 1);
    TestTrue(TEXT("A programmatic refresh does not restart the pulse"), Audio->IsValuePulseActive());

    Shell->ShowScreen(EPaxAppScreen::Options);
    Shell->NativeTick(Geometry, .016f);
    TestEqual(TEXT("A rebuilt options page never pulses"), Shell->GetValuePulseCountForTesting(), 1);

    Audio = FindAudioRow();
    if (!TestNotNull(TEXT("Options audio row after the rebuild"), Audio)) { return false; }
    Audio->OnClicked.Broadcast();
    TestEqual(TEXT("The next real change pulses exactly once more"), Shell->GetValuePulseCountForTesting(), 2);
    return true;
}

/**
 * The scroll fades are read from the live scroll range, not from a flag, so they are
 * absent when the content fits, appear on the side that still has content and swap
 * over exactly at the end. Nothing below changes a scroll box's layout.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxScrollEdgeFadeTest, "Pax.Campaign.Visual.UiMotion.ScrollEdgeFade",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxScrollEdgeFadeTest::RunTest(const FString&)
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
    FSlateApplication::Get().RegisterVirtualWindow(Window);
    ON_SCOPE_EXIT
    {
        FSlateApplication::Get().ClearKeyboardFocus();
        FSlateApplication::Get().UnregisterVirtualWindow(Window);
    };

    const auto Layout = [&Shell, &Window]()
    {
        Shell->ForceLayoutPrepass();
        FSlateApplication::Get().Tick(ESlateTickType::Widgets);
        Window->ProcessWindowInvalidation();
        Window->SlatePrepass(1.f);
        FSlateWindowElementList Elements(Window);
        Window->PaintWindow(FSlateApplication::Get().GetCurrentTime(), .016f, Elements, FWidgetStyle(), true);
        Shell->NativeTick(Shell->GetCachedGeometry(), .016f);
    };

    Shell->ShowScreen(EPaxAppScreen::Options);
    Layout();

    UScrollBox* Scroller = nullptr;
    {
        TArray<UWidget*> All;
        Shell->WidgetTree->GetAllWidgets(All);
        for (UWidget* Widget : All)
        {
            auto* Scroll = Cast<UScrollBox>(Widget);
            if (Scroll && Scroll->IsVisible() && Scroll->GetCachedGeometry().GetAbsoluteSize().Y > 20.f
                && Scroll->GetScrollOffsetOfEnd() > 1.f)
            {
                Scroller = Scroll;
                break;
            }
        }
    }
    if (!TestNotNull(TEXT("A compact options list with a real scroll range"), Scroller)) { return false; }

    const int32 Mask = Shell->GetScrollFadeMaskForTesting();
    TestTrue(TEXT("Content below shows the bottom fade"), (Mask & 2) != 0);
    TestFalse(TEXT("At the top no fade appears above"), (Mask & 1) != 0);

    Scroller->SetScrollOffset(Scroller->GetScrollOffsetOfEnd());
    Shell->NativeTick(Shell->GetCachedGeometry(), .016f);
    const int32 EndMask = Shell->GetScrollFadeMaskForTesting();
    TestTrue(TEXT("At the end the content above still fades"), (EndMask & 1) != 0);
    TestFalse(TEXT("At the end the bottom fade is gone"), (EndMask & 2) != 0);

    Scroller->SetScrollOffset(Scroller->GetScrollOffsetOfEnd() * .5f);
    Shell->NativeTick(Shell->GetCachedGeometry(), .016f);
    TestEqual(TEXT("Mid-scroll both edges fade"), Shell->GetScrollFadeMaskForTesting(), 3);

    // The title page has no scroll range at this size: nothing may be painted.
    Shell->ShowScreen(EPaxAppScreen::Title);
    Layout();
    TestEqual(TEXT("Content that fits never paints an edge fade"), Shell->GetScrollFadeMaskForTesting(), 0);
    return true;
}

/**
 * Pad feedback follows the same discipline as the cues: one sting per real focus
 * change, one per value change, one per activation, and a per-kind window so a
 * held stick across a long list does not rumble without pause.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxHapticsTest, "Pax.Campaign.Visual.UiMotion.Haptics",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxHapticsTest::RunTest(const FString&)
{
    using PaxHaptics::EKind;
    {
        const PaxHaptics::FProfile Focus = PaxHaptics::Profile(EKind::Focus);
        const PaxHaptics::FProfile Value = PaxHaptics::Profile(EKind::Value);
        const PaxHaptics::FProfile Confirm = PaxHaptics::Profile(EKind::Confirm);
        const PaxHaptics::FProfile Reject = PaxHaptics::Profile(EKind::Reject);
        const PaxHaptics::FProfile ShieldBreak = PaxHaptics::Profile(EKind::ShieldBreak);
        const PaxHaptics::FProfile IncomingShield = PaxHaptics::Profile(EKind::IncomingShield);
        const PaxHaptics::FProfile IncomingHull = PaxHaptics::Profile(EKind::IncomingHull);
        const PaxHaptics::FProfile IncomingCritical = PaxHaptics::Profile(EKind::IncomingCritical);
        TestTrue(TEXT("Focus is the lightest sting"),
            Focus.Intensity > 0.f && Focus.Intensity < Value.Intensity && Value.Intensity < Confirm.Intensity);
        TestTrue(TEXT("Reject is at least as strong as confirm"), Reject.Intensity >= Confirm.Intensity);
        TestTrue(TEXT("Focus is shorter than confirm"), Focus.Duration < Confirm.Duration);
        TestTrue(TEXT("No sting runs long"), Reject.Duration <= .15f);
        TestTrue(TEXT("A failed barrier is stronger and longer than a reject"),
            ShieldBreak.Intensity > Reject.Intensity && ShieldBreak.Duration > Reject.Duration);
        TestTrue(TEXT("A failed barrier is lower than the interface stings"),
            ShieldBreak.Frequency < Confirm.Frequency && ShieldBreak.Frequency > 0.f);
        TestTrue(TEXT("Incoming shield, hull and critical grow in weight"),
            IncomingShield.Intensity < IncomingHull.Intensity
            && IncomingHull.Intensity < IncomingCritical.Intensity);
        TestTrue(TEXT("Incoming shield, hull and critical grow in length"),
            IncomingShield.Duration < IncomingHull.Duration
            && IncomingHull.Duration < IncomingCritical.Duration);
        TestTrue(TEXT("Incoming profiles fall in motor frequency as they harden"),
            IncomingShield.Frequency > IncomingHull.Frequency
            && IncomingHull.Frequency > IncomingCritical.Frequency);
        for (const EKind Kind : {EKind::Focus, EKind::Value, EKind::Confirm, EKind::Reject,
            EKind::ShieldBreak, EKind::IncomingShield, EKind::IncomingHull, EKind::IncomingCritical})
        {
            TestTrue(TEXT("Every kind has a positive throttle window"), PaxHaptics::ThrottleSeconds(Kind) > 0.);
            TestTrue(TEXT("Every kind has a real frequency"), PaxHaptics::Profile(Kind).Frequency > 0.f);
        }

        // The same picker feeds both motors. Direction must survive a missing
        // colour or a mono preference, and the independent gain must scale it.
        const PaxHaptics::FChannelMix Centre = PaxHaptics::MixChannels(0.f, 1.f, 1.f, false);
        const PaxHaptics::FChannelMix Right = PaxHaptics::MixChannels(1.f, 1.f, 1.f, false);
        const PaxHaptics::FChannelMix Left = PaxHaptics::MixChannels(-1.f, 1.f, 1.f, false);
        const PaxHaptics::FChannelMix Mono = PaxHaptics::MixChannels(1.f, 1.f, 1.f, true);
        const PaxHaptics::FChannelMix Half = PaxHaptics::MixChannels(0.f, 1.f, .5f, false);
        const PaxHaptics::FChannelMix Muted = PaxHaptics::MixChannels(1.f, 1.f, 0.f, false);
        TestTrue(TEXT("A centred source drives both motors equally"),
            FMath::IsNearlyEqual(Centre.Left, 1.f, .001f) && FMath::IsNearlyEqual(Centre.Right, 1.f, .001f));
        TestTrue(TEXT("A right-side source leans the right motor"), Right.Right > Right.Left + .5f);
        TestTrue(TEXT("A left-side source leans the left motor"), Left.Left > Left.Right + .5f);
        TestTrue(TEXT("Mono collapses direction without lowering the pulse"),
            FMath::IsNearlyEqual(Mono.Left, Mono.Right, .001f)
            && FMath::IsNearlyEqual(Mono.Left, 1.f, .001f));
        TestTrue(TEXT("The independent gain scales both motors"),
            FMath::IsNearlyEqual(Half.Left, .5f, .001f) && FMath::IsNearlyEqual(Half.Right, .5f, .001f));
        TestTrue(TEXT("Zero gain is silent on both motors"), Muted.Left == 0.f && Muted.Right == 0.f);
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
    FSlateApplication::Get().RegisterVirtualWindow(Window);
    ON_SCOPE_EXIT
    {
        FSlateApplication::Get().ClearKeyboardFocus();
        FSlateApplication::Get().UnregisterVirtualWindow(Window);
    };

    TArray<TPair<EKind, float>> Haptics;
    Shell->SetHapticSinkForTesting([&Haptics](EKind Kind, float Scale)
    {
        Haptics.Emplace(Kind, Scale);
    });
    const auto Count = [&Haptics](EKind Kind)
    {
        int32 Total = 0;
        for (const TPair<EKind, float>& Entry : Haptics) { if (Entry.Key == Kind) { ++Total; } }
        return Total;
    };

    Shell->ShowScreen(EPaxAppScreen::NewGame);
    Window->SlatePrepass(1.f);
    const FGeometry Geometry = Shell->GetCachedGeometry();
    Shell->NativeTick(Geometry, .016f);

    auto* Choice = Cast<UComboBoxString>(Shell->GetWidgetFromName(TEXT("SetupSystemCount")));
    auto* Seed = Cast<UEditableTextBox>(Shell->GetWidgetFromName(TEXT("SetupSeed")));
    if (!TestNotNull(TEXT("Real setup system combo"), Choice)
        || !TestNotNull(TEXT("Real setup seed field"), Seed)) { return false; }

    Shell->SetCueClockForTesting(1.0);
    FSlateApplication::Get().SetKeyboardFocus(Choice->GetCachedWidget());
    Shell->NativeTick(Geometry, .016f);
    TestEqual(TEXT("Navigation focus ticks the pad exactly once"), Count(EKind::Focus), 1);
    Shell->NativeTick(Geometry, .016f);
    TestEqual(TEXT("Holding focus never repeats the sting"), Count(EKind::Focus), 1);

    Shell->SetCueClockForTesting(1.02);
    FSlateApplication::Get().SetKeyboardFocus(Seed->GetCachedWidget());
    Shell->NativeTick(Geometry, .016f);
    TestEqual(TEXT("A focus change inside the window is silent"), Count(EKind::Focus), 1);

    Shell->SetCueClockForTesting(1.30);
    FSlateApplication::Get().SetKeyboardFocus(Choice->GetCachedWidget());
    Shell->NativeTick(Geometry, .016f);
    TestEqual(TEXT("The next window ticks again"), Count(EKind::Focus), 2);

    UPaxShellActionButton* Button = nullptr;
    {
        TArray<UWidget*> All;
        Shell->WidgetTree->GetAllWidgets(All);
        for (UWidget* Widget : All)
        {
            if ((Button = Cast<UPaxShellActionButton>(Widget))) { break; }
        }
    }
    if (!TestNotNull(TEXT("A real menu action row"), Button)) { return false; }
    Shell->SetCueClockForTesting(1.5);
    Button->NotifyFocus();
    TestEqual(TEXT("A row focus ticks the pad once"), Count(EKind::Focus), 3);

    Shell->SetCueClockForTesting(2.0);
    FSlateApplication::Get().SetKeyboardFocus(Choice->GetCachedWidget());
    Shell->NativeTick(Geometry, .016f);
    const int32 ValueBefore = Count(EKind::Value);
    const FString Current = Choice->GetSelectedOption();
    for (int32 Index = 0; Index < Choice->GetOptionCount(); ++Index)
    {
        const FString Option = Choice->GetOptionAtIndex(Index);
        if (Option != Current) { Choice->SetSelectedOption(Option); break; }
    }
    TestEqual(TEXT("A native value change ticks the pad once"), Count(EKind::Value), ValueBefore + 1);

    Shell->SetCueClockForTesting(3.0);
    Button->OnClicked.Broadcast();
    TestEqual(TEXT("One activation is one confirm sting"), Count(EKind::Confirm), 1);
    return true;
}

