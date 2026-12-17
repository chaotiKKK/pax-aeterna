#pragma once

#include "CoreMinimal.h"

/**
 * One table for pad feedback, next to the motion and audio tables. The values are
 * pure so automation can assert them without a controller, and the runtime builds
 * its curves from exactly these numbers.
 */
namespace PaxHaptics
{
    enum class EKind : uint8
    {
        Focus,
        Value,
        Confirm,
        Reject,
        Impact,
        /** A shield failure is a result event, not another weapon impact. */
        ShieldBreak,
        /** Incoming fire answers with the material that actually took the hit. */
        IncomingShield,
        IncomingHull,
        IncomingCritical,
        /** Android selection and order confirmation: one 20 ms accent. */
        Selection,
        Order,
        Count
    };

    struct FProfile
    {
        /** Length of the sting, in seconds. */
        float Duration = 0.f;
        /** Peak amplitude, 0..1. */
        float Intensity = 0.f;
        /** Motor frequency in Hz. */
        float Frequency = 0.f;
    };

    /** Per-hand levels after direction, the comfort gain and mono are applied. */
    struct FChannelMix
    {
        float Left = 0.f;
        float Right = 0.f;
    };

    PAXGAME_API FProfile Profile(EKind Kind);

    /** Pan is -1 for a source on the left and +1 for one on the right. */
    PAXGAME_API FChannelMix MixChannels(float Pan, float Scale, float Gain, bool bMono);

    /** Minimum spacing between two stings of the same kind. */
    PAXGAME_API double ThrottleSeconds(EKind Kind);

    /** Android-only selection/order pulse: platform, active switch and non-zero gain. */
    PAXGAME_API bool SelectionOrderEnabled(bool bIsAndroid, bool bSwitchOn, float Gain);
}
