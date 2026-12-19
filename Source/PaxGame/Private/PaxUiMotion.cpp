#include "PaxUiMotion.h"

#include "PaxAudioCueTiming.h"
#include "PaxUiTheme.h"

namespace
{
    int32 GSurfaceMotionOverride = -1;
    constexpr float HoverSeconds = .12f;
    constexpr float PressSeconds = .09f;
    constexpr float PanelSeconds = .18f;
    constexpr float StaggerSeconds = .22f;
    constexpr float StaggerDelaySeconds = .028f;
    // The whole row sequence may delay its last row by at most this much.
    constexpr float StaggerDelayBudgetSeconds = .26f;
    constexpr float TabSeconds = .14f;
    constexpr float ModalSeconds = .18f;
    // Closes are shorter than opens: the player already knows what is leaving.
    constexpr float PanelCloseSeconds = .14f;
    constexpr float TabCloseSeconds = .12f;
    constexpr float ModalCloseSeconds = .14f;

    constexpr float HoverScaleAmount = .020f;
    constexpr float PressedScaleAmount = .012f;
    constexpr float HoverLift = 2.f;
    constexpr float PressedDrop = 1.f;
    constexpr float SurfaceStartOpacity = .72f;

    // Result feedback is shape only. The length of the reaction is never written down
    // here: OrderFlashSeconds reads it from the audio cue table, so sight and sound
    // cannot drift. Everything below is a fraction of that cue, a pixel amplitude or a
    // count of pulses.
    //
    // Acceptance is one confident breath: full brightness, a long eased settle, a small
    // lift toward the player and a gentle outward grow.
    constexpr float AcceptDecayExponent = 1.6f;
    constexpr float AcceptScaleAmount = .045f;
    constexpr float AcceptLiftPixels = 2.5f;
    // Rejection stings twice: a hard hit that cuts off fast, then a softer echo, while
    // the line recoils inward and buzzes sideways. Hotter colour, sharper falloff.
    constexpr float RejectFirstStingShare = .55f;
    constexpr float RejectEchoPeak = .72f;
    constexpr float RejectDecayExponent = 3.f;
    constexpr float RejectPunchAmount = .042f;
    constexpr float RejectShakePixels = 7.f;
    constexpr float RejectShakeCycles = 3.f;
    constexpr float RejectShakeDecay = 1.25f;

    /** -1 = follow the player setting, 0..1 = forced by the automation suite. */
    float IntensityOverride = -1.f;

    float Amplitude(float Value)
    {
        return Value * PaxUiMotion::Intensity();
    }
}

float PaxUiMotion::DurationSeconds(EPaxMotion Kind)
{
    switch (Kind)
    {
    case EPaxMotion::Hover: return HoverSeconds;
    case EPaxMotion::Press: return PressSeconds;
    case EPaxMotion::Panel: return PanelSeconds;
    case EPaxMotion::Stagger: return StaggerSeconds;
    case EPaxMotion::Tab: return TabSeconds;
    case EPaxMotion::Modal: return ModalSeconds;
    case EPaxMotion::PanelClose: return PanelCloseSeconds;
    case EPaxMotion::TabClose: return TabCloseSeconds;
    case EPaxMotion::ModalClose: return ModalCloseSeconds;
    // The result flash is not a motion choice with its own length: it lasts exactly
    // as long as the cue that plays with it, so the two can never drift apart.
    case EPaxMotion::OrderAccepted: return OrderFlashSeconds(true);
    case EPaxMotion::OrderRejected: return OrderFlashSeconds(false);
    default: return PanelSeconds;
    }
}

float PaxUiMotion::Ease(float Alpha)
{
    return FMath::InterpEaseOut(0.f, 1.f, FMath::Clamp(Alpha, 0.f, 1.f), 3.f);
}

float PaxUiMotion::Intensity()
{
    if (IntensityOverride >= 0.f) { return FMath::Clamp(IntensityOverride, 0.f, 1.f); }
    return FPaxUiTheme::MotionEnabled() ? 1.f : 0.f;
}

void PaxUiMotion::SetIntensityOverrideForTesting(float Value)
{
    IntensityOverride = Value < 0.f ? -1.f : FMath::Clamp(Value, 0.f, 1.f);
}

bool PaxUiMotion::MotionEnabled()
{
    return Intensity() > 0.f;
}

float PaxUiMotion::Blend(EPaxMotion Kind, float AgeSeconds)
{
    const float Duration = DurationSeconds(Kind);
    if (!MotionEnabled() || Duration <= 0.f) { return 1.f; }
    return Ease(AgeSeconds / Duration);
}

float PaxUiMotion::ResearchBannerPulseSeconds() { return .5f; }

float PaxUiMotion::ResearchBannerPulse(float AgeSeconds)
{
    if (!MotionEnabled() || AgeSeconds < 0.f || AgeSeconds >= ResearchBannerPulseSeconds()) { return 0.f; }
    return 1.f - Ease(AgeSeconds / ResearchBannerPulseSeconds());
}

