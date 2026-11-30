#pragma once
#include "CoreMinimal.h"
class APlayerController;

namespace PaxSurvivalQa
{
enum class EMode : uint8 { None,Capture,LanHost,LanClient };
struct FRequest
{
    EMode Mode=EMode::None;
    bool bRequested=false;
    bool bCouch=false;
    FString CaptureMode,Output,UserDir,Address,Error;
    bool IsValid() const { return bRequested&&Mode!=EMode::None&&Error.IsEmpty(); }
};
/** Pure parsing: no ticker, travel or filesystem writes. */
PAXGAME_API FRequest ParseRequest(const TCHAR* CommandLine);
/** Read-only freshness and profile-isolation checks. */
PAXGAME_API bool ValidateFreshEvidence(const FRequest& Request,FString& Error);
/** The only travel destination is the cooked Survival map or validated LAN address. */
PAXGAME_API bool ApplyTravel(const FRequest& Request,APlayerController* Controller,FString& Error);
}
void StartPaxSectorSurvivalQaBootstrap();
void StopPaxSectorSurvivalQaBootstrap();
