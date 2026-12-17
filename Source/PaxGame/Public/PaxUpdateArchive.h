#pragma once

#include "CoreMinimal.h"

/** Strict ZIP reader for verified Pax Windows update packages. */
namespace PaxUpdateArchive
{
    inline constexpr int32 MaxEntries = 512;
    inline constexpr int32 MaxPathLength = 240;
    inline constexpr uint64 MaxTotalUncompressed = 4ull * 1024 * 1024 * 1024;

    struct FEntry
    {
        FString Path;
        uint32 Crc32 = 0;
        uint64 CompressedSize = 0;
        uint64 UncompressedSize = 0;
        uint32 LocalHeaderOffset = 0;
        uint16 Method = 0;
        bool bDirectory = false;
    };

    /** Reject traversal, absolute paths, drive letters, backslashes and empty segments. */
    PAXGAME_API bool IsSafeEntryPath(const FString& Path, bool bDirectory);

    /** Parse and validate the central directory without extracting any bytes. */
    PAXGAME_API bool ReadEntries(const FString& ArchivePath, TArray<FEntry>& OutEntries, FString& OutError);

    /** Extract validated entries into a fresh directory and verify size and CRC per file. */
    PAXGAME_API bool ExtractTo(const FString& ArchivePath, const TArray<FEntry>& Entries,
        const FString& StagingDir, FString& OutError);

    /** True when the archive contains the staged Windows launcher and Shipping executable. */
    PAXGAME_API bool HasWindowsReleaseLayout(const TArray<FEntry>& Entries);

    PAXGAME_API uint32 Crc32(const uint8* Data, int64 Length, uint32 Seed = 0);
}
