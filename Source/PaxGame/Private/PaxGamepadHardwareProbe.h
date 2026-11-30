#pragma once
#include "CoreMinimal.h"

namespace PaxGamepadHardwareQa
{
struct FRequest
{
    bool bRequested=false,bValid=false;
    FString Output,UserDir,Error;
};
FRequest Parse(const TCHAR* CommandLine);
}
void StartPaxGamepadHardwareProbe();
void StopPaxGamepadHardwareProbe();
