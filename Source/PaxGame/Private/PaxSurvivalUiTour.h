#pragma once

#include "CoreMinimal.h"

namespace PaxSurvivalUiTour
{
struct FRequest
{
    FString Prefix;
    FString UserDir;
    FString Error;
    int32 Theme = 0;
    bool bRequested = false;
    bool bDefeat = false;
    bool IsValid() const { return bRequested && Error.IsEmpty(); }
};

FRequest ParseRequest(const TCHAR* CommandLine);
bool ValidateFreshEvidence(const FRequest& Request, FString& Error);
}

bool StartPaxSurvivalUiTour();
void StopPaxSurvivalUiTour();
