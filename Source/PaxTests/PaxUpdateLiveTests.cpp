#include "Misc/AutomationTest.h"

#include "GeneralProjectSettings.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "HttpManager.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "PaxUpdateRelease.h"
#include "PaxUpdateSubsystem.h"
#include "Serialization/Archive.h"
#include "UObject/StrongObjectPtr.h"

#if PLATFORM_WINDOWS
THIRD_PARTY_INCLUDES_START
#pragma push_macro("UI")
#undef UI
#define UI PaxOpenSSLUI
#include <openssl/evp.h>
#pragma pop_macro("UI")
THIRD_PARTY_INCLUDES_END
#endif

#if PLATFORM_WINDOWS
namespace
{
    const TCHAR* LiveWindowsName = TEXT("PaxAeterna-1.0.10-Windows.zip");
    const TCHAR* LiveAndroidName = TEXT("PaxAeterna-1.0.10-Android.apk");
    const TCHAR* LiveWindowsUrl = TEXT("https://github.com/chaotiKKK/pax-aeterna/releases/download/v1.0.10/PaxAeterna-1.0.10-Windows.zip");
    const TCHAR* LiveAndroidUrl = TEXT("https://github.com/chaotiKKK/pax-aeterna/releases/download/v1.0.10/PaxAeterna-1.0.10-Android.apk");
    const TCHAR* LiveWindowsSha = TEXT("f8d771662aacd1fd17b24c0bd8f00957c5f7bc16cb69b39552d75bdf6aeea585");
    const TCHAR* LiveAndroidSha = TEXT("20fced4a0eee04f64a391ab60c564870ed2ccbc1983c3735e40424d5cb460865");
    constexpr int64 LiveWindowsSize = 681442294;
    constexpr int64 LiveAndroidSize = 464581638;

    FString HexBytes(const unsigned char* Bytes, int32 Length)
    {
        static const TCHAR* Digits = TEXT("0123456789abcdef");
        FString Result;
        Result.Reserve(Length * 2);
        for (int32 Index = 0; Index < Length; ++Index)
        {
            Result.AppendChar(Digits[Bytes[Index] >> 4]);
            Result.AppendChar(Digits[Bytes[Index] & 0x0f]);
        }
        return Result;
    }

    bool HashFile(const FString& Path, FString& OutSha256, int64& OutSize)
    {
        OutSha256.Reset();
        OutSize = 0;
        TUniquePtr<FArchive> Reader(IFileManager::Get().CreateFileReader(*Path));
        EVP_MD_CTX* Context = EVP_MD_CTX_new();
        if (!Reader.IsValid() || !Context || EVP_DigestInit_ex(Context, EVP_sha256(), nullptr) != 1)
        {
            EVP_MD_CTX_free(Context);
            return false;
        }
        TArray<uint8> Chunk;
        Chunk.SetNumUninitialized(1 << 20);
        bool bOk = true;
        const int64 TotalSize = Reader->TotalSize();
        while (OutSize < TotalSize && !Reader->IsError())
        {
            const int32 Read = static_cast<int32>(FMath::Min<int64>(Chunk.Num(), TotalSize - OutSize));
            Reader->Serialize(Chunk.GetData(), Read);
            if (Read <= 0 || Reader->IsError()
                || EVP_DigestUpdate(Context, Chunk.GetData(), static_cast<size_t>(Read)) != 1)
            {
                bOk = false;
                break;
            }
            OutSize += Read;
        }
        bOk = bOk && !Reader->IsError();
        unsigned char Digest[EVP_MAX_MD_SIZE]{};
        unsigned int DigestLength = 0;
        if (bOk && EVP_DigestFinal_ex(Context, Digest, &DigestLength) == 1)
        {
            OutSha256 = HexBytes(Digest, static_cast<int32>(DigestLength));
        }
        else
        {
            bOk = false;
        }
        EVP_MD_CTX_free(Context);
        return bOk && !OutSha256.IsEmpty();
    }

    bool TickUntil(TFunctionRef<bool()> Done, double TimeoutSeconds)
    {
        const double Deadline = FPlatformTime::Seconds() + TimeoutSeconds;
        while (FPlatformTime::Seconds() < Deadline)
        {
            FHttpModule::Get().GetHttpManager().Tick(0.05f);
            if (Done())
            {
                return true;
            }
            FPlatformProcess::Sleep(0.02f);
        }
        FHttpModule::Get().GetHttpManager().Tick(0.05f);
        return Done();
    }

