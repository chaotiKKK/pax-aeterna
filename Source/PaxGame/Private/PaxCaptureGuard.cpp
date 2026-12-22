#include "PaxCaptureGuard.h"

bool PaxCaptureImageIsBlack(double NonBlackPercent, double MeanLuma)
{
    return !(NonBlackPercent >= PaxCaptureMinNonBlackPercent) || !(MeanLuma >= PaxCaptureMinMeanLuma);
}

FPaxCaptureGuardResult PaxEvaluateCaptureGuard(const FPaxCaptureGuardInput& Input)
{
    FPaxCaptureGuardResult Result;
    // Collect every failed check so one run reports all of its reasons at once;
    // none of them is hidden behind an earlier failure.
    TArray<FString> Reasons;
    auto Fail = [&Reasons](const FString& Message) { Reasons.Add(Message); };
    if (Input.bCombat && Input.bBattle)
    {
        if (Input.bFxSeries)
        {
            if (Input.FxFrames <= 0)
            {
                Fail(TEXT("FX frame series recorded no burst system"));
            }
            else if (Input.FxOnScreenFrames <= 0 || Input.FxOnScreenFrames < Input.FxFrames)
            {
                Fail(FString::Printf(TEXT("FX systems were not on screen in every recorded frame (%d/%d on screen)"),
                    Input.FxOnScreenFrames, Input.FxFrames));
            }
        }
        else
        {
            if (Input.FxActiveNow > 0 && Input.FxOnScreenNow <= 0)
            {
                Fail(TEXT("FX systems are active but none is on screen"));
            }
            if (Input.bFxRequiredNow && Input.FxOnScreenNow <= 0)
            {
                Fail(TEXT("The required FX system is not on screen"));
            }
        }
        if (Input.ReadoutItems > 0 && Input.ReadoutEmptyRects > 0)
        {
            Fail(FString::Printf(TEXT("Readout rects are empty (%d/%d)"), Input.ReadoutEmptyRects, Input.ReadoutItems));
        }
        if (Input.ReadoutItems > 0 && Input.ReadoutOutsideSafe > 0)
        {
            Fail(FString::Printf(TEXT("Readout rects leave the safe area (%d/%d)"), Input.ReadoutOutsideSafe, Input.ReadoutItems));
        }
        if (Input.bReadoutRequired && Input.ReadoutItems <= 0)
        {
            Fail(TEXT("Readout rects are empty (no active readout)"));
        }
    }
    if (Input.ImagesChecked <= 0)
    {
        Fail(TEXT("No captured image was checked"));
    }
    if (Input.ImagesBlack > 0)
    {
        Fail(FString::Printf(TEXT("Captured image is black (%d/%d, min non-black %.3f%%, min mean luma %.3f)"),
            Input.ImagesBlack, Input.ImagesChecked, Input.MinNonBlackPercent, Input.MinMeanLuma));
    }
    Result.bValid = Reasons.Num() == 0;
    Result.Failure = FString::Join(Reasons, TEXT("; "));
    return Result;
}
