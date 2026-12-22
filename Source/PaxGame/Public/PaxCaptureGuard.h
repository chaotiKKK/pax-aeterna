#pragma once

#include "CoreMinimal.h"

/**
 * Pure validation of one presentation capture run. The capture path fills this
 * from the real render state and the saved images, so a black frame, an
 * off-screen effect series or empty readout rectangles can never report valid.
 */
struct FPaxCaptureGuardInput
{
    bool bCombat = false;
    bool bBattle = false;
    /** Multi-frame battle series that measures burst systems per frame. */
    bool bFxSeries = false;
    /** Single-frame capture that must show a burst system (FXOnly or kill fixture). */
    bool bFxRequiredNow = false;
    /** Capture that must show at least one active readout rectangle. */
    bool bReadoutRequired = false;
    int32 FxFrames = 0;
    int32 FxOnScreenFrames = 0;
    int32 FxActiveNow = 0;
    int32 FxOnScreenNow = 0;
    int32 ReadoutItems = 0;
    int32 ReadoutEmptyRects = 0;
    int32 ReadoutOutsideSafe = 0;
    int32 ImagesChecked = 0;
    int32 ImagesBlack = 0;
    double MinNonBlackPercent = 100.;
    double MinMeanLuma = 255.;
};

struct FPaxCaptureGuardResult
{
    bool bValid = true;
    /** Empty when valid. Otherwise every failed check, separated by "; ". */
    FString Failure;
};

/** An image counts as black below this share of non-black pixels or this mean luminance. */
constexpr double PaxCaptureMinNonBlackPercent = 0.10;
constexpr double PaxCaptureMinMeanLuma = 0.25;

PAXGAME_API bool PaxCaptureImageIsBlack(double NonBlackPercent, double MeanLuma);
PAXGAME_API FPaxCaptureGuardResult PaxEvaluateCaptureGuard(const FPaxCaptureGuardInput& Input);