float PaxUiMotion::StaggerStepSeconds() { return StaggerDelaySeconds; }

float PaxUiMotion::StaggerStepSeconds(int32 RowCount)
{
    if (RowCount <= 1) { return StaggerDelaySeconds; }
    const float BudgetStep = StaggerDelayBudgetSeconds / (RowCount - 1);
    return FMath::Min(StaggerDelaySeconds, BudgetStep);
}

float PaxUiMotion::StaggerBlend(int32 Index, float AgeSeconds)
{
    return StaggerBlend(Index, AgeSeconds, StaggerDelaySeconds);
}

float PaxUiMotion::StaggerBlend(int32 Index, float AgeSeconds, float StepSeconds)
{
    return Blend(EPaxMotion::Stagger, FMath::Max(0.f, AgeSeconds - FMath::Max(0, Index) * StepSeconds));
}

float PaxUiMotion::StateScale(bool bHovered, bool bPressed, bool bEnabled, float HoverBlend, float PressBlend)
{
    if (!bEnabled) { return 1.f; }
    if (bPressed) { return 1.f - Amplitude(PressedScaleAmount) * FMath::Clamp(PressBlend, 0.f, 1.f); }
    return 1.f + Amplitude(HoverScaleAmount) * FMath::Clamp(HoverBlend, 0.f, 1.f) * (bHovered ? 1.f : 0.f);
}

float PaxUiMotion::StateLift(bool bHovered, bool bPressed, bool bEnabled, float HoverBlend, float PressBlend)
{
    if (!bEnabled) { return 0.f; }
    if (bPressed) { return Amplitude(PressedDrop) * FMath::Clamp(PressBlend, 0.f, 1.f); }
    return -Amplitude(HoverLift) * FMath::Clamp(HoverBlend, 0.f, 1.f) * (bHovered ? 1.f : 0.f);
}

float PaxUiMotion::OrderFlashSeconds(bool bAccepted)
{
    return PaxAudioCueTiming::OrderResultSeconds(bAccepted);
}

float PaxUiMotion::OrderFlashAlpha(bool bAccepted, float AgeSeconds)
{
    const float Duration = OrderFlashSeconds(bAccepted);
    if (AgeSeconds < 0.f || Duration <= 0.f || AgeSeconds >= Duration) { return 0.f; }
    const float Normalized = AgeSeconds / Duration;
    if (bAccepted)
    {
        // Sharp attack, eased release: the pulse reads as confirmation, not as a fade.
        return FMath::Pow(1.f - Normalized, AcceptDecayExponent);
    }
    // Two stings inside the cue: the echo is weaker, and each one is cut off hard, so
    // a rejected order flickers where an accepted one glows.
    const bool bFirst = Normalized < RejectFirstStingShare;
    const float Share = bFirst ? RejectFirstStingShare : 1.f - RejectFirstStingShare;
    const float Pulse = (Normalized - (bFirst ? 0.f : RejectFirstStingShare)) / Share;
    return (bFirst ? 1.f : RejectEchoPeak) * FMath::Pow(1.f - Pulse, RejectDecayExponent);
}

float PaxUiMotion::OrderFlashScale(bool bAccepted, float AgeSeconds)
{
    const float Alpha = OrderFlashAlpha(bAccepted, AgeSeconds);
    // Opposite silhouettes: acceptance grows out of rest, rejection snaps below it.
    return bAccepted
        ? 1.f + Amplitude(AcceptScaleAmount) * Alpha
        : 1.f - Amplitude(RejectPunchAmount) * Alpha;
}

FVector2D PaxUiMotion::OrderFlashOffset(bool bAccepted, float AgeSeconds)
{
    const float Duration = OrderFlashSeconds(bAccepted);
    if (AgeSeconds < 0.f || Duration <= 0.f || AgeSeconds >= Duration) { return FVector2D::ZeroVector; }
    const float Normalized = AgeSeconds / Duration;
    if (bAccepted)
    {
        // A short settle toward the player: the line acknowledges and comes to rest.
        return FVector2D(0.f, -Amplitude(AcceptLiftPixels) * FMath::Pow(1.f - Normalized, AcceptDecayExponent));
    }
    // The buzz carries its own continuous decay, so the echo sting cannot restart it and
    // the line is always back on its origin before the cue ends.
    const float Envelope = FMath::Pow(1.f - Normalized, RejectShakeDecay);
    const float Wave = FMath::Sin(2.f * PI * RejectShakeCycles * Normalized);
    return FVector2D(Amplitude(RejectShakePixels) * Wave * Envelope, 0.f);
}

