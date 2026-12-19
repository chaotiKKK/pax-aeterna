#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"

/**
 * One tuning table for the whole interface motion layer.
 *
 * Every animated surface (buttons, tabs, panels, modals, order feedback) asks this
 * module for its duration, curve and amplitude, so nothing hardcodes its own timing.
 * All functions are pure: the automation suite can assert the exact values the paint
 * code consumes without standing up a Slate window.
 */
enum class EPaxMotion : uint8
{
    Hover,
    Press,
    Panel,
    Tab,
    Modal,
    PanelClose,
    TabClose,
    ModalClose,
    OrderAccepted,
    OrderRejected,
    Stagger,
    Count
};

namespace PaxUiMotion
{
    /** Authored duration of one motion kind, in seconds. */
    PAXGAME_API float DurationSeconds(EPaxMotion Kind);

    /** Shared ease-out curve (0..1); the same curve for every kind. */
    PAXGAME_API float Ease(float Alpha);

    /** Eased 0..1 progress of a motion kind after AgeSeconds; 0 when motion is off. */
    PAXGAME_API float Blend(EPaxMotion Kind, float AgeSeconds);

    /** 0 when the player reduced menu motion, 1 otherwise. */
    PAXGAME_API float Intensity();

    /** Test seam: forces the intensity regardless of the user setting (-1 = user setting). */
    PAXGAME_API void SetIntensityOverrideForTesting(float Value);

    PAXGAME_API bool MotionEnabled();

    /**
     * Plate scale a button paints with: hover grows, press sinks, disabled is neutral.
     * PressBlend is the eased press pose (1 = fully compressed); the default keeps the
     * old instant-press result for callers that have no press fade.
     */
    PAXGAME_API float StateScale(bool bHovered, bool bPressed, bool bEnabled, float HoverBlend = 1.f, float PressBlend = 1.f);

    /** Vertical plate offset in pixels (negative = lifted toward the player). */
    PAXGAME_API float StateLift(bool bHovered, bool bPressed, bool bEnabled, float HoverBlend = 1.f, float PressBlend = 1.f);

    /**
     * Duration the order-result flash has to last so it lands with its cue. The audio
     * cue table owns the number; nothing in this layer may author a second copy.
     */
    PAXGAME_API float OrderFlashSeconds(bool bAccepted);

    /**
     * Brightness of the result reaction: one confident pulse for an accepted order, two
     * sharper stings for a rejected one. 0 once the cue has finished.
     */
    PAXGAME_API float OrderFlashAlpha(bool bAccepted, float AgeSeconds);

    /**
     * Scale of the flashed region (1 when motion is reduced). Acceptance breathes
     * outward, rejection recoils inward, so the two silhouettes differ on screen.
     */
    PAXGAME_API float OrderFlashScale(bool bAccepted, float AgeSeconds);

    /**
     * Painted offset in pixels (zero when motion is reduced): acceptance settles a
     * little toward the player, rejection is shaken sideways and always returns home.
     */
    PAXGAME_API FVector2D OrderFlashOffset(bool bAccepted, float AgeSeconds);

    /** Tint of the flashed region: acceptance reads green, rejection coral. */
    PAXGAME_API FLinearColor OrderFlashTint(bool bAccepted, float Alpha);

    /** Opacity a surface starts its open transition at. */
    PAXGAME_API float TransitionFromOpacity(EPaxMotion Kind);

    /**
     * A held stick on a slider changes the value every frame; a cue per frame is a
     * salve. One tick per window keeps it audible and still readable.
     */
    struct PAXGAME_API FPaxCueThrottle
    {
        static constexpr double DefaultInterval = .18;
        double Last = -1.e9;

        bool Ready(double Now, double Interval = DefaultInterval) const { return Now - Last >= Interval; }
        bool Consume(double Now, double Interval = DefaultInterval)
        {
            if (!Ready(Now, Interval)) { return false; }
            Last = Now;
            return true;
        }
    };

    /**
     * A value change flashes its row once. It is a paint-only colour pulse: no scale,
     * no layout slot and no second curve beside the shared ease.
     */
    inline float ValuePulseSeconds() { return .24f; }
    inline float ValuePulseBlend(double AgeSeconds)
    {
        return 1.f - Ease(FMath::Clamp(float(AgeSeconds) / ValuePulseSeconds(), 0.f, 1.f));
    }

