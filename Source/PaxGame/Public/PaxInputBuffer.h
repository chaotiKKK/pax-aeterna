#pragma once

#include "CoreMinimal.h"

/**
 * One-slot press buffer for the shell. It is pure and clock-injected so the
 * automation suite can drive real input through the real gate and then decide
 * deterministically when the held press may run.
 *
 * Rules:
 *  - one pending press at a time; a newer press replaces the older one (last input wins)
 *  - a press only stays valid for WindowSeconds, counted from the press itself
 *  - Take() clears the slot whether it returns a serial or not, so a press can never
 *    run twice and an expired press can never run late
 */
class PAXGAME_API FPaxInputBuffer
{
public:
    /** How long a held press stays valid. */
    static double WindowSeconds();
    /** Cooldown of the activated row; a second press on it is held, not repeated. */
    static double ActionLockSeconds();
    /** Bounce guard after a modal is dismissed: the dismissing click must not hit the page. */
    static double DismissLockSeconds();

    /** Stores one press, replacing any still-pending one. */
    void Press(int32 Serial, double Now);
    /** True when an unexpired press waits; an expired one is cleared. */
    bool HasPending(double Now);
    /** Returns the serial that may run now (0 = none or expired) and clears the slot. */
    int32 Take(double Now);
    double Expiry() const { return ExpiresAt; }
    int32 PendingSerial() const { return Serial; }
    /** How many presses replaced an older pending one (diagnostics and tests). */
    int32 GetReplacedCount() const { return ReplacedCount; }
    void Clear();

private:
    int32 Serial = 0;
    double ExpiresAt = 0.;
    int32 ReplacedCount = 0;
};
