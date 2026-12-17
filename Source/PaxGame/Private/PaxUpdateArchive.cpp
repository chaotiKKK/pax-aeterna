#include "PaxUpdateArchive.h"

#include "HAL/FileManager.h"
#include "Misc/Crc.h"
#include "Misc/Paths.h"
#include "Serialization/Archive.h"

#if PLATFORM_WINDOWS || PLATFORM_ANDROID
THIRD_PARTY_INCLUDES_START
#include <zlib.h>
THIRD_PARTY_INCLUDES_END
#endif

namespace
{
    constexpr uint32 LocalSignature = 0x04034b50;
    constexpr uint32 CentralSignature = 0x02014b50;
    constexpr uint32 EndSignature = 0x06054b50;
    constexpr uint32 Zip64LocatorSignature = 0x07064b50;
    constexpr int64 MaxCentralDirectoryBytes = 8 * 1024 * 1024;
    constexpr uint64 MaxSingleEntryBytes = 3ull * 1024 * 1024 * 1024;
    constexpr uint32 MaxCompressionRatio = 400;

    uint16 Read16(const uint8* Data) { return static_cast<uint16>(Data[0] | (Data[1] << 8)); }
    uint32 Read32(const uint8* Data)
    {
        return static_cast<uint32>(Data[0]) | (static_cast<uint32>(Data[1]) << 8)
            | (static_cast<uint32>(Data[2]) << 16) | (static_cast<uint32>(Data[3]) << 24);
    }

    bool ReadBlock(FArchive& Reader, int64 Offset, uint8* Data, int64 Size)
    {
        if (Offset < 0 || Size < 0) { return false; }
        Reader.Seek(Offset);
        Reader.Serialize(Data, Size);
        return !Reader.IsError();
    }

    bool Fail(FString& Error, const TCHAR* Reason)
    {
        Error = Reason;
        return false;
    }
}

bool PaxUpdateArchive::IsSafeEntryPath(const FString& Path, bool bDirectory)
{
    if (Path.IsEmpty() || Path.Len() > MaxPathLength || Path.Contains(TEXT("\\")))
    {
        return false;
    }
    FString Clean = Path;
    if (bDirectory)
    {
        if (!Clean.EndsWith(TEXT("/"))) { return false; }
        Clean.LeftChopInline(1);
    }
    else if (Clean.EndsWith(TEXT("/")))
    {
        return false;
    }
    if (Clean.IsEmpty() || Clean.StartsWith(TEXT("/")) || Clean.Contains(TEXT(":")))
    {
        return false;
    }
    TArray<FString> Segments;
    Clean.ParseIntoArray(Segments, TEXT("/"), false);
    for (const FString& Segment : Segments)
    {
        if (Segment.IsEmpty() || Segment == TEXT(".") || Segment == TEXT("..") || Segment.EndsWith(TEXT(" "))
            || Segment.EndsWith(TEXT(".")))
        {
            return false;
        }
        for (const TCHAR Character : Segment)
        {
            if (Character < 0x20 || Character == 0x7f || Character == TEXT('*') || Character == TEXT('?')
                || Character == TEXT('"') || Character == TEXT('<') || Character == TEXT('>') || Character == TEXT('|'))
            {
                return false;
            }
        }
    }
    return true;
}

uint32 PaxUpdateArchive::Crc32(const uint8* Data, int64 Length, uint32 Seed)
{
#if PLATFORM_WINDOWS || PLATFORM_ANDROID
    uLong Value = static_cast<uLong>(Seed);
    const Bytef* Cursor = Data;
    int64 Remaining = Length;
    while (Remaining > 0)
    {
        const uInt Chunk = static_cast<uInt>(FMath::Min<int64>(Remaining, 0xffffffffll));
        Value = crc32(Value, Cursor, Chunk);
        Cursor += Chunk;
        Remaining -= Chunk;
    }
    return static_cast<uint32>(Value);
#else
    return FCrc::MemCrc32(Data, Length, static_cast<int32>(Seed));
#endif
}

