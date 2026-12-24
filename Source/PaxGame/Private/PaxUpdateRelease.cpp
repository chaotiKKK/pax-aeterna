#include "PaxUpdateRelease.h"

#include "Dom/JsonObject.h"
#include "Misc/DateTime.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
    constexpr int64 MaxPackageBytes = 2ll * 1024 * 1024 * 1024;
    constexpr const TCHAR* ReleaseRoot = TEXT("https://github.com/chaotiKKK/pax-aeterna/releases/");

    bool IsAsciiHexDigit(TCHAR Character)
    {
        return (Character >= TEXT('0') && Character <= TEXT('9'))
            || (Character >= TEXT('a') && Character <= TEXT('f'))
            || (Character >= TEXT('A') && Character <= TEXT('F'));
    }

    bool ParseDecimal(const FString& Text, int32& Offset, int64& OutValue)
    {
        const int32 Start = Offset;
        int64 Value = 0;
        while (Offset < Text.Len() && Text[Offset] >= TEXT('0') && Text[Offset] <= TEXT('9'))
        {
            const int64 Digit = Text[Offset++] - TEXT('0');
            if (Value > (TNumericLimits<int64>::Max() - Digit) / 10)
            {
                return false;
            }
            Value = Value * 10 + Digit;
        }
        if (Offset == Start)
        {
            return false;
        }
        OutValue = Value;
        return true;
    }

    bool TryParsePackage(const FJsonObject& Asset, const FString& ExpectedName, const FString& DownloadRoot,
        FPaxUpdatePackage& OutPackage)
    {
        FString UploadState;
        FString Url;
        FString Digest;
        double Size = 0;
        if (!Asset.TryGetStringField(TEXT("state"), UploadState) || !UploadState.Equals(TEXT("uploaded"), ESearchCase::CaseSensitive)
            || !Asset.TryGetStringField(TEXT("browser_download_url"), Url) || !Url.Equals(DownloadRoot + ExpectedName, ESearchCase::CaseSensitive)
            || !Asset.TryGetStringField(TEXT("digest"), Digest) || Digest.Len() != 71
            || !Digest.StartsWith(TEXT("sha256:"), ESearchCase::CaseSensitive)
            || !Asset.TryGetNumberField(TEXT("size"), Size) || !FMath::IsFinite(Size)
            || Size < 1 || Size > static_cast<double>(MaxPackageBytes) || Size != FMath::FloorToDouble(Size))
        {
            return false;
        }
        for (int32 Index = 7; Index < Digest.Len(); ++Index)
        {
            if (!IsAsciiHexDigit(Digest[Index]))
            {
                return false;
            }
        }

        OutPackage.Name = ExpectedName;
        OutPackage.Url = MoveTemp(Url);
        OutPackage.Sha256 = Digest.RightChop(7).ToLower();
        OutPackage.Size = static_cast<int64>(Size);
        return true;
    }
}

bool FPaxUpdateVersion::TryParse(FStringView Text, FPaxUpdateVersion& OutVersion)
{
    OutVersion = {};
    int32 Offset = 0;
    int32 Parts[3] = {};
    for (int32 Component = 0; Component < UE_ARRAY_COUNT(Parts); ++Component)
    {
        const int32 Start = Offset;
        const int32 MaxValue = Component == 0 ? 2100 : 999;
        while (Offset < Text.Len() && Text[Offset] != TEXT('.'))
        {
            const TCHAR Digit = Text[Offset++];
            if (Digit < TEXT('0') || Digit > TEXT('9'))
            {
                return false;
            }
            Parts[Component] = Parts[Component] * 10 + (Digit - TEXT('0'));
            if (Parts[Component] > MaxValue)
            {
                return false;
            }
        }
        if (Offset == Start || (Offset - Start > 1 && Text[Start] == TEXT('0')))
        {
            return false;
        }
        if (Component + 1 < UE_ARRAY_COUNT(Parts))
        {
            if (Offset == Text.Len())
            {
                return false;
            }
            ++Offset;
        }
    }

    const int64 Code = Parts[0] * 1000000ll + Parts[1] * 1000ll + Parts[2];
    if (Offset != Text.Len() || Code < 1 || Code > 2100000000ll)
    {
        return false;
    }
    OutVersion.Code = static_cast<int32>(Code);
    return true;
}

bool FPaxUpdateVersion::IsNewerThan(const FPaxUpdateVersion& Other) const
{
    return Other.Code > 0 && Code > Other.Code;
}