    /**
     * One eased brightness pulse when the top-center research banner switches project
     * or reports a goal outcome. Paint only: never changes layout or hit bounds, and
     * returns zero when the player reduced menu motion.
     */
    PAXGAME_API float ResearchBannerPulseSeconds();
    PAXGAME_API float ResearchBannerPulse(float AgeSeconds);

    /**
     * One closing surface: eases from its current opacity to zero over its own kind's
     * duration, keeps itself out of hit-testing the whole time, and only collapses
     * (and runs its completion callback) on the final tick. Opening the same surface
     * again cancels the tween instead of leaving a half-faded panel behind.
     */
    struct PAXGAME_API FPaxSurfaceTween
    {
        TWeakObjectPtr<UWidget> Widget;
        EPaxMotion Kind = EPaxMotion::PanelClose;
        float Age = -1.f;
        float FromOpacity = 1.f;
        ESlateVisibility RestoreVisibility = ESlateVisibility::Visible;
        TFunction<void()> OnCollapsed;

        bool IsActive() const { return Age >= 0.f; }

        /** Starts the out-tween; with reduced motion it collapses in this call. */
        void BeginClose(UWidget* InWidget, EPaxMotion InKind, TFunction<void()> InOnCollapsed = nullptr);

        /** Completes an in-flight close right now: collapsed, callback run, no fade left. */
        void Finish();

        /** Re-open: drops the pending close and restores the surface as it was. */
        void Cancel();

        /** Advances the tween; true while it runs or on the tick it completes. */
        bool Advance(float DeltaSeconds);
    };

    /**
     * Whether a surface may spend its table duration out/in. The real answer is
     * "the player can actually see it" (rendered in a window and owned by a player);
     * automation can force either branch so the animated path stays reachable.
     * Pass -1 to go back to the real condition.
     */
    PAXGAME_API void SetSurfaceMotionOverrideForTesting(int32 Override);
    PAXGAME_API bool SurfaceMotionActive(bool bOnScreen);

    /**
     * Paint-only pointer fade, shared by the hull button and the hull panel so the pose
     * has one owner and one easing rule. It never touches layout or hit bounds, and
     * without motion it reports the aimed pose instead of a frozen mid-fade.
     */
    struct FPaxHoverFade
    {
        /** Aims at hover (true) or rest (false); true while frames are needed. */
        bool Aim(bool bHovered, bool bAnimated, double NowSeconds, EPaxMotion InKind = EPaxMotion::Hover)
        {
            Kind = InKind;
            Target = bHovered ? 1.f : 0.f;
            if (!bAnimated) { Value = Target; return false; }
            if (FMath::IsNearlyEqual(Value, Target)) { return false; }
            From = Value;
            Started = NowSeconds;
            return true;
        }

        /** Painted 0..1 pose; reduced motion always shows the aimed pose. */
        float Pose(bool bAnimated) const { return bAnimated ? Value : Target; }

        /** One step toward the target; true while the fade still needs frames. */
        bool Advance(double NowSeconds, bool bAnimated)
        {
            const float Alpha = bAnimated
                ? PaxUiMotion::Ease(float(NowSeconds - Started) / DurationSeconds(Kind))
                : 1.f;
            // Snap the settled pose: a residual blend would survive as a one-LSB
            // colour difference between two identical end states.
            Value = Alpha >= 1.f ? Target : FMath::Lerp(From, Target, FMath::Clamp(Alpha, 0.f, 1.f));
            return Alpha < 1.f;
        }

    private:
        EPaxMotion Kind = EPaxMotion::Hover;
        float Value = 0.f;
        float From = 0.f;
        float Target = 0.f;
        double Started = 0.;
    };

    /** Delay between successive menu-row entrances, in seconds. */
    PAXGAME_API float StaggerStepSeconds();

    /**
     * Step for RowCount rows. Short lists keep the authored delay; long lists compress
     * it so the whole entrance stays inside its budget instead of spending a visible
     * second fading twenty rows in one after another.
     */
    PAXGAME_API float StaggerStepSeconds(int32 RowCount);

    /** Distance a revealed row keeps from the scroll edge, beyond the fade band. */
    PAXGAME_API float FocusRevealPadding();

    /** Travel of the focus-reveal scroll; reduced motion sets the offset directly. */
    PAXGAME_API float FocusRevealSeconds();

    /** Eased 0..1 entrance for one staggered row, zero until its delay has elapsed. */
    PAXGAME_API float StaggerBlend(int32 Index, float AgeSeconds);
    PAXGAME_API float StaggerBlend(int32 Index, float AgeSeconds, float StepSeconds);
}