bool PaxUpdateArchive::ReadEntries(const FString& ArchivePath, TArray<FEntry>& OutEntries, FString& OutError)
{
    OutEntries.Reset();
    OutError.Reset();
    TUniquePtr<FArchive> Reader(IFileManager::Get().CreateFileReader(*ArchivePath));
    if (!Reader.IsValid())
    {
        return Fail(OutError, TEXT("Das Update-Paket konnte nicht geöffnet werden."));
    }
    const int64 FileSize = Reader->TotalSize();
    if (FileSize < 22 || FileSize > static_cast<int64>(MaxSingleEntryBytes))
    {
        return Fail(OutError, TEXT("Das Update-Paket hat eine ungültige Größe."));
    }

    const int64 TailSize = FMath::Min<int64>(FileSize, 65557);
    TArray<uint8> Tail;
    Tail.SetNumUninitialized(static_cast<int32>(TailSize));
    if (!ReadBlock(*Reader, FileSize - TailSize, Tail.GetData(), TailSize))
    {
        return Fail(OutError, TEXT("Das Update-Paket ist beschädigt."));
    }
    int32 EndIndex = INDEX_NONE;
    for (int32 Index = Tail.Num() - 22; Index >= 0; --Index)
    {
        if (Read32(Tail.GetData() + Index) == EndSignature
            && Index + 22 + Read16(Tail.GetData() + Index + 20) == Tail.Num())
        {
            EndIndex = Index;
            break;
        }
    }
    if (EndIndex == INDEX_NONE)
    {
        return Fail(OutError, TEXT("Das Update-Paket ist kein gültiges ZIP-Archiv."));
    }
    const uint8* End = Tail.GetData() + EndIndex;
    const uint16 Disk = Read16(End + 4);
    const uint16 CentralDisk = Read16(End + 6);
    const uint16 EntriesOnDisk = Read16(End + 8);
    const uint16 EntryCount = Read16(End + 10);
    const uint32 CentralSize = Read32(End + 12);
    const uint32 CentralOffset = Read32(End + 16);
    if (Disk != 0 || CentralDisk != 0 || EntriesOnDisk != EntryCount || EntryCount == 0
        || EntryCount > MaxEntries || CentralSize == 0 || CentralSize > MaxCentralDirectoryBytes
        || EntryCount == 0xffff || CentralSize == 0xffffffff || CentralOffset == 0xffffffff
        || static_cast<int64>(CentralOffset) + CentralSize > FileSize - TailSize + EndIndex)
    {
        return Fail(OutError, TEXT("Das Update-Paket nutzt nicht unterstützte ZIP-Optionen."));
    }

    uint8 Locator[20]{};
    const int64 LocatorOffset = FileSize - TailSize + EndIndex - 20;
    if (LocatorOffset >= 0 && ReadBlock(*Reader, LocatorOffset, Locator, 20)
        && Read32(Locator) == Zip64LocatorSignature)
    {
        return Fail(OutError, TEXT("ZIP64-Pakete werden nicht unterstützt."));
    }

    TArray<uint8> Central;
    Central.SetNumUninitialized(static_cast<int32>(CentralSize));
    if (!ReadBlock(*Reader, CentralOffset, Central.GetData(), CentralSize))
    {
        return Fail(OutError, TEXT("Das Inhaltsverzeichnis des Updates ist beschädigt."));
    }

    TArray<FEntry> Entries;
    Entries.Reserve(EntryCount);
    uint64 TotalUncompressed = 0;
    int64 Position = 0;
    for (int32 Index = 0; Index < EntryCount; ++Index)
    {
        if (Position + 46 > CentralSize || Read32(Central.GetData() + Position) != CentralSignature)
        {
            return Fail(OutError, TEXT("Das Inhaltsverzeichnis des Updates ist beschädigt."));
        }
        const uint8* Header = Central.GetData() + Position;
        const uint16 Flags = Read16(Header + 8);
        const uint16 Method = Read16(Header + 10);
        const uint32 Crc = Read32(Header + 16);
        const uint32 Compressed = Read32(Header + 20);
        const uint32 Uncompressed = Read32(Header + 24);
        const uint16 NameLength = Read16(Header + 28);
        const uint16 ExtraLength = Read16(Header + 30);
        const uint16 CommentLength = Read16(Header + 32);
        const uint16 StartDisk = Read16(Header + 34);
        const uint32 ExternalAttributes = Read32(Header + 38);
        const uint32 LocalOffset = Read32(Header + 42);
        const int64 Next = Position + 46 + NameLength + ExtraLength + CommentLength;
        if (Next > CentralSize || NameLength == 0 || Compressed == 0xffffffff || Uncompressed == 0xffffffff
            || LocalOffset == 0xffffffff || StartDisk != 0 || (Flags & 0x0001) != 0)
        {
            return Fail(OutError, TEXT("Das Update enthält verschlüsselte oder unzulässige Einträge."));
        }
        if ((Method != 0 && Method != 8) || (Method == 0 && Compressed != Uncompressed))
        {
            return Fail(OutError, TEXT("Das Update nutzt ein nicht erlaubtes Kompressionsverfahren."));
        }
        if ((ExternalAttributes & 0xF0000000u) == 0xA0000000u)
        {
            return Fail(OutError, TEXT("Das Update enthält symbolische Verknüpfungen."));
        }

        const FUTF8ToTCHAR Decoded(reinterpret_cast<const ANSICHAR*>(Header + 46), NameLength);
        FString Path(Decoded.Length(), Decoded.Get());
        const bool bDirectory = Path.EndsWith(TEXT("/"));
        if (!IsSafeEntryPath(Path, bDirectory))
        {
            return Fail(OutError, TEXT("Das Update enthält einen unsicheren Dateipfad."));
        }
        if (Uncompressed > MaxSingleEntryBytes || TotalUncompressed > MaxTotalUncompressed - Uncompressed)
        {
            return Fail(OutError, TEXT("Das Update ist entpackt zu groß."));
        }
        if (Uncompressed > 0 && Compressed == 0)
        {
            return Fail(OutError, TEXT("Das Update enthält einen ungültigen Dateieintrag."));
        }
        if (Compressed > 0 && Uncompressed / FMath::Max<uint32>(Compressed, 1) > MaxCompressionRatio)
        {
            return Fail(OutError, TEXT("Das Update enthält einen unplausiblen Kompressionsgrad."));
        }
        if (bDirectory && (Compressed != 0 || Uncompressed != 0))
        {
            return Fail(OutError, TEXT("Das Update enthält ein ungültiges Verzeichnis."));
        }
        for (const FEntry& Previous : Entries)
        {
            if (Previous.Path.Equals(Path, ESearchCase::IgnoreCase))
            {
                return Fail(OutError, TEXT("Das Update enthält doppelte Dateipfade."));
            }
            const bool bPathBelowFile = Path.StartsWith(Previous.Path + (Previous.bDirectory ? TEXT("") : TEXT("/")), ESearchCase::IgnoreCase);
            const bool bPreviousBelowFile = Previous.Path.StartsWith(Path + (bDirectory ? TEXT("") : TEXT("/")), ESearchCase::IgnoreCase);
            if ((bPathBelowFile && !Previous.bDirectory) || (bPreviousBelowFile && !bDirectory))
            {
                return Fail(OutError, TEXT("Das Update enthält widersprüchliche Dateipfade."));
            }
        }

        FEntry Entry;
        Entry.Path = MoveTemp(Path);
        Entry.Crc32 = Crc;
        Entry.CompressedSize = Compressed;
        Entry.UncompressedSize = Uncompressed;
        Entry.LocalHeaderOffset = LocalOffset;
        Entry.Method = Method;
        Entry.bDirectory = bDirectory;
        Entries.Add(MoveTemp(Entry));
        TotalUncompressed += Uncompressed;
        Position = Next;
    }
    if (Position != CentralSize)
    {
        return Fail(OutError, TEXT("Das Inhaltsverzeichnis des Updates hat unerwartete Daten."));
    }
    OutEntries = MoveTemp(Entries);
    return true;
}

