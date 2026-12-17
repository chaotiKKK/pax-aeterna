#include "Misc/AutomationTest.h"
#include "PaxUpdateArchive.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"

namespace
{
    struct FBuildZipEntry
    {
        FString Name;
        TArray<uint8> Data;
        bool bDirectory = false;
    };

    void Put16(TArray<uint8>& Out, uint16 Value)
    {
        Out.Add(static_cast<uint8>(Value & 0xff));
        Out.Add(static_cast<uint8>((Value >> 8) & 0xff));
    }
    void Put32(TArray<uint8>& Out, uint32 Value)
    {
        Out.Add(static_cast<uint8>(Value & 0xff));
        Out.Add(static_cast<uint8>((Value >> 8) & 0xff));
        Out.Add(static_cast<uint8>((Value >> 16) & 0xff));
        Out.Add(static_cast<uint8>((Value >> 24) & 0xff));
    }

    TArray<uint8> BuildStoredZip(const TArray<FBuildZipEntry>& Entries, bool bEncryptedFirst = false,
        uint16 ForcedMethod = 0, bool bDuplicateLast = false)
    {
        TArray<uint8> Bytes;
        struct FRecord { uint32 Offset; uint32 Crc; uint32 Size; TArray<uint8> Name; };
        TArray<FRecord> Records;
        for (int32 Index = 0; Index < Entries.Num(); ++Index)
        {
            const FBuildZipEntry& Entry = Entries[Index];
            FTCHARToUTF8 NameUtf8(*Entry.Name);
            FRecord Record;
            Record.Offset = Bytes.Num();
            Record.Crc = Entry.bDirectory ? 0 : PaxUpdateArchive::Crc32(Entry.Data.GetData(), Entry.Data.Num());
            Record.Size = Entry.Data.Num();
            Record.Name.Append(reinterpret_cast<const uint8*>(NameUtf8.Get()), NameUtf8.Length());
            Records.Add(Record);
            Put32(Bytes, 0x04034b50);
            Put16(Bytes, 20);
            Put16(Bytes, Index == 0 && bEncryptedFirst ? 1 : 0);
            Put16(Bytes, 0);
            Put16(Bytes, 0); Put16(Bytes, 0);
            Put32(Bytes, Record.Crc);
            Put32(Bytes, Record.Size);
            Put32(Bytes, Record.Size);
            Put16(Bytes, static_cast<uint16>(Record.Name.Num()));
            Put16(Bytes, 0);
            Bytes.Append(Record.Name);
            if (!Entry.bDirectory) { Bytes.Append(Entry.Data); }
        }
        const uint32 CentralOffset = Bytes.Num();
        for (int32 Index = 0; Index < Records.Num(); ++Index)
        {
            const FRecord& Record = Records[Index];
            Put32(Bytes, 0x02014b50);
            Put16(Bytes, 0x0314);
            Put16(Bytes, 20);
            Put16(Bytes, Index == 0 && bEncryptedFirst ? 1 : 0);
            Put16(Bytes, Index == 0 ? ForcedMethod : 0);
            Put16(Bytes, 0); Put16(Bytes, 0);
            Put32(Bytes, Record.Crc);
            Put32(Bytes, Record.Size);
            Put32(Bytes, Record.Size);
            Put16(Bytes, static_cast<uint16>(Record.Name.Num()));
            Put16(Bytes, 0); Put16(Bytes, 0);
            Put16(Bytes, 0); Put16(Bytes, 0);
            Put32(Bytes, 0);
            Put32(Bytes, Record.Offset);
            Bytes.Append(Record.Name);
        }
        if (bDuplicateLast && Records.Num() > 0)
        {
            const FRecord& Record = Records[0];
            Put32(Bytes, 0x02014b50);
            Put16(Bytes, 0x0314); Put16(Bytes, 20); Put16(Bytes, 0); Put16(Bytes, 0);
            Put16(Bytes, 0); Put16(Bytes, 0);
            Put32(Bytes, Record.Crc); Put32(Bytes, Record.Size); Put32(Bytes, Record.Size);
            Put16(Bytes, static_cast<uint16>(Record.Name.Num())); Put16(Bytes, 0); Put16(Bytes, 0);
            Put16(Bytes, 0); Put16(Bytes, 0); Put32(Bytes, 0); Put32(Bytes, Record.Offset);
            Bytes.Append(Record.Name);
        }
        const uint32 CentralSize = Bytes.Num() - CentralOffset;
        const uint16 Count = static_cast<uint16>(Records.Num() + (bDuplicateLast ? 1 : 0));
        Put32(Bytes, 0x06054b50);
        Put16(Bytes, 0); Put16(Bytes, 0);
        Put16(Bytes, Count); Put16(Bytes, Count);
        Put32(Bytes, CentralSize);
        Put32(Bytes, CentralOffset);
        Put16(Bytes, 0);
        return Bytes;
    }

