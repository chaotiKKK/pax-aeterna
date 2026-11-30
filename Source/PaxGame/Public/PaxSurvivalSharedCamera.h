#pragma once
#include "CoreMinimal.h"

struct FPaxSurvivalSharedCameraFrame
{
    FVector Center=FVector::ZeroVector;
    float OrthoWidth=8000.f;
};

/** Presentation-only framing. World X points up-screen at the arena's -88 degree camera pitch. */
class PAXGAME_API FPaxSurvivalSharedCamera
{
public:
    static FPaxSurvivalSharedCameraFrame Solo(const FVector& Position,FIntPoint ViewportSize);
    static FPaxSurvivalSharedCameraFrame Fit(const TArray<FVector>& LivingLocalPositions,FIntPoint ViewportSize,
        const FPaxSurvivalSharedCameraFrame& Previous,float DeltaSeconds,bool bReset);
};