bool PaxUpdateArchive::HasWindowsReleaseLayout(const TArray<FEntry>& Entries)
{
    bool bLauncher = false;
    bool bShipping = false;
    for (const FEntry& Entry : Entries)
    {
        bLauncher |= Entry.Path.Equals(TEXT("PaxAeterna.exe"), ESearchCase::IgnoreCase) && !Entry.bDirectory;
        bShipping |= Entry.Path.Equals(TEXT("PaxAeterna/Binaries/Win64/PaxAeterna-Win64-Shipping.exe"),
            ESearchCase::IgnoreCase) && !Entry.bDirectory;
    }
    return bLauncher && bShipping;
}

bool PaxUpdateArchive::ExtractTo(const FString& ArchivePath, const TArray<FEntry>& Entries,
    const FString& StagingDir, FString& OutError)
{
    OutError.Reset();
    if (Entries.IsEmpty() || Entries.Num() > MaxEntries || !IFileManager::Get().MakeDirectory(*StagingDir, true))
    {
        return Fail(OutError, TEXT("Der Installationsordner konnte nicht angelegt werden."));
    }
    TUniquePtr<FArchive> Reader(IFileManager::Get().CreateFileReader(*ArchivePath));
    if (!Reader.IsValid())
    {
        return Fail(OutError, TEXT("Das Update-Paket konnte nicht geöffnet werden."));
    }
    const int64 FileSize = Reader->TotalSize();
    TArray<uint8> Input;
    Input.SetNumUninitialized(64 * 1024);
    TArray<uint8> Output;
    Output.SetNumUninitialized(64 * 1024);
    bool bSuccess = true;
    const TCHAR* FailureReason = TEXT("Das Update konnte nicht entpackt werden.");

    for (const FEntry& Entry : Entries)
    {
        if (!IsSafeEntryPath(Entry.Path, Entry.bDirectory))
        {
            bSuccess = false; FailureReason = TEXT("Das Update enthält einen unsicheren Dateipfad."); break;
        }
        const FString Destination = StagingDir / Entry.Path;
        if (Entry.bDirectory)
        {
            if (!IFileManager::Get().MakeDirectory(*Destination, true))
            {
                bSuccess = false; FailureReason = TEXT("Ein Update-Ordner konnte nicht angelegt werden."); break;
            }
            continue;
        }
        if (!IFileManager::Get().MakeDirectory(*FPaths::GetPath(Destination), true))
        {
            bSuccess = false; FailureReason = TEXT("Ein Update-Ordner konnte nicht angelegt werden."); break;
        }

        uint8 Local[30]{};
        if (Entry.LocalHeaderOffset > static_cast<uint64>(FileSize - 30)
            || !ReadBlock(*Reader, Entry.LocalHeaderOffset, Local, 30) || Read32(Local) != LocalSignature)
        {
            bSuccess = false; FailureReason = TEXT("Ein Update-Eintrag ist beschädigt."); break;
        }
        const uint16 LocalFlags = Read16(Local + 6);
        const uint16 LocalMethod = Read16(Local + 8);
        const uint16 NameLength = Read16(Local + 26);
        const uint16 ExtraLength = Read16(Local + 28);
        const int64 DataOffset = static_cast<int64>(Entry.LocalHeaderOffset) + 30 + NameLength + ExtraLength;
        if ((LocalFlags & 0x0001) != 0 || LocalMethod != Entry.Method
            || DataOffset < 0 || Entry.CompressedSize > static_cast<uint64>(FileSize - DataOffset))
        {
            bSuccess = false; FailureReason = TEXT("Ein Update-Eintrag ist beschädigt."); break;
        }
        if (!ReadBlock(*Reader, static_cast<int64>(Entry.LocalHeaderOffset) + 30, Input.GetData(), NameLength))
        {
            bSuccess = false; FailureReason = TEXT("Ein Update-Eintrag ist beschädigt."); break;
        }
        // Compare the local name bytes with the validated central name bytes.
        FTCHARToUTF8 ExpectedName(*Entry.Path);
        if (ExpectedName.Length() != NameLength
            || FMemory::Memcmp(Input.GetData(), ExpectedName.Get(), NameLength) != 0)
        {
            bSuccess = false; FailureReason = TEXT("Ein Update-Eintrag hat einen widersprüchlichen Namen."); break;
        }

        TUniquePtr<FArchive> Writer(IFileManager::Get().CreateFileWriter(*Destination, FILEWRITE_NoReplaceExisting));
        if (!Writer.IsValid())
        {
            bSuccess = false; FailureReason = TEXT("Eine Update-Datei konnte nicht geschrieben werden."); break;
        }
        Reader->Seek(DataOffset);
        uint64 Remaining = Entry.CompressedSize;
        uint64 Written = 0;
        uint32 Crc = Crc32(nullptr, 0, 0);
        if (Entry.Method == 0)
        {
            while (Remaining > 0)
            {
                const int64 Chunk = static_cast<int64>(FMath::Min<uint64>(Remaining, Input.Num()));
                Reader->Serialize(Input.GetData(), Chunk);
                Writer->Serialize(Input.GetData(), Chunk);
                if (Reader->IsError() || Writer->IsError())
                {
                    bSuccess = false; FailureReason = TEXT("Eine Update-Datei konnte nicht geschrieben werden."); break;
                }
                Crc = Crc32(Input.GetData(), Chunk, Crc);
                Written += Chunk;
                Remaining -= Chunk;
            }
        }
        else
        {
#if PLATFORM_WINDOWS || PLATFORM_ANDROID
            z_stream Stream{};
            if (inflateInit2(&Stream, -MAX_WBITS) != Z_OK)
            {
                bSuccess = false; FailureReason = TEXT("Der Update-Entpacker ist nicht verfügbar."); break;
            }
            int Result = Z_OK;
            bool bStreamEnd = false;
            uint64 Produced = 0;
            while (bSuccess)
            {
                if (Stream.avail_in == 0 && Remaining > 0)
                {
                    const uInt Chunk = static_cast<uInt>(FMath::Min<uint64>(Remaining, Input.Num()));
                    Reader->Serialize(Input.GetData(), Chunk);
                    if (Reader->IsError())
                    {
                        bSuccess = false; FailureReason = TEXT("Das Update-Paket ist beschädigt."); break;
                    }
                    Stream.next_in = Input.GetData();
                    Stream.avail_in = Chunk;
                    Remaining -= Chunk;
                }
                Stream.next_out = Output.GetData();
                Stream.avail_out = Output.Num();
                Result = inflate(&Stream, Z_NO_FLUSH);
                if (Result != Z_OK && Result != Z_STREAM_END)
                {
                    bSuccess = false; FailureReason = TEXT("Ein Update-Eintrag ist beschädigt."); break;
                }
                const int64 Have = Output.Num() - static_cast<int64>(Stream.avail_out);
                if (Have > 0)
                {
                    if (Produced + Have > Entry.UncompressedSize)
                    {
                        bSuccess = false; FailureReason = TEXT("Ein Update-Eintrag ist beschädigt."); break;
                    }
                    Writer->Serialize(Output.GetData(), Have);
                    if (Writer->IsError())
                    {
                        bSuccess = false; FailureReason = TEXT("Eine Update-Datei konnte nicht geschrieben werden."); break;
                    }
                    Crc = Crc32(Output.GetData(), Have, Crc);
                    Produced += Have;
                }
                if (Result == Z_STREAM_END)
                {
                    bStreamEnd = true;
                    break;
                }
                if (Have == 0 && Stream.avail_in == 0 && Remaining == 0)
                {
                    bSuccess = false; FailureReason = TEXT("Ein Update-Eintrag ist unvollständig."); break;
                }
            }
            inflateEnd(&Stream);
            if (bSuccess && (!bStreamEnd || Stream.avail_in != 0 || Remaining != 0
                || Produced != Entry.UncompressedSize))
            {
                bSuccess = false; FailureReason = TEXT("Ein Update-Eintrag ist unvollständig.");
            }
            Written = Produced;
#else
            bSuccess = false; FailureReason = TEXT("Das Update-Format wird auf dieser Plattform nicht unterstützt.");
#endif
        }
        if (bSuccess)
        {
            const bool bClosed = Writer->Close();
            Writer.Reset();
            if (!bClosed || Written != Entry.UncompressedSize || Crc != Entry.Crc32)
            {
                bSuccess = false; FailureReason = TEXT("Eine Update-Datei ist beschädigt.");
            }
        }
        if (!bSuccess) { break; }
    }

    if (!bSuccess)
    {
        IFileManager::Get().DeleteDirectory(*StagingDir, false, true);
        OutError = FailureReason;
        return false;
    }
    return true;
}