bool PaxUpdate::TryParseLatestRelease(const FString& Json, FPaxUpdateRelease& OutRelease)
{
    OutRelease = {};
    if (Json.IsEmpty() || Json.Len() > MaxReleaseResponseBytes)
    {
        return false;
    }

    TSharedPtr<FJsonObject> Root;
    const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
    if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
    {
        return false;
    }

    FPaxUpdateRelease Candidate;
    bool bDraft = true;
    bool bPreview = true;
    FString ReleaseUrl;
    FString Published;
    FDateTime PublishedAt;
    const TArray<TSharedPtr<FJsonValue>>* Assets = nullptr;
    if (!Root->TryGetBoolField(TEXT("draft"), bDraft) || bDraft
        || !Root->TryGetBoolField(TEXT("prerelease"), bPreview) || bPreview
        || !Root->TryGetStringField(TEXT("tag_name"), Candidate.Tag)
        || !Candidate.Tag.StartsWith(TEXT("v"), ESearchCase::CaseSensitive)
        || !FPaxUpdateVersion::TryParse(FStringView(Candidate.Tag).RightChop(1), Candidate.Version)
        || !Root->TryGetStringField(TEXT("html_url"), ReleaseUrl)
        || !ReleaseUrl.Equals(FString(ReleaseRoot) + TEXT("tag/") + Candidate.Tag, ESearchCase::CaseSensitive)
        || !Root->TryGetStringField(TEXT("published_at"), Published) || !FDateTime::ParseIso8601(*Published, PublishedAt)
        || !Root->TryGetArrayField(TEXT("assets"), Assets) || !Assets)
    {
        return false;
    }

    Candidate.HtmlUrl = MoveTemp(ReleaseUrl);
    const FString NamePrefix = TEXT("PaxAeterna-") + Candidate.Tag.RightChop(1);
    const FString WindowsName = NamePrefix + TEXT("-Windows.zip");
    const FString AndroidName = NamePrefix + TEXT("-Android.apk");
    const FString DownloadRoot = FString(ReleaseRoot) + TEXT("download/") + Candidate.Tag + TEXT("/");
    for (const TSharedPtr<FJsonValue>& Value : *Assets)
    {
        const TSharedPtr<FJsonObject>* Asset = nullptr;
        FString Name;
        if (!Value || !Value->TryGetObject(Asset) || !Asset || !*Asset
            || !(*Asset)->TryGetStringField(TEXT("name"), Name))
        {
            return false;
        }

        FPaxUpdatePackage* Package = nullptr;
        if (Name.Equals(WindowsName, ESearchCase::CaseSensitive))
        {
            Package = &Candidate.Windows;
        }
        else if (Name.Equals(AndroidName, ESearchCase::CaseSensitive))
        {
            Package = &Candidate.Android;
        }
        if (Package && (!Package->Name.IsEmpty() || !TryParsePackage(**Asset, Name, DownloadRoot, *Package)))
        {
            return false;
        }
    }

    if (Candidate.Windows.Name.IsEmpty() || Candidate.Android.Name.IsEmpty())
    {
        return false;
    }
    OutRelease = MoveTemp(Candidate);
    return true;
}

bool PaxUpdate::TryParsePublishedVersion(const FString& Json, FString& OutTag, FPaxUpdateVersion& OutVersion)
{
    OutTag.Reset();
    OutVersion = {};
    if (Json.IsEmpty() || Json.Len() > MaxReleaseResponseBytes)
    {
        return false;
    }

    TSharedPtr<FJsonObject> Root;
    const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
    if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
    {
        return false;
    }

    FString Tag;
    FString ReleaseUrl;
    FString Published;
    FDateTime PublishedAt;
    bool bDraft = true;
    bool bPreview = true;
    FPaxUpdateVersion Version;
    const TArray<TSharedPtr<FJsonValue>>* Assets = nullptr;
    if (!Root->TryGetBoolField(TEXT("draft"), bDraft) || bDraft
        || !Root->TryGetBoolField(TEXT("prerelease"), bPreview) || bPreview
        || !Root->TryGetStringField(TEXT("tag_name"), Tag)
        || !Tag.StartsWith(TEXT("v"), ESearchCase::CaseSensitive)
        || !FPaxUpdateVersion::TryParse(FStringView(Tag).RightChop(1), Version)
        || !Root->TryGetStringField(TEXT("html_url"), ReleaseUrl)
        || !ReleaseUrl.Equals(FString(ReleaseRoot) + TEXT("tag/") + Tag, ESearchCase::CaseSensitive)
        || !Root->TryGetStringField(TEXT("published_at"), Published) || !FDateTime::ParseIso8601(*Published, PublishedAt)
        || !Root->TryGetArrayField(TEXT("assets"), Assets) || !Assets)
    {
        return false;
    }
    OutTag = MoveTemp(Tag);
    OutVersion = Version;
    return true;
}

EPaxUpdatePartialPlan PaxUpdate::PlanDownloadResume(int64 PartialSize, int64 ExpectedSize, int64& OutOffset)
{
    OutOffset = 0;
    if (ExpectedSize <= 0 || PartialSize < 0 || PartialSize > ExpectedSize)
    {
        return EPaxUpdatePartialPlan::DiscardStale;
    }
    if (PartialSize == 0)
    {
        return EPaxUpdatePartialPlan::StartFresh;
    }
    if (PartialSize == ExpectedSize)
    {
        return EPaxUpdatePartialPlan::VerifyComplete;
    }
    OutOffset = PartialSize;
    return EPaxUpdatePartialPlan::Resume;
}

FString PaxUpdate::MakeDownloadRangeHeader(int64 Offset)
{
    return Offset > 0 ? FString::Printf(TEXT("bytes=%lld-"), static_cast<long long>(Offset)) : FString();
}

bool PaxUpdate::IsAcceptedDownloadResponse(int32 ResponseCode, int64 ResumeOffset, int64 ExpectedSize,
    const FString& ContentRange)
{
    if (ExpectedSize <= 0 || ResumeOffset < 0 || ResumeOffset >= ExpectedSize)
    {
        return false;
    }
    if (ResponseCode == 200)
    {
        return ResumeOffset == 0;
    }
    if (ResponseCode != 206 || ResumeOffset == 0)
    {
        return false;
    }
    if (!ContentRange.StartsWith(TEXT("bytes "), ESearchCase::IgnoreCase))
    {
        return false;
    }
    int32 Offset = 6;
    int64 Start = 0, End = 0, Total = 0;
    if (!ParseDecimal(ContentRange, Offset, Start) || Offset >= ContentRange.Len() || ContentRange[Offset++] != TEXT('-')
        || !ParseDecimal(ContentRange, Offset, End) || Offset >= ContentRange.Len() || ContentRange[Offset++] != TEXT('/')
        || !ParseDecimal(ContentRange, Offset, Total) || Offset != ContentRange.Len())
    {
        return false;
    }
    return Start == ResumeOffset && End >= Start && End < ExpectedSize && Total == ExpectedSize;
}
