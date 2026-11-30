#include "Misc/AutomationTest.h"

#include "PaxAudioCueTiming.h"
#include "PaxShellActionButton.h"
#include "PaxUiMotion.h"
#include "PaxUiTestSettings.h"
#include "PaxUiTheme.h"
#include "Components/ButtonSlot.h"
#include "Components/TextBlock.h"
#include "Engine/Engine.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/Events.h"
#include "InputCoreTypes.h"
#include "Misc/ScopeExit.h"
#include "Rendering/DrawElements.h"
#include "SlateGlobals.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/SVirtualWindow.h"

namespace
{
    struct FMotionIntensityScope
    {
        explicit FMotionIntensityScope(float Intensity) { PaxUiMotion::SetIntensityOverrideForTesting(Intensity); }
        ~FMotionIntensityScope() { PaxUiMotion::SetIntensityOverrideForTesting(-1.f); }
    };

    bool Nearly(float A, float B, float Tolerance = .0005f) { return FMath::IsNearlyEqual(A, B, Tolerance); }

    struct FPaintedHullFrame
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

    FPaintedHullFrame ReadPaintedHull(const SWindow& Window, const SWidget& Button)
    {
        FPaintedHullFrame Result;
        for (const auto& Cached : Window.GetCachedElements().GetCachedElementLists())
        {
            if (!Cached || Cached->OwningWidget != &Button) continue;
            Result.bCached = true;
            Result.Read(Cached->DrawElements);
        }
        return Result;
    }
}