    bool IsAllowedAssetUrl(const FString& Url, const FString& RequestedUrl)
    {
        return Url.Equals(RequestedUrl, ESearchCase::CaseSensitive)
            || Url.StartsWith(TEXT("https://release-assets.githubusercontent.com/"), ESearchCase::CaseSensitive)
            || Url.StartsWith(TEXT("https://objects.githubusercontent.com/"), ESearchCase::CaseSensitive)
            || Url.StartsWith(TEXT("https://github-releases.githubusercontent.com/"), ESearchCase::CaseSensitive);
    }

    class FLiveDownloadArchive final : public FArchive
    {
    public:
        explicit FLiveDownloadArchive(const FString& InPath)
            : Path(InPath)
        {
            SetIsSaving(true);
            Digest = EVP_MD_CTX_new();
            if (Digest && EVP_DigestInit_ex(Digest, EVP_sha256(), nullptr) == 1)
            {
                Writer.Reset(IFileManager::Get().CreateFileWriter(*Path, FILEWRITE_NoReplaceExisting));
            }
        }

        ~FLiveDownloadArchive() override
        {
            Writer.Reset();
            IFileManager::Get().Delete(*Path, false, false, true);
            EVP_MD_CTX_free(Digest);
        }

        bool IsReady() const { return Writer.IsValid(); }

        void Serialize(void* Data, int64 Size) override
        {
            if (Writer.IsValid() && !IsError() && Size >= 0 && Size <= MaxBytes - Written
                && EVP_DigestUpdate(Digest, Data, static_cast<size_t>(Size)) == 1)
            {
                Writer->Serialize(Data, Size);
                if (!Writer->IsError())
                {
                    Written += Size;
                    return;
                }
            }
            SetError();
        }

        bool Finish(FString& OutSha256, int64& OutSize)
        {
            OutSha256.Reset();
            OutSize = Written;
            unsigned char DigestBytes[EVP_MAX_MD_SIZE]{};
            unsigned int DigestLength = 0;
            const bool bOk = Writer.IsValid() && !IsError() && Digest
                && EVP_DigestFinal_ex(Digest, DigestBytes, &DigestLength) == 1 && Writer->Close();
            if (bOk)
            {
                OutSha256 = HexBytes(DigestBytes, static_cast<int32>(DigestLength));
            }
            return bOk && !OutSha256.IsEmpty();
        }

    private:
        static constexpr int64 MaxBytes = 2ll * 1024 * 1024 * 1024;
        FString Path;
        TUniquePtr<FArchive> Writer;
        EVP_MD_CTX* Digest = nullptr;
        int64 Written = 0;
    };

