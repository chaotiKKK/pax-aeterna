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

    PAXGAME_API FProfile Profile(EKind Kind);

    /** Minimum spacing between two stings of the same kind. */
    PAXGAME_API double ThrottleSeconds(EKind Kind);
}