FLinearColor PaxUiMotion::OrderFlashTint(bool bAccepted, float Alpha)
{
    // Acceptance is a bright mint that reads as "done"; rejection is a hotter, harsher
    // red than the theme's coral so the two are told apart at a glance, not by reading.
    const FLinearColor Ready = FPaxUiTheme::Ready();
    const FLinearColor Coral = FPaxUiTheme::Coral();
    const FLinearColor Accent = bAccepted
        ? FLinearColor(Ready.R * .55f, 1.f, Ready.B * .85f)
        : FLinearColor(1.f, Coral.G * .62f, Coral.B * .40f);
    return FMath::Lerp(FPaxUiTheme::Ivory(), Accent, FMath::Clamp(Alpha, 0.f, 1.f));
}

float PaxUiMotion::TransitionFromOpacity(EPaxMotion Kind)
{
    switch (Kind)
    {
    case EPaxMotion::Panel: return SurfaceStartOpacity;
    case EPaxMotion::Tab: return .84f;
    case EPaxMotion::Modal: return .62f;
    case EPaxMotion::PanelClose: return 0.f;
    case EPaxMotion::TabClose: return 0.f;
    case EPaxMotion::ModalClose: return 0.f;
    default: return SurfaceStartOpacity;
    }
}

void PaxUiMotion::SetSurfaceMotionOverrideForTesting(int32 Override)
{
    GSurfaceMotionOverride = Override;
}

bool PaxUiMotion::SurfaceMotionActive(bool bOnScreen)
{
    return GSurfaceMotionOverride >= 0 ? GSurfaceMotionOverride > 0 : bOnScreen;
}

void PaxUiMotion::FPaxSurfaceTween::BeginClose(UWidget* InWidget, EPaxMotion InKind, TFunction<void()> InOnCollapsed)
{
    // An interrupted close always completes; one slot must never leave the
    // previous surface hanging half faded.
    if (IsActive()) { Finish(); }
    else { Widget.Reset(); OnCollapsed = nullptr; Age = -1.f; FromOpacity = 1.f; }

    if (InWidget == nullptr)
    {
        if (InOnCollapsed) { InOnCollapsed(); }
        return;
    }
    if (InWidget->GetVisibility() == ESlateVisibility::Collapsed)
    {
        if (InOnCollapsed) { InOnCollapsed(); }
        return;
    }

    Widget = InWidget;
    Kind = InKind;
    FromOpacity = InWidget->GetRenderOpacity();
    RestoreVisibility = InWidget->GetVisibility();
    OnCollapsed = MoveTemp(InOnCollapsed);
    if (!PaxUiMotion::MotionEnabled())
    {
        // Reduced motion: no leftover fade and no wait.
        Finish();
        return;
    }
    Age = 0.f;
    // Painting continues so the fade is visible; hit-testing stops for the whole
    // subtree immediately, so no input can land on a collapsing surface.
    InWidget->SetVisibility(ESlateVisibility::HitTestInvisible);
    InWidget->SetRenderOpacity(FromOpacity);
}

void PaxUiMotion::FPaxSurfaceTween::Finish()
{
    if (auto* Surface = Widget.Get())
    {
        Surface->SetRenderOpacity(1.f);
        if (Surface->GetVisibility() != ESlateVisibility::Collapsed)
        {
            Surface->SetVisibility(ESlateVisibility::Collapsed);
        }
    }
    auto Callback = MoveTemp(OnCollapsed);
    Widget.Reset();
    OnCollapsed = nullptr;
    Age = -1.f;
    FromOpacity = 1.f;
    if (Callback) { Callback(); }
}

void PaxUiMotion::FPaxSurfaceTween::Cancel()
{
    if (auto* Surface = Widget.Get())
    {
        Surface->SetRenderOpacity(1.f);
        if (Surface->GetVisibility() == ESlateVisibility::HitTestInvisible)
        {
            Surface->SetVisibility(RestoreVisibility);
        }
    }
    Widget.Reset();
    OnCollapsed = nullptr;
    Age = -1.f;
    FromOpacity = 1.f;
    RestoreVisibility = ESlateVisibility::Visible;
}

bool PaxUiMotion::FPaxSurfaceTween::Advance(float DeltaSeconds)
{
    if (Age < 0.f) { return false; }
    auto* Surface = Widget.Get();
    Age += FMath::Max(0.f, DeltaSeconds);
    const float Duration = PaxUiMotion::DurationSeconds(Kind);
    const float Alpha = PaxUiMotion::Blend(Kind, Age);
    if (Surface)
    {
        Surface->SetRenderOpacity(FMath::Lerp(FromOpacity, 0.f, Alpha));
    }
    if (Age >= Duration) { Finish(); }
    return true;
}

float PaxUiMotion::FocusRevealPadding()
{
    // One row of breathing room past the 5 px fade band, so a revealed row never
    // sits half under the mask or the edge gradient.
    return 18.f;
}

float PaxUiMotion::FocusRevealSeconds()
{
    return .10f;
}