    bool DownloadPublicAsset(const FPaxUpdatePackage& Package, FString& OutSha256, FString& OutError)
    {
        const FString Folder = FPaths::ProjectPersistentDownloadDir() / TEXT("UpdateLiveProof");
        if (!IFileManager::Get().MakeDirectory(*Folder, true))
        {
            OutError = TEXT("Could not create the live proof download folder.");
            return false;
        }
        const FString Path = Folder / (Package.Name + TEXT(".") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".part"));
        TSharedPtr<FLiveDownloadArchive, ESPMode::ThreadSafe> Archive = MakeShared<FLiveDownloadArchive, ESPMode::ThreadSafe>(Path);
        FHttpRequestPtr Request = FHttpModule::Get().CreateRequest();
        Request->SetURL(Package.Url);
        Request->SetVerb(TEXT("GET"));
        Request->SetHeader(TEXT("User-Agent"), TEXT("PaxAeterna"));
        Request->SetDelegateThreadPolicy(EHttpRequestDelegateThreadPolicy::CompleteOnGameThread);
        Request->SetTimeout(3600.f);
        Request->SetActivityTimeout(45.f);
        TSharedPtr<IHttpResponse, ESPMode::ThreadSafe> Response;
        bool bDone = false;
        Request->OnProcessRequestComplete().BindLambda(
            [&Response, &bDone](FHttpRequestPtr, FHttpResponsePtr InResponse, bool)
            {
                Response = InResponse;
                bDone = true;
            });
        if (!Archive->IsReady() || !Request->SetResponseBodyReceiveStream(Archive.ToSharedRef()) || !Request->ProcessRequest())
        {
            OutError = TEXT("Could not start the live proof download.");
            return false;
        }
        if (!TickUntil([&bDone]() { return bDone; }, 600.0))
        {
            Request->CancelRequest();
            OutError = TEXT("The live proof download timed out.");
            return false;
        }
        if (!Response || Response->GetResponseCode() != 200 || !IsAllowedAssetUrl(Response->GetEffectiveURL(), Package.Url))
        {
            OutError = FString::Printf(TEXT("The live proof download response was not an allowed GitHub asset response (HTTP %d, URL %s)."),
                Response ? Response->GetResponseCode() : 0, Response ? *Response->GetEffectiveURL() : TEXT("<none>"));
            return false;
        }
        int64 Size = 0;
        if (!Archive->Finish(OutSha256, Size) || Size != Package.Size)
        {
            OutError = FString::Printf(TEXT("The live proof download size was %lld instead of %lld."), Size, Package.Size);
            return false;
        }
        if (!OutSha256.Equals(Package.Sha256, ESearchCase::IgnoreCase))
        {
            OutError = FString::Printf(TEXT("The live proof digest %s did not match %s."), *OutSha256, *Package.Sha256);
            return false;
        }
        return true;
    }
}
#endif

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxUpdateLiveReleaseTest, "Pax.Update.LivePublishedRelease",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxUpdateLiveReleaseTest::RunTest(const FString&)
{
#if PLATFORM_WINDOWS
    if (!FPlatformMisc::GetEnvironmentVariable(TEXT("PAX_LIVE_UPDATE_TEST")).Equals(TEXT("1")))
    {
        AddInfo(TEXT("Skipped live network update proof. Set PAX_LIVE_UPDATE_TEST=1 to run it against GitHub."));
        return true;
    }

    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxUpdateSubsystem> Update(NewObject<UPaxUpdateSubsystem>(Instance.Get()));
    if (!TestNotNull(TEXT("The game's update subsystem can be created"), Update.Get()))
    {
        return false;
    }

    // Prove the deployed 1.0.9 update path: an installed 1.0.9 is offered 1.0.10.
    UGeneralProjectSettings* Settings = GetMutableDefault<UGeneralProjectSettings>();
    if (!TestNotNull(TEXT("Project settings expose the local version"), Settings))
    {
        return false;
    }
    const FString PreviousVersion = Settings->ProjectVersion;
    ON_SCOPE_EXIT
    {
        Settings->ProjectVersion = PreviousVersion;
    };
    Settings->ProjectVersion = TEXT("1.0.9");

    Update->CheckNow();
    if (!TestTrue(TEXT("The installed 1.0.9 update check finishes against the public GitHub API"),
        TickUntil([&Update]() { return !Update->IsBusy(); }, 45.0)))
    {
        return false;
    }
    TestEqual(TEXT("An installed 1.0.9 is offered the published 1.0.10 update"),
        static_cast<int32>(Update->GetState()), static_cast<int32>(EPaxUpdateState::Available));
    const FPaxUpdateRelease* Release = Update->GetAvailableRelease();
    if (!TestNotNull(TEXT("The published release is exposed to the update UI"), Release))
    {
        return false;
    }
    TestEqual(TEXT("Latest published tag"), Release->Tag, FString(TEXT("v1.0.10")));
    TestEqual(TEXT("Displayed update version"), Update->GetAvailableVersionText(), FString(TEXT("1.0.10")));
    TestTrue(TEXT("Status text announces 1.0.10"), Update->GetStatusText().ToString().Contains(TEXT("1.0.10")));

    TestEqual(TEXT("Windows package name"), Release->Windows.Name, FString(LiveWindowsName));
    TestEqual(TEXT("Windows package URL"), Release->Windows.Url, FString(LiveWindowsUrl));
    TestEqual(TEXT("Windows package size"), Release->Windows.Size, LiveWindowsSize);
    TestEqual(TEXT("Windows package SHA-256"), Release->Windows.Sha256, FString(LiveWindowsSha));
    TestEqual(TEXT("Android package name"), Release->Android.Name, FString(LiveAndroidName));
    TestEqual(TEXT("Android package URL"), Release->Android.Url, FString(LiveAndroidUrl));
    TestEqual(TEXT("Android package size"), Release->Android.Size, LiveAndroidSize);
    TestEqual(TEXT("Android package SHA-256"), Release->Android.Sha256, FString(LiveAndroidSha));
    TestEqual(TEXT("Android version code matches the release"),         Release->Version.GetVersionCode(), 1000010);
    TestTrue(TEXT("This Windows build chooses the Windows asset"),
        Update->GetPlatformPackage() == &Release->Windows);

    if (Update->GetState() != EPaxUpdateState::Available || Update->GetPlatformPackage() != &Release->Windows)
    {
        return false;
    }

    // Real in-game download with the game's own size and SHA-256 verification.
    Update->StartDownload();
    const bool bFinished = TickUntil([&Update]() { return !Update->IsBusy(); }, 900.0);
    if (!bFinished)
    {
        Update->CancelDownload();
    }
    TestTrue(TEXT("The in-game Windows download finishes"), bFinished);
    TestEqual(TEXT("The in-game Windows download passes the game's digest verification"),
        static_cast<int32>(Update->GetState()), static_cast<int32>(EPaxUpdateState::Downloaded));
    if (Update->GetState() != EPaxUpdateState::Downloaded)
    {
        AddError(Update->GetStatusText().ToString());
        return false;
    }
    const FString Downloaded = Update->GetDownloadedPath();
    TestTrue(TEXT("The verified Windows package is saved under the expected file name"),
        IFileManager::Get().FileExists(*Downloaded) && Downloaded.EndsWith(LiveWindowsName));
    TestEqual(TEXT("The game reports the downloaded byte count"), Update->GetReceivedBytes(), static_cast<uint64>(LiveWindowsSize));
    FString LocalSha;
    int64 LocalSize = 0;
    TestTrue(TEXT("The downloaded Windows file can be read for an independent digest"), HashFile(Downloaded, LocalSha, LocalSize));
    TestEqual(TEXT("Downloaded Windows file size matches the build"), LocalSize, LiveWindowsSize);
    TestEqual(TEXT("Downloaded Windows file SHA-256 matches the build"), LocalSha, FString(LiveWindowsSha));

    // Verify the published Android asset bytes and digest from the same release feed.
    FString AndroidSha;
    FString AndroidError;
    const bool bAndroid = DownloadPublicAsset(Release->Android, AndroidSha, AndroidError);
    if (!bAndroid)
    {
        AddError(AndroidError);
    }
    TestTrue(TEXT("The published Android package downloads with a matching size and SHA-256"), bAndroid);
    TestEqual(TEXT("Downloaded Android SHA-256 matches the build"), AndroidSha, FString(LiveAndroidSha));
    return bAndroid;
#else
    AddInfo(TEXT("The live public release proof runs on the Windows editor target."));
    return true;
#endif
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxUpdateLiveResumeTest, "Pax.Update.LiveResumeDownload",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxUpdateLiveResumeTest::RunTest(const FString&)
{
#if PLATFORM_WINDOWS
    if (!FPlatformMisc::GetEnvironmentVariable(TEXT("PAX_LIVE_UPDATE_TEST")).Equals(TEXT("1")))
    {
        AddInfo(TEXT("Skipped live resume proof. Set PAX_LIVE_UPDATE_TEST=1 to run it against GitHub."));
        return true;
    }
    const FString Folder = FPaths::ProjectPersistentDownloadDir() / TEXT("Updates");
    const FString Destination = Folder / LiveWindowsName;
    const FString Partial = Destination + TEXT(".part");
    if (!TestTrue(TEXT("The update folder can be created"), IFileManager::Get().MakeDirectory(*Folder, true)))
    {
        return false;
    }
    IFileManager::Get().Delete(*Destination, false, true, true);
    IFileManager::Get().Delete(*Partial, false, true, true);
    ON_SCOPE_EXIT
    {
        IFileManager::Get().Delete(*Destination, false, true, true);
        IFileManager::Get().Delete(*Partial, false, true, true);
    };

    // Fetch a real prefix with Range and seed it as the partial download.
    constexpr int64 PrefixBytes = 65536;
    FHttpRequestPtr RangeRequest = FHttpModule::Get().CreateRequest();
    RangeRequest->SetURL(LiveWindowsUrl);
    RangeRequest->SetVerb(TEXT("GET"));
    RangeRequest->SetHeader(TEXT("User-Agent"), TEXT("PaxAeterna"));
    RangeRequest->SetHeader(TEXT("Range"), FString::Printf(TEXT("bytes=0-%lld"), PrefixBytes - 1));
    RangeRequest->SetDelegateThreadPolicy(EHttpRequestDelegateThreadPolicy::CompleteOnGameThread);
    RangeRequest->SetTimeout(60.f);
    RangeRequest->SetActivityTimeout(30.f);
    TSharedPtr<IHttpResponse, ESPMode::ThreadSafe> RangeResponse;
    bool bRangeDone = false;
    RangeRequest->OnProcessRequestComplete().BindLambda(
        [&RangeResponse, &bRangeDone](FHttpRequestPtr, FHttpResponsePtr InResponse, bool)
        {
            RangeResponse = InResponse;
            bRangeDone = true;
        });
    if (!TestTrue(TEXT("The Range seed request starts"), RangeRequest->ProcessRequest())
        || !TestTrue(TEXT("The Range seed request finishes"), TickUntil([&bRangeDone]() { return bRangeDone; }, 60.0)))
    {
        return false;
    }
    const FString ContentRange = RangeResponse ? RangeResponse->GetHeader(TEXT("Content-Range")) : FString();
    const FString ExpectedRange = FString::Printf(TEXT("bytes 0-%lld/%lld"), PrefixBytes - 1, LiveWindowsSize);
    if (!TestTrue(TEXT("GitHub answers a Range request with 206 and the exact prefix"),
        RangeResponse && RangeResponse->GetResponseCode() == 206
        && RangeResponse->GetContent().Num() == PrefixBytes
        && ContentRange.Equals(ExpectedRange, ESearchCase::IgnoreCase)))
    {
        AddError(FString::Printf(TEXT("Range seed response: HTTP %d, Content-Range '%s', bytes %d"),
            RangeResponse ? RangeResponse->GetResponseCode() : 0, *ContentRange,
            RangeResponse ? RangeResponse->GetContent().Num() : 0));
        return false;
    }
    if (!TestTrue(TEXT("The Range prefix is saved as the partial download"),
        FFileHelper::SaveArrayToFile(RangeResponse->GetContent(), *Partial)))
    {
        return false;
    }

    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxUpdateSubsystem> Update(NewObject<UPaxUpdateSubsystem>(Instance.Get()));
    if (!TestNotNull(TEXT("The game's update subsystem can be created"), Update.Get()))
    {
        return false;
    }
    UGeneralProjectSettings* Settings = GetMutableDefault<UGeneralProjectSettings>();
    if (!TestNotNull(TEXT("Project settings expose the local version"), Settings))
    {
        return false;
    }
    const FString PreviousVersion = Settings->ProjectVersion;
    ON_SCOPE_EXIT
    {
        Settings->ProjectVersion = PreviousVersion;
    };
    Settings->ProjectVersion = TEXT("1.0.9");

    Update->CheckNow();
    if (!TestTrue(TEXT("The update check finishes"), TickUntil([&Update]() { return !Update->IsBusy(); }, 45.0)))
    {
        return false;
    }
    if (!TestEqual(TEXT("The installed 1.0.8 is offered the published 1.0.9 update"),
        static_cast<int32>(Update->GetState()), static_cast<int32>(EPaxUpdateState::Available)))
    {
        return false;
    }

    Update->StartDownload();
    TestEqual(TEXT("The seeded prefix is kept as the starting offset"),
        Update->GetReceivedBytes(), static_cast<uint64>(PrefixBytes));
    const bool bFinished = TickUntil([&Update]() { return !Update->IsBusy(); }, 900.0);
    if (!bFinished) { Update->CancelDownload(); }
    TestTrue(TEXT("The resumed in-game download finishes"), bFinished);
    if (!TestEqual(TEXT("The resumed download passes the game's digest verification"),
        static_cast<int32>(Update->GetState()), static_cast<int32>(EPaxUpdateState::Downloaded)))
    {
        AddError(Update->GetStatusText().ToString());
        return false;
    }
    const FString Downloaded = Update->GetDownloadedPath();
    FString LocalSha;
    int64 LocalSize = 0;
    TestTrue(TEXT("The resumed package is saved under the expected file name"),
        IFileManager::Get().FileExists(*Downloaded) && Downloaded.EndsWith(LiveWindowsName));
    TestTrue(TEXT("The resumed package can be read for an independent digest"), HashFile(Downloaded, LocalSha, LocalSize));
    TestEqual(TEXT("The resumed package size matches the build"), LocalSize, LiveWindowsSize);
    TestEqual(TEXT("The resumed package SHA-256 matches the build"), LocalSha, FString(LiveWindowsSha));
    return LocalSha.Equals(LiveWindowsSha, ESearchCase::IgnoreCase) && LocalSize == LiveWindowsSize;
#else
    AddInfo(TEXT("The live resume proof runs on the Windows editor target."));
    return true;
#endif
}
