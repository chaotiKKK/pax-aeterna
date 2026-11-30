#pragma once

#include "CoreMinimal.h"

/**
 * Hull danger presentation for Sector Survival.
 *
 * Presentation only: the simulation keeps owning hull, damage and death. This
 * maps the remaining hull to a screen-edge warning that can be felt without
 * reading the number. The curve lives here so the camera, the HUD and the
 * automation pin all measure the same values instead of drifting apart.
 */
struct FPaxSurvivalDangerFeedback
{
    /** Warning begins here, while the pilot still has time to react. */
    static constexpr float WarningHullFraction = .35f;
    /** Warning reaches full strength at (and below) this hull share. */
    static constexpr float CriticalHullFraction = .12f;
    /** One slow, readable breath. A faster pulse reads as damage, not danger. */
    static constexpr float PulseHertz = 1.15f;
    /** Screen-edge darkening added at critical hull, on top of the authored vignette. */
    static constexpr float CriticalVignetteAdd = .40f;
    /** Breathing amplitude on top of the steady warning. */
    static constexpr float PulseVignetteAdd = .085f;

    /** 0 at the warning threshold, 1 at critical hull; finite and clamped outside. */
    static float Severity(float HullFraction)
    {
        if (!FMath::IsFinite(HullFraction)) { return 0.f; }
        return FMath::Clamp((WarningHullFraction - HullFraction)
            / (WarningHullFraction - CriticalHullFraction), 0.f, 1.f);
    }

    /** Vignette added by the steady warning alone, without the breathing. */
    static float SteadyVignetteAdd(float HullFraction)
    {
        return CriticalVignetteAdd * Severity(HullFraction);
    }

    /**
     * Frame vignette. The pulse starts at its resting value, so entering the
     * band never pops; reduced motion keeps the steady warning without breathing.
     */
    static float VignetteIntensity(float HullFraction, float TimeSeconds, bool bAnimate, float AuthoredVignette)
    {
        const float Now = Severity(HullFraction);
        const float Base = FMath::IsFinite(AuthoredVignette) ? FMath::Clamp(AuthoredVignette, 0.f, 1.f) : 0.f;
        if (Now <= 0.f) { return Base; }
        float Add = CriticalVignetteAdd * Now;
        if (bAnimate && FMath::IsFinite(TimeSeconds))
        {
            const float Beat = .5f - .5f * FMath::Cos(2.f * PI * PulseHertz * TimeSeconds);
            Add += PulseVignetteAdd * Now * Beat;
        }
        return FMath::Clamp(Base + Add, 0.f, 1.f);
    }

    /** Screen-edge tint: black outside the band, hot coral at critical hull. */
    static FLinearColor VignetteTint(float HullFraction)
    {
        return FMath::Lerp(FLinearColor::Black, FLinearColor(1.f, .18f, .12f), Severity(HullFraction));
    }

    /**
     * HUD hull colour: authored outside the band, then a warm warning tone before
     * coral at critical hull. The extra stop prevents the green-to-coral mix from
     * passing through a muddy olive that reads as a status colour, not danger.
     */
    static FLinearColor HealthTint(const FLinearColor& Authored, float HullFraction, const FLinearColor& Danger)
    {
        const float Now = Severity(HullFraction);
        if (Now <= 0.f) { return Authored; }
        const FLinearColor Warning(1.f, .34f, .06f);
        constexpr float WarningStop = .35f;
        if (Now < WarningStop)
        {
            return FMath::Lerp(Authored, Warning, Now / WarningStop);
        }
        return FMath::Lerp(Warning, Danger, (Now - WarningStop) / (1.f - WarningStop));
    }
};