    void PutBytes(TArray<uint8>& Out, const TCHAR* Text)
    {
        FTCHARToUTF8 Utf8(Text);
        Out.Append(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length());
    }

    FBuildZipEntry FileEntry(const TCHAR* Name, const TCHAR* Text)
    {
        FBuildZipEntry Entry;
        Entry.Name = Name;
        PutBytes(Entry.Data, Text);
        return Entry;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxUpdateArchiveTest, "Pax.Update.Archive",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxUpdateArchiveTest::RunTest(const FString&)
{
    for (const TCHAR* Unsafe : {TEXT("../evil"), TEXT("/absolute"), TEXT("C:/drive"), TEXT("a\\b"),
        TEXT("a//b"), TEXT("a/./b"), TEXT("a/../b"), TEXT(""), TEXT("folder/"), TEXT("file."), TEXT("bad|name")})
    {
        TestFalse(FString::Printf(TEXT("Reject unsafe path '%s'"), Unsafe), PaxUpdateArchive::IsSafeEntryPath(Unsafe, false));
    }
    TestTrue(TEXT("Accept an ordinary nested file path"), PaxUpdateArchive::IsSafeEntryPath(TEXT("PaxAeterna/Content/file.pak"), false));
    TestTrue(TEXT("Accept an ordinary directory path"), PaxUpdateArchive::IsSafeEntryPath(TEXT("PaxAeterna/Content/"), true));

    const FString Root = FPaths::ProjectSavedDir() / TEXT("Automation/PaxUpdateArchiveTests") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
    IFileManager::Get().MakeDirectory(*Root, true);
    const FString Archive = Root / TEXT("update.zip");
    const FString Extract = Root / TEXT("extract");
    TArray<FBuildZipEntry> Entries;
    FBuildZipEntry Folder;
    Folder.Name = TEXT("PaxAeterna/");
    Folder.bDirectory = true;
    Entries.Add(Folder);
    Entries.Add(FileEntry(TEXT("PaxAeterna.exe"), TEXT("launcher")));
    Entries.Add(FileEntry(TEXT("PaxAeterna/Binaries/Win64/PaxAeterna-Win64-Shipping.exe"), TEXT("game")));

    TestTrue(TEXT("Write valid archive"), FFileHelper::SaveArrayToFile(BuildStoredZip(Entries), *Archive));
    TArray<PaxUpdateArchive::FEntry> Parsed;
    FString Error;
    if (TestTrue(TEXT("Valid archive parses"), PaxUpdateArchive::ReadEntries(Archive, Parsed, Error)))
    {
        TestEqual(TEXT("All entries read"), Parsed.Num(), 3);
        TestTrue(TEXT("Archive has the Windows release layout"), PaxUpdateArchive::HasWindowsReleaseLayout(Parsed));
        TestTrue(TEXT("Valid archive extracts"), PaxUpdateArchive::ExtractTo(Archive, Parsed, Extract, Error));
        TArray<uint8> ReadBack;
        TestTrue(TEXT("Extracted file can be read"),
            FFileHelper::LoadFileToArray(ReadBack, *(Extract / TEXT("PaxAeterna/Binaries/Win64/PaxAeterna-Win64-Shipping.exe"))));
        TestEqual(TEXT("Extracted byte count matches"), ReadBack.Num(), 4);
        TestTrue(TEXT("Extracted bytes match"), ReadBack.Num() == 4 && FMemory::Memcmp(ReadBack.GetData(), "game", 4) == 0);

        // A flipped payload byte passes central-directory parsing but must fail CRC verification.
        TArray<uint8> Tampered = BuildStoredZip(Entries);
        Tampered[31 + FTCHARToUTF8(TEXT("PaxAeterna/")).Length()] ^= 0x01;
        const FString BadCrc = Root / TEXT("badcrc.zip");
        TestTrue(TEXT("Write CRC-tampered archive"), FFileHelper::SaveArrayToFile(Tampered, *BadCrc));
        TArray<PaxUpdateArchive::FEntry> TamperedEntries;
        TestTrue(TEXT("CRC is checked during extraction, not parsing"),
            PaxUpdateArchive::ReadEntries(BadCrc, TamperedEntries, Error));
        TestFalse(TEXT("CRC mismatch rejects extraction"),
            PaxUpdateArchive::ExtractTo(BadCrc, TamperedEntries, Root / TEXT("badcrc"), Error));
        TestFalse(TEXT("Failed extraction leaves no staging files behind"),
            IFileManager::Get().DirectoryExists(*(Root / TEXT("badcrc"))));
    }

    const FString UnsafePath = Root / TEXT("unsafe.zip");
    TestTrue(TEXT("Write traversal archive"), FFileHelper::SaveArrayToFile(
        BuildStoredZip({FileEntry(TEXT("../escape.txt"), TEXT("x"))}), *UnsafePath));
    TestFalse(TEXT("Traversal path is rejected before extraction"),
        PaxUpdateArchive::ReadEntries(UnsafePath, Parsed, Error));
    TestTrue(TEXT("Rejected parse leaves the entry list empty"), Parsed.IsEmpty());

    const FString DuplicatePath = Root / TEXT("duplicate.zip");
    TestTrue(TEXT("Write duplicate archive"), FFileHelper::SaveArrayToFile(
        BuildStoredZip({FileEntry(TEXT("a.txt"), TEXT("one"))}, false, 0, true), *DuplicatePath));
    TestFalse(TEXT("Duplicate names are rejected"), PaxUpdateArchive::ReadEntries(DuplicatePath, Parsed, Error));

    const FString EncryptedPath = Root / TEXT("encrypted.zip");
    TestTrue(TEXT("Write encrypted archive"), FFileHelper::SaveArrayToFile(
        BuildStoredZip({FileEntry(TEXT("a.txt"), TEXT("one"))}, true), *EncryptedPath));
    TestFalse(TEXT("Encrypted entries are rejected"), PaxUpdateArchive::ReadEntries(EncryptedPath, Parsed, Error));

    const FString MethodPath = Root / TEXT("method.zip");
    TestTrue(TEXT("Write unsupported-method archive"), FFileHelper::SaveArrayToFile(
        BuildStoredZip({FileEntry(TEXT("a.txt"), TEXT("one"))}, false, 99), *MethodPath));
    TestFalse(TEXT("Unsupported compression methods are rejected"), PaxUpdateArchive::ReadEntries(MethodPath, Parsed, Error));

    const FString TruncatedPath = Root / TEXT("truncated.zip");
    TArray<uint8> ValidBytes = BuildStoredZip(Entries);
    ValidBytes.SetNum(ValidBytes.Num() / 2);
    TestTrue(TEXT("Write truncated archive"), FFileHelper::SaveArrayToFile(ValidBytes, *TruncatedPath));
    TestFalse(TEXT("Truncated archives are rejected"), PaxUpdateArchive::ReadEntries(TruncatedPath, Parsed, Error));

    const FString NoLayoutPath = Root / TEXT("nolayout.zip");
    TestTrue(TEXT("Write archive without release executables"), FFileHelper::SaveArrayToFile(
        BuildStoredZip({FileEntry(TEXT("readme.txt"), TEXT("x"))}), *NoLayoutPath));
    TestTrue(TEXT("Layout-free archive still parses"), PaxUpdateArchive::ReadEntries(NoLayoutPath, Parsed, Error));
    TestFalse(TEXT("Archive without executables is not installable"), PaxUpdateArchive::HasWindowsReleaseLayout(Parsed));

    IFileManager::Get().DeleteDirectory(*Root, false, true);
    return true;
}
