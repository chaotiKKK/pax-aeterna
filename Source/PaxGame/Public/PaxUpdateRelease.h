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

namespace PaxUpdate
{
    inline constexpr const TCHAR* LatestReleaseUrl = TEXT("https://api.github.com/repos/chaotiKKK/pax-aeterna/releases/latest");
    inline constexpr int32 MaxReleaseResponseBytes = 512 * 1024;

    /** Parse one published GitHub release. On any failure OutRelease is empty. */
    PAXGAME_API bool TryParseLatestRelease(const FString& Json, FPaxUpdateRelease& OutRelease);
}
