#pragma once
#include "CoreMinimal.h"
class APaxSectorSurvivalPlayerController;
/** Snapshot the actual local-player projection at screenshot request time. */
FString PaxSurvivalSceneDiagnostics(APaxSectorSurvivalPlayerController& Controller,FIntPoint ViewportSize);
