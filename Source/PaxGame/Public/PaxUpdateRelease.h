#pragma once

#include "CoreMinimal.h"

/** A canonical release version compatible with the Android StoreVersion mapping. */
struct PAXGAME_API FPaxUpdateVersion
{
    static bool TryParse(FStringView Text, FPaxUpdateVersion& OutVersion);
    bool IsNewerThan(const FPaxUpdateVersion& Other) const;
    int32 GetVersionCode() const { return Code; }

private:
    int32 Code = 0;
};

struct FPaxUpdatePackage
{
    FString Name;
    FString Url;
    FString Sha256;
    int64 Size = 0;
};

struct FPaxUpdateRelease
{
    FString Tag;
    FString HtmlUrl;
    FPaxUpdateVersion Version;
    FPaxUpdatePackage Windows;
    FPaxUpdatePackage Android;
};

enum class EPaxUpdatePartialPlan : uint8
{
    StartFresh,
    Resume,
    VerifyComplete,
    DiscardStale,
};

namespace PaxUpdate
{
    inline constexpr const TCHAR* LatestReleaseUrl = TEXT("https://api.github.com/repos/chaotiKKK/pax-aeterna/releases/latest");
    inline constexpr int32 MaxReleaseResponseBytes = 512 * 1024;

    /** Parse one published GitHub release. On any failure OutRelease is empty. */
    PAXGAME_API bool TryParseLatestRelease(const FString& Json, FPaxUpdateRelease& OutRelease);

    /** Classify an existing partial download before a new transfer starts. */
    PAXGAME_API EPaxUpdatePartialPlan PlanDownloadResume(int64 PartialSize, int64 ExpectedSize, int64& OutOffset);

    /** HTTP Range header for resuming at Offset. Empty for a fresh download. */
    PAXGAME_API FString MakeDownloadRangeHeader(int64 Offset);

    /** Accept a complete 200 response or a valid 206 response for exactly the requested prefix. */
    PAXGAME_API bool IsAcceptedDownloadResponse(int32 ResponseCode, int64 ResumeOffset, int64 ExpectedSize,
        const FString& ContentRange);
}
