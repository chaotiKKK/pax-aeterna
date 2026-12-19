#pragma once

#include "CoreMinimal.h"

/** Graphics values captured for the startup diagnostics of one run. */
struct FPaxStartupSnapshot
{
    FString Phase;
    FString StartedAt;
    FString Resolution;
    FString WindowMode;
    int32 Quality = -1;
    float FrameRate = 0.f;
    bool bVSync = true;
    FString RHI;
    FString Adapter;
    FString Driver;
    int32 ConsecutiveAborts = 0;
    bool bSafeMode = false;
};

/** Result of reading the marker left by a previous run that did not exit cleanly. */
struct FPaxStartupDiagnosis
{
    bool bIncident = false;
    bool bIncomplete = false;
    bool bAbortedDuringStartup = false;
    int32 ConsecutiveAborts = 0;
    FPaxStartupSnapshot Previous;
};

/**
 * Detects an aborted previous start through a marker file that is written at
 * process start, advanced when the title is ready and deleted only on a clean
 * exit. The marker never stores gameplay or save data.
 */
class PAXGAME_API FPaxStartupGuard
{
public:
    static FString DefaultMarkerPath();
    static bool ShouldGuardRunForCurrentProcess();

    static void BeginProcessStartup();
    static void UpdateCurrentGraphics();
    static void MarkReady();
    static void MarkCleanExit();

    static bool IsActive();
    static bool HasPendingIncident();
    static const FPaxStartupDiagnosis& GetDiagnosis();
    static bool IsSafeGraphicsModeActive();
    static bool AcceptSafeGraphicsMode(FString* OutError = nullptr);
    static void DismissIncident();

    static bool WriteMarkerFile(const FString& Path, const FPaxStartupSnapshot& Snapshot);
    static bool ReadMarkerFile(const FString& Path, FPaxStartupSnapshot& OutSnapshot);

    /** Test hooks: run the same detection against an isolated marker file. */
    static void BeginStartupForTesting(const FString& MarkerPath);
    static void ResetForTesting();
};
