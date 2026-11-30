#pragma once

#include "CoreMinimal.h"

/**
 * The cue table owns how long a cue lasts, so the visual that accompanies a cue asks
 * here instead of authoring a second copy of the same number.
 *
 * This is deliberately a two-function seam and not an include of the audio subsystem:
 * the motion layer stays pure (no world, no device, no subsystem instance), and
 * PaxGameAudioSubsystem.cpp stays the only file where a cue length is written down.
 * A change to the table therefore moves sight and sound together, never one of them.
 */
namespace PaxAudioCueTiming
{
    /** Delivered length of the order-accepted cue, in seconds. */
    PAXGAME_API float OrderAcceptedSeconds();

    /** Delivered length of the order-rejected cue, in seconds. */
    PAXGAME_API float OrderRejectedSeconds();

    /** Length of the cue that plays for this order result, in seconds. */
    inline float OrderResultSeconds(bool bAccepted)
    {
        return bAccepted ? OrderAcceptedSeconds() : OrderRejectedSeconds();
    }
}