/**
 * The out-tween every collapsible surface (screen panel, keypad layer, modal and
 * dialog) uses: it must be visible mid-way, end collapsed, refuse input while it
 * runs, and lose gracefully when the surface is re-opened before it finishes.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxUiMotionCloseTest, "Pax.Campaign.Visual.UiMotion.CloseTransition",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxUiMotionCloseTest::RunTest(const FString&)
{
    // The same widget representative the paint suite already renders.
    TStrongObjectPtr<UPaxShellActionButton> Surface(NewObject<UPaxShellActionButton>(GetTransientPackage()));
    Surface->InitializeAction(TEXT("Close"), 9);
    FPaxUiTheme::ApplyButton(Surface.Get(), EPaxUiTone::Action);
    Surface->SetVisibility(ESlateVisibility::Visible);
    Surface->SetRenderOpacity(1.f);

    int32 Collapsed = 0;
    PaxUiMotion::FPaxSurfaceTween Tween;

    {
        const FMotionIntensityScope Motion(1.f);
        const float Duration = PaxUiMotion::DurationSeconds(EPaxMotion::PanelClose);
        TestTrue(TEXT("Closing a panel is shorter than opening it"),
            Duration > 0.f && Duration < PaxUiMotion::DurationSeconds(EPaxMotion::Panel));
        TestTrue(TEXT("Closing a modal is shorter than opening it"),
            PaxUiMotion::DurationSeconds(EPaxMotion::ModalClose) < PaxUiMotion::DurationSeconds(EPaxMotion::Modal));

        Tween.BeginClose(Surface.Get(), EPaxMotion::PanelClose, [&Collapsed]() { ++Collapsed; });
        TestTrue(TEXT("The closing surface is active"), Tween.IsActive());
        TestEqual(TEXT("A collapsing surface refuses input immediately"),
            Surface->GetVisibility(), ESlateVisibility::HitTestInvisible);
        TestEqual(TEXT("Nothing collapses before the out-tween has run"), Collapsed, 0);

        Tween.Advance(Duration * .5f);
        const float MidOpacity = Surface->GetRenderOpacity();
        TestTrue(TEXT("The close visibly progresses midway"), MidOpacity > 0.f && MidOpacity < 1.f);
        TestEqual(TEXT("The surface keeps painting midway through its close"),
            Surface->GetVisibility(), ESlateVisibility::HitTestInvisible);

        // Re-opening during the out-tween must not leave a half-faded panel.
        Tween.Cancel();
        TestFalse(TEXT("Re-opening cancels the pending close"), Tween.IsActive());
        TestEqual(TEXT("A cancelled close restores full opacity"), Surface->GetRenderOpacity(), 1.f);
        TestEqual(TEXT("A cancelled close restores interactivity"),
            Surface->GetVisibility(), ESlateVisibility::Visible);
        TestEqual(TEXT("A cancelled close never ran its collapse"), Collapsed, 0);

        Tween.BeginClose(Surface.Get(), EPaxMotion::PanelClose, [&Collapsed]() { ++Collapsed; });
        Tween.Advance(Duration * .99f);
        TestEqual(TEXT("The surface is still visible until the final tick"), Collapsed, 0);
        const float TailOpacity = Surface->GetRenderOpacity();
        TestTrue(TEXT("The tail of the close is nearly transparent"), TailOpacity > 0.f && TailOpacity < .05f);
        Tween.Advance(Duration * .01f);
        TestEqual(TEXT("The close collapses exactly once"), Collapsed, 1);
        TestEqual(TEXT("The surface ends collapsed"), Surface->GetVisibility(), ESlateVisibility::Collapsed);
        TestEqual(TEXT("A collapsed surface carries no leftover fade"), Surface->GetRenderOpacity(), 1.f);
        TestFalse(TEXT("The tween clears itself after collapsing"), Tween.IsActive());

        // A modal close is the same system with its own table entry.
        Surface->SetVisibility(ESlateVisibility::Visible);
        Tween.BeginClose(Surface.Get(), EPaxMotion::ModalClose, [&Collapsed]() { ++Collapsed; });
        Tween.Advance(PaxUiMotion::DurationSeconds(EPaxMotion::ModalClose));
        TestEqual(TEXT("A modal close also reaches its end state"), Collapsed, 2);
        TestEqual(TEXT("A modal close also ends collapsed"), Surface->GetVisibility(), ESlateVisibility::Collapsed);

        // Closes feed from the same table as everything else.
        for (const EPaxMotion Kind : {EPaxMotion::PanelClose, EPaxMotion::TabClose, EPaxMotion::ModalClose})
        {
            TestTrue(TEXT("Every close kind has a positive table duration"),
                PaxUiMotion::DurationSeconds(Kind) > 0.f);
        }
    }

    // Reduced motion: nothing waits and nothing is left half faded.
    {
        const FMotionIntensityScope Motion(0.f);
        Surface->SetVisibility(ESlateVisibility::Visible);
        Surface->SetRenderOpacity(1.f);
        int32 Snapped = 0;
        Tween.BeginClose(Surface.Get(), EPaxMotion::ModalClose, [&Snapped]() { ++Snapped; });
        TestFalse(TEXT("Reduced motion leaves no pending close tween"), Tween.IsActive());
        TestEqual(TEXT("Reduced motion collapses in the same call"), Snapped, 1);
        TestEqual(TEXT("Reduced motion ends collapsed"), Surface->GetVisibility(), ESlateVisibility::Collapsed);
        TestEqual(TEXT("Reduced motion leaves no residual opacity"), Surface->GetRenderOpacity(), 1.f);
    }

    TestTrue(TEXT("The accepted order flash keeps its cue length"),
        Nearly(PaxUiMotion::OrderFlashSeconds(true), PaxAudioCueTiming::OrderAcceptedSeconds(), .0001f));
    TestTrue(TEXT("The rejected order flash keeps its cue length"),
        Nearly(PaxUiMotion::OrderFlashSeconds(false), PaxAudioCueTiming::OrderRejectedSeconds(), .0001f));
    // A line inside a collapsing surface must be left neutral: no residual scale or shake
    // that would come back when the same widget is reused by the next surface.
    TestTrue(TEXT("A finished flash leaves no scale behind"),
        Nearly(PaxUiMotion::OrderFlashScale(true, PaxUiMotion::OrderFlashSeconds(true)), 1.f));
    TestTrue(TEXT("A finished flash leaves no offset behind"),
        PaxUiMotion::OrderFlashOffset(false, PaxUiMotion::OrderFlashSeconds(false)).IsNearlyZero());
    return true;
}

/**
 * A real Slate paint of the button in its pressed state: the hull the renderer
 * receives must differ from idle and from hover while layout stays put.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxUiMotionPressedPaintTest, "Pax.Campaign.Visual.UiMotion.PressedPaint",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxUiMotionPressedPaintTest::RunTest(const FString&)
{
    if (!GEngine || !FSlateApplication::IsInitialized()) return false;
    auto& Slate = FSlateApplication::Get();
    if (!TestTrue(TEXT("Standalone Slate paint on the game thread"),
        IsInGameThread() && !Slate.IsTicking() && Slate.GetRenderer() != nullptr)) return false;

    TStrongObjectPtr<UGameUserSettings> PreviousSettings(GEngine->GameUserSettings);
    TStrongObjectPtr<UPaxUiTestSettings> Settings(NewObject<UPaxUiTestSettings>());
    GEngine->GameUserSettings = Settings.Get();
    Settings->SetInterfaceTheme(0);
    Settings->SetReducedMenuMotion(false);
    const bool bPreviousInvalidation = GSlateEnableGlobalInvalidation;
    ON_SCOPE_EXIT
    {
        Slate.ClearKeyboardFocus();
        Slate.ToggleGlobalInvalidation(bPreviousInvalidation);
        GEngine->GameUserSettings = PreviousSettings.Get();
    };
    Slate.ToggleGlobalInvalidation(true);

    TStrongObjectPtr<UPaxShellActionButton> Button(NewObject<UPaxShellActionButton>());
    Button->InitializeAction(TEXT("Ready"), 9);
    FPaxUiTheme::ApplyButton(Button.Get(), EPaxUiTone::Action);
    auto* Label = NewObject<UTextBlock>(Button.Get());
    Label->SetText(FText::FromString(TEXT("Bereit")));
    Label->SetJustification(ETextJustify::Left);
    FPaxUiTheme::ApplyText(Label, 14);
    Button->SetContent(Label);
    auto* Content = CastChecked<UButtonSlot>(Button->GetContentSlot());
    Content->SetHorizontalAlignment(HAlign_Fill);
    Content->SetPadding(FMargin(10, 6));
    const auto SlateButton = Button->TakeWidget();
    const auto Window = SNew(SVirtualWindow).Size(FVector2D(280, 48));
    Window->SetContent(SlateButton);
    Window->SetAllowFastUpdate(true);
    Slate.RegisterVirtualWindow(Window);
    ON_SCOPE_EXIT { Slate.ClearKeyboardFocus(); Slate.UnregisterVirtualWindow(Window); };

    const double Start = Slate.GetCurrentTime();
    auto Paint = [&](double Offset)
    {
        Slate.Tick(ESlateTickType::Widgets);
        Window->ProcessWindowInvalidation();
        Window->SlatePrepass(1.f);
        FSlateWindowElementList Elements(Window);
        Window->PaintWindow(Start + Offset, .016f, Elements, FWidgetStyle(), true);
        return ReadPaintedHull(Window.Get(), SlateButton.Get());
    };

    const auto Idle = Paint(0.);
    if (!TestTrue(TEXT("The idle button submits one cached hull"),
        Idle.bCached && Idle.HullDrawCount == 1 && !Idle.Colors.IsEmpty())) return false;
    const FVector2D Desired(SlateButton->GetDesiredSize());
    const FVector2D Allotted(SlateButton->GetCachedGeometry().GetLocalSize());

    const TSet<FKey> NoButtons;
    const FPointerEvent Pointer(FSlateApplicationBase::CursorPointerIndex, FVector2D(24, 24), FVector2D(24, 24),
        NoButtons, FKey(), 0.f, FModifierKeysState());
    SlateButton->OnMouseEnter(SlateButton->GetCachedGeometry(), Pointer);
    Paint(.040);
    const auto Hovered = Paint(.171);
    TestTrue(TEXT("Hover really repaints the hull"), Hovered.Colors != Idle.Colors);

    auto* Pressable = static_cast<SButton*>(&SlateButton.Get());
    const TSet<FKey> LeftButton{EKeys::LeftMouseButton};
    const FPointerEvent PressEvent(FSlateApplicationBase::CursorPointerIndex, FVector2D(24, 24), FVector2D(24, 24),
        LeftButton, EKeys::LeftMouseButton, 0.f, FModifierKeysState());
    Pressable->OnMouseButtonDown(SlateButton->GetCachedGeometry(), PressEvent);
    if (!TestTrue(TEXT("A left mouse down puts the button into its pressed state"), Pressable->IsPressed()))
    {
        return false;
    }

    const auto PressedMid = Paint(.180);
    const auto Pressed = Paint(.190);
    TestTrue(TEXT("A pressed frame is really rendered by the hull painter"),
        Pressed.bCached && Pressed.HullDrawCount == 1 && !Pressed.Colors.IsEmpty());
    TestTrue(TEXT("The pressed frame differs from idle"), Pressed.Colors != Idle.Colors);
    TestTrue(TEXT("The pressed frame differs from hover"), Pressed.Colors != Hovered.Colors);
    TestTrue(TEXT("Entering press repaints through the Slate cache"), PressedMid.Colors != Hovered.Colors);
    TestTrue(TEXT("Pressing never moves layout geometry"),
        FVector2D(SlateButton->GetDesiredSize()) == Desired
        && FVector2D(SlateButton->GetCachedGeometry().GetLocalSize()) == Allotted);

    Pressable->OnMouseButtonUp(SlateButton->GetCachedGeometry(), PressEvent);
    TestFalse(TEXT("Releasing the mouse leaves the pressed state"), Pressable->IsPressed());
    Paint(.290);
    const auto Released = Paint(.300);
    TestTrue(TEXT("Releasing repaints away from the pressed frame"), Released.Colors != Pressed.Colors);

    Button->SetIsEnabled(false);
    Paint(.400);
    const auto Disabled = Paint(.410);
    Pressable->OnMouseButtonDown(SlateButton->GetCachedGeometry(), PressEvent);
    TestFalse(TEXT("A disabled button never enters the pressed pose"), Pressable->IsPressed());
    Paint(.420);
    TestTrue(TEXT("Pressing a disabled button repaints nothing"), Paint(.430).Colors == Disabled.Colors);
    return true;
}
