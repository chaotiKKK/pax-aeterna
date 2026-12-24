#include "PaxUpdateSubsystem.h"
#include "PaxUiTheme.h"

#include "PaxUpdateArchive.h"
#include "Async/Async.h"
#include "Containers/StringConv.h"
#include "Containers/Ticker.h"
#include "GeneralProjectSettings.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "Serialization/Archive.h"

#if PLATFORM_ANDROID
#include "Android/AndroidJavaEnv.h"
#endif

#if PLATFORM_WINDOWS || PLATFORM_ANDROID
THIRD_PARTY_INCLUDES_START
#pragma push_macro("UI")
#undef UI
#define UI PaxOpenSSLUI
#include <openssl/evp.h>
#pragma pop_macro("UI")
THIRD_PARTY_INCLUDES_END
#endif

#define LOCTEXT_NAMESPACE "PaxUpdate"

namespace
{
    bool IsReleaseAssetResponse(const FString& Url, const FString& RequestedUrl)
    {
        // GitHub serves its binaries from a signed CDN redirect. The response is
        // still unusable until the exact size and GitHub digest both match.
        return Url.Equals(RequestedUrl, ESearchCase::CaseSensitive)
            || Url.StartsWith(TEXT("https://release-assets.githubusercontent.com/"), ESearchCase::CaseSensitive)
            || Url.StartsWith(TEXT("https://objects.githubusercontent.com/"), ESearchCase::CaseSensitive)
            || Url.StartsWith(TEXT("https://github-releases.githubusercontent.com/"), ESearchCase::CaseSensitive);
    }

    FHttpRequestPtr MakeGetRequest(const FString& Url)
    {
        FHttpRequestPtr Request = FHttpModule::Get().CreateRequest();
        Request->SetURL(Url);
        Request->SetVerb(TEXT("GET"));
        Request->SetHeader(TEXT("User-Agent"), TEXT("PaxAeterna"));
        Request->SetDelegateThreadPolicy(EHttpRequestDelegateThreadPolicy::CompleteOnGameThread);
        return Request;
    }

    void CancelRequest(FHttpRequestPtr& Slot)
    {
        if (FHttpRequestPtr Request = MoveTemp(Slot))
        {
            Request->OnProcessRequestComplete().Unbind();
            Request->OnRequestProgress64().Unbind();
            Request->CancelRequest();
        }
    }

#if PLATFORM_WINDOWS || PLATFORM_ANDROID
    bool VerifyPackageFile(const FString& Path, const FPaxUpdatePackage& Package)
    {
        TUniquePtr<FArchive> Reader(IFileManager::Get().CreateFileReader(*Path));
        EVP_MD_CTX* Context = EVP_MD_CTX_new();
        if (!Reader.IsValid() || !Context || Reader->TotalSize() != Package.Size
            || EVP_DigestInit_ex(Context, EVP_sha256(), nullptr) != 1)
        {
            EVP_MD_CTX_free(Context);
            return false;
        }
        TArray<uint8> Buffer;
        Buffer.SetNumUninitialized(1 << 20);
        int64 ReadTotal = 0;
        bool bOk = true;
        while (ReadTotal < Package.Size && !Reader->IsError())
        {
            const int32 Count = static_cast<int32>(FMath::Min<int64>(Buffer.Num(), Package.Size - ReadTotal));
            Reader->Serialize(Buffer.GetData(), Count);
            if (Count <= 0 || Reader->IsError()
                || EVP_DigestUpdate(Context, Buffer.GetData(), static_cast<size_t>(Count)) != 1)
            {
                bOk = false;
                break;
            }
            ReadTotal += Count;
        }
        bOk = bOk && ReadTotal == Package.Size && !Reader->IsError();
        unsigned char Digest[EVP_MAX_MD_SIZE]{};
        unsigned int Length = 0;
        if (bOk && EVP_DigestFinal_ex(Context, Digest, &Length) == 1)
        {
            bOk = BytesToHex(Digest, static_cast<int32>(Length)).Equals(Package.Sha256, ESearchCase::IgnoreCase);
        }
        else
        {
            bOk = false;
        }
        EVP_MD_CTX_free(Context);
        return bOk;
    }
#endif

#if PLATFORM_ANDROID
    FString AndroidInstallError(const FString& Code)
    {
        if (Code == TEXT("INVALID_ARCHIVE")) { return TEXT("Das Update ist kein gültiges Android-Paket."); }
        if (Code == TEXT("PACKAGE_MISMATCH")) { return TEXT("Das Update gehört zu einer anderen App."); }
        if (Code == TEXT("VERSION_MISMATCH")) { return TEXT("Das Update hat nicht die erwartete Buildnummer."); }
        if (Code == TEXT("SIGNATURE_MISMATCH")) { return TEXT("Die Signatur des Updates passt nicht zu dieser App."); }
        if (Code == TEXT("PERMISSION_REQUIRED")) { return TEXT("Erlaube Pax Aeterna in den Android-Einstellungen die Installation unbekannter Apps und versuche es dann erneut."); }
        if (Code == TEXT("NO_PROVIDER")) { return TEXT("Der sichere Dateizugriff für das Update fehlt."); }
        return TEXT("Der Android-Installer konnte nicht geöffnet werden.");
    }

    bool LaunchAndroidPackageInstaller(const FString& ApkPath, int32 ExpectedVersionCode, FString& OutError)
    {
#if USE_ANDROID_JNI
        JNIEnv* Env = AndroidJavaEnv::GetJavaEnv();
        if (!Env)
        {
            OutError = AndroidInstallError(TEXT(""));
            return false;
        }
        jclass Class = AndroidJavaEnv::FindJavaClass("com/chaotikkk/paxaeterna/PaxUpdateInstaller");
        if (!Class)
        {
            OutError = AndroidInstallError(TEXT(""));
            return false;
        }
        jmethodID Method = Env->GetStaticMethodID(Class, "verifyAndInstall",
            "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;J)Ljava/lang/String;");
        jobject Context = AndroidJavaEnv::GetGameActivityThis();
        jstring Path = Env->NewStringUTF(TCHAR_TO_UTF8(*ApkPath));
        const FString Authority = TEXT("com.chaotikkk.paxaeterna.paxupdate");
        jstring AuthorityString = Env->NewStringUTF(TCHAR_TO_UTF8(*Authority));
        jstring Result = nullptr;
        if (Method && Context && Path && AuthorityString)
        {
            Result = static_cast<jstring>(Env->CallStaticObjectMethod(Class, Method, Context, Path,
                AuthorityString, static_cast<jlong>(ExpectedVersionCode)));
        }
        if (Env->ExceptionCheck())
        {
            Env->ExceptionClear();
            Result = nullptr;
        }
        FString Code;
        if (Result)
        {
            const char* Utf8 = Env->GetStringUTFChars(Result, nullptr);
            if (Utf8) { Code = UTF8_TO_TCHAR(Utf8); Env->ReleaseStringUTFChars(Result, Utf8); }
            Env->DeleteLocalRef(Result);
        }
        if (Path) { Env->DeleteLocalRef(Path); }
        if (AuthorityString) { Env->DeleteLocalRef(AuthorityString); }
        if (Code == TEXT("OK")) { return true; }
        OutError = AndroidInstallError(Code);
        return false;
#else
        OutError = AndroidInstallError(TEXT(""));
        return false;
#endif
    }
#endif
}

class FPaxUpdateReleaseBuffer final : public FArchive
{
public:
    FPaxUpdateReleaseBuffer() { SetIsSaving(true); }

    void Serialize(void* Data, int64 Size) override
    {
        FScopeLock Guard(&Lock);
        if (Size < 0 || Size > PaxUpdate::MaxReleaseResponseBytes - Bytes.Num())
        {
            SetError();
            return;
        }
        if (Size > 0)
        {
            Bytes.Append(static_cast<const uint8*>(Data), static_cast<int32>(Size));
        }
    }

    FString Read()
    {
        FScopeLock Guard(&Lock);
        if (IsError() || Bytes.IsEmpty())
        {
            return {};
        }
        const FUTF8ToTCHAR Decoded(reinterpret_cast<const UTF8CHAR*>(Bytes.GetData()), Bytes.Num());
        return FString(Decoded.Length(), Decoded.Get());
    }

private:
    FCriticalSection Lock;
    TArray<uint8> Bytes;
};

class FPaxUpdateDownloadArchive final : public FArchive
{
public:
    FPaxUpdateDownloadArchive(const FString& InTemporaryPath, int64 InSize, int64 InResumeOffset)
        : TemporaryPath(InTemporaryPath), ExpectedSize(InSize), StartOffset(InResumeOffset), Written(InResumeOffset)
    {
        SetIsSaving(true);
        bOwnsTemporaryFile = IFileManager::Get().FileExists(*TemporaryPath);
#if PLATFORM_WINDOWS || PLATFORM_ANDROID
        Digest = EVP_MD_CTX_new();
        if (!Digest || EVP_DigestInit_ex(Digest, EVP_sha256(), nullptr) != 1) { return; }
        if (StartOffset > 0)
        {
            TUniquePtr<FArchive> Reader(IFileManager::Get().CreateFileReader(*TemporaryPath));
            if (!Reader.IsValid() || Reader->TotalSize() < StartOffset) { return; }
            TArray<uint8> Buffer;
            Buffer.SetNumUninitialized(1 << 20);
            int64 Hashed = 0;
            while (Hashed < StartOffset && !Reader->IsError())
            {
                const int32 Count = static_cast<int32>(FMath::Min<int64>(Buffer.Num(), StartOffset - Hashed));
                Reader->Serialize(Buffer.GetData(), Count);
                if (Count <= 0 || Reader->IsError()
                    || EVP_DigestUpdate(Digest, Buffer.GetData(), static_cast<size_t>(Count)) != 1) { return; }
                Hashed += Count;
            }
            if (Hashed != StartOffset || Reader->IsError()) { return; }
        }
        Writer.Reset(IFileManager::Get().CreateFileWriter(*TemporaryPath,
            StartOffset > 0 ? (FILEWRITE_Append | FILEWRITE_AllowRead) : FILEWRITE_NoReplaceExisting));
        bOwnsTemporaryFile = bOwnsTemporaryFile || Writer.IsValid();
#endif
    }

    ~FPaxUpdateDownloadArchive() override
    {
        bool bKeepPartial = false;
        {
            FScopeLock Guard(&Lock);
            Writer.Reset();
            bKeepPartial = bPreservePartial && bOwnsTemporaryFile && Written > 0 && Written < ExpectedSize;
        }
        if (bOwnsTemporaryFile && !bKeepPartial)
        {
            IFileManager::Get().Delete(*TemporaryPath, false, false, true);
        }
#if PLATFORM_WINDOWS || PLATFORM_ANDROID
        EVP_MD_CTX_free(Digest);
#endif
    }

    bool IsReady() const { return Writer.IsValid(); }
    int64 GetStartOffset() const { return StartOffset; }

    int64 GetWrittenBytes()
    {
        FScopeLock Guard(&Lock);
        return Written;
    }

    void PreservePartial()
    {
        FScopeLock Guard(&Lock);
        if (Writer.IsValid() && Written > 0 && Written < ExpectedSize)
        {
            bPreservePartial = true;
        }
    }

    void Serialize(void* Data, int64 Size) override
    {
        FScopeLock Guard(&Lock);
#if PLATFORM_WINDOWS || PLATFORM_ANDROID
        if (Writer && !IsError() && Size >= 0 && Size <= ExpectedSize - Written
            && EVP_DigestUpdate(Digest, Data, static_cast<size_t>(Size)) == 1)
        {
            Writer->Serialize(Data, Size);
            if (!Writer->IsError())
            {
                Written += Size;
                return;
            }
        }
#endif
        SetError();
    }

    bool VerifyAndPublish(const FString& ExpectedDigest, const FString& Destination)
    {
        FScopeLock Guard(&Lock);
#if PLATFORM_WINDOWS || PLATFORM_ANDROID
        uint8 Bytes[32]{};
        unsigned int Length = 0;
        const bool bVerified = Writer && !IsError() && Written == ExpectedSize
            && EVP_DigestFinal_ex(Digest, Bytes, &Length) == 1 && Length == UE_ARRAY_COUNT(Bytes)
            && BytesToHex(Bytes, Length).Equals(ExpectedDigest, ESearchCase::IgnoreCase);
        const bool bClosed = Writer && Writer->Close();
        Writer.Reset();
        if (bVerified && bClosed && IFileManager::Get().Move(*Destination, *TemporaryPath, true, false, false, true))
        {
            bOwnsTemporaryFile = false;
            return true;
        }
#endif
        return false;
    }

private:
    FCriticalSection Lock;
    FString TemporaryPath;
    int64 ExpectedSize;
    int64 StartOffset = 0;
    int64 Written = 0;
    bool bOwnsTemporaryFile = false;
    bool bPreservePartial = false;
    TUniquePtr<FArchive> Writer;
#if PLATFORM_WINDOWS || PLATFORM_ANDROID
    EVP_MD_CTX* Digest = nullptr;
#endif
};

struct UPaxUpdateSubsystem::FInstallJob
{
    FString ArchivePath;
    TArray<PaxUpdateArchive::FEntry> Entries;
    FString StagingRoot;
    FString Error;
    TAtomic<bool> bOk{false};
};

void UPaxUpdateSubsystem::CheckNow()
{
    if (CheckRequest || DownloadRequest || InstallFuture.IsValid()
        || State == EPaxUpdateState::Downloaded || State == EPaxUpdateState::Installing
        || State == EPaxUpdateState::Installed)
    {
        return;
    }
    Release = {};
    DownloadedPath.Reset();
    ReceivedBytes = 0;
    InstallError.Reset();
    FailedReason = FText::GetEmpty();
    const UGeneralProjectSettings* Settings = GetDefault<UGeneralProjectSettings>();
    if (!Settings || !FPaxUpdateVersion::TryParse(Settings->ProjectVersion, LocalVersion))
    {
        Fail(LOCTEXT("InvalidLocalVersion", "Diese Spielversion kann keine Updates vergleichen."));
        return;
    }
    LocalVersionText = Settings->ProjectVersion;
    if (!FHttpModule::Get().IsHttpEnabled())
    {
        Fail(LOCTEXT("NetworkUnavailable", "Die Updatesuche ist gerade nicht verfügbar."));
        return;
    }

    State = EPaxUpdateState::Checking;
    CheckBuffer = MakeShared<FPaxUpdateReleaseBuffer, ESPMode::ThreadSafe>();
    FHttpRequestPtr Request = MakeGetRequest(PaxUpdate::LatestReleaseUrl);
    Request->SetHeader(TEXT("Accept"), TEXT("application/vnd.github+json"));
    Request->SetTimeout(15.f);
    Request->SetActivityTimeout(10.f);
    CheckRequest = Request;
    Request->OnProcessRequestComplete().BindUObject(this, &UPaxUpdateSubsystem::FinishCheck);
    if (!Request->SetResponseBodyReceiveStream(CheckBuffer.ToSharedRef()) || !Request->ProcessRequest())
    {
        if (CheckRequest == Request)
        {
            CheckRequest.Reset();
            CheckBuffer.Reset();
            Fail(LOCTEXT("CheckFailure", "Updatesuche fehlgeschlagen. Bitte versuche es erneut."));
        }
    }
}

void UPaxUpdateSubsystem::FinishCheck(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnected)
{
    if (Request != CheckRequest)
    {
        return;
    }
    CheckRequest.Reset();
    const TSharedPtr<FPaxUpdateReleaseBuffer, ESPMode::ThreadSafe> Buffer = MoveTemp(CheckBuffer);
    const FString Payload = Buffer ? Buffer->Read() : FString();
    if (!bConnected || !Response || Response->GetResponseCode() != EHttpResponseCodes::Ok
        || !Response->GetEffectiveURL().Equals(PaxUpdate::LatestReleaseUrl, ESearchCase::CaseSensitive)
        || !Buffer || Payload.IsEmpty())
    {
        Fail(LOCTEXT("CheckUnavailable", "Die neueste Veröffentlichung konnte nicht geprüft werden. Bitte versuche es erneut."));
        return;
    }

    FPaxUpdateRelease Candidate;
    if (!PaxUpdate::TryParseLatestRelease(Payload, Candidate))
    {
        // A published release can omit one platform package (for example a
        // Windows-only hotfix). Such a release is valid metadata: when the
        // installed build is already at or above that version, it is current.
        // Only an incomplete package pair for a newer version stays an error.
        FString PublishedTag;
        FPaxUpdateVersion PublishedVersion;
        if (PaxUpdate::TryParsePublishedVersion(Payload, PublishedTag, PublishedVersion)
            && !PublishedVersion.IsNewerThan(LocalVersion))
        {
            State = EPaxUpdateState::Current;
            return;
        }
        Fail(LOCTEXT("CheckUnavailable", "Die neueste Veröffentlichung konnte nicht geprüft werden. Bitte versuche es erneut."));
        return;
    }

    if (Candidate.Version.IsNewerThan(LocalVersion))
    {
        Release = MoveTemp(Candidate);
        State = EPaxUpdateState::Available;
    }
    else
    {
        State = EPaxUpdateState::Current;
    }
}

void UPaxUpdateSubsystem::StartDownload()
{
    const FPaxUpdatePackage* Package = GetPlatformPackage();
    if (!Package || CheckRequest || DownloadRequest || InstallFuture.IsValid()
        || State == EPaxUpdateState::Downloaded || State == EPaxUpdateState::Installing
        || State == EPaxUpdateState::Installed)
    {
        return;
    }
    DownloadedPath.Reset();
    ReceivedBytes = 0;
    InstallError.Reset();
    FailedReason = FText::GetEmpty();
    const FString Folder = FPaths::ProjectPersistentDownloadDir() / TEXT("Updates");
    if (!IFileManager::Get().MakeDirectory(*Folder, true) || !FHttpModule::Get().IsHttpEnabled())
    {
        Fail(LOCTEXT("DownloadUnavailable", "Der Download konnte nicht gestartet werden."));
        return;
    }

    DownloadDestination = Folder / Package->Name;
    const FString PartialName = Package->Name + TEXT(".part");
    const FString PartialPath = Folder / PartialName;
    int64 ResumeOffset = 0;
#if PLATFORM_WINDOWS || PLATFORM_ANDROID
    // A package verified in an earlier session can be installed directly.
    if (IFileManager::Get().FileExists(*DownloadDestination))
    {
        if (VerifyPackageFile(DownloadDestination, *Package))
        {
            IFileManager::Get().Delete(*PartialPath, false, false, true);
            DownloadedPath = DownloadDestination;
            ReceivedBytes = static_cast<uint64>(Package->Size);
            State = EPaxUpdateState::Downloaded;
            return;
        }
        IFileManager::Get().Delete(*DownloadDestination, false, false, true);
    }
    TArray<FString> OldPartials;
    IFileManager::Get().FindFiles(OldPartials, *(Folder / TEXT("*.part")), true, false);
    for (const FString& OldPartial : OldPartials)
    {
        if (OldPartial != PartialName)
        {
            IFileManager::Get().Delete(*(Folder / OldPartial), false, false, true);
        }
    }
    int64 PartialSize = IFileManager::Get().FileSize(*PartialPath);
    if (PartialSize < 0) { PartialSize = 0; }
    const EPaxUpdatePartialPlan Plan = PaxUpdate::PlanDownloadResume(PartialSize, Package->Size, ResumeOffset);
    if (Plan == EPaxUpdatePartialPlan::VerifyComplete)
    {
        if (VerifyPackageFile(PartialPath, *Package)
            && IFileManager::Get().Move(*DownloadDestination, *PartialPath, true, false, false, true))
        {
            DownloadedPath = DownloadDestination;
            ReceivedBytes = static_cast<uint64>(Package->Size);
            State = EPaxUpdateState::Downloaded;
            return;
        }
        IFileManager::Get().Delete(*PartialPath, false, false, true);
        ResumeOffset = 0;
    }
    else if (Plan != EPaxUpdatePartialPlan::Resume)
    {
        if (IFileManager::Get().FileExists(*PartialPath))
        {
            IFileManager::Get().Delete(*PartialPath, false, false, true);
        }
        ResumeOffset = 0;
    }
#endif
    DownloadArchive = MakeShared<FPaxUpdateDownloadArchive, ESPMode::ThreadSafe>(PartialPath, Package->Size, ResumeOffset);
#if PLATFORM_WINDOWS || PLATFORM_ANDROID
    if (!DownloadArchive->IsReady() && ResumeOffset > 0)
    {
        DownloadArchive.Reset();
        IFileManager::Get().Delete(*PartialPath, false, false, true);
        ResumeOffset = 0;
        DownloadArchive = MakeShared<FPaxUpdateDownloadArchive, ESPMode::ThreadSafe>(PartialPath, Package->Size, 0);
    }
#endif
    State = EPaxUpdateState::Downloading;
    ReceivedBytes = static_cast<uint64>(ResumeOffset);
    FHttpRequestPtr Request = MakeGetRequest(Package->Url);
    if (ResumeOffset > 0)
    {
        Request->SetHeader(TEXT("Range"), PaxUpdate::MakeDownloadRangeHeader(ResumeOffset));
    }
    Request->SetActivityTimeout(45.f);
    Request->SetTimeout(3600.f);
    DownloadRequest = Request;
    Request->OnRequestProgress64().BindWeakLambda(this, [this, ResumeOffset](FHttpRequestPtr ProgressRequest, uint64, uint64 Received)
    {
        if (ProgressRequest == DownloadRequest)
        {
            const uint64 Expected = GetExpectedBytes();
            const uint64 Base = static_cast<uint64>(ResumeOffset);
            const uint64 Remaining = Expected > Base ? Expected - Base : 0;
            ReceivedBytes = FMath::Min(Base + FMath::Min(Received, Remaining), Expected);
        }
    });
    Request->OnProcessRequestComplete().BindUObject(this, &UPaxUpdateSubsystem::FinishDownload);
    if (!DownloadArchive->IsReady() || !Request->SetResponseBodyReceiveStream(DownloadArchive.ToSharedRef()) || !Request->ProcessRequest())
    {
        if (DownloadRequest == Request)
        {
            DownloadRequest.Reset();
            if (ResumeOffset > 0 && DownloadArchive) { DownloadArchive->PreservePartial(); }
            DownloadArchive.Reset();
            DownloadDestination.Reset();
            Fail(LOCTEXT("DownloadStartFailure", "Das Update konnte nicht geladen werden. Bitte versuche es erneut."));
        }
    }
}

void UPaxUpdateSubsystem::FinishDownload(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnected)
{
    if (Request != DownloadRequest)
    {
        return;
    }
    DownloadRequest.Reset();
    const TSharedPtr<FPaxUpdateDownloadArchive, ESPMode::ThreadSafe> Archive = MoveTemp(DownloadArchive);
    const FString Destination = MoveTemp(DownloadDestination);
    const FPaxUpdatePackage* Package = GetPlatformPackage();
    const int64 StartOffset = Archive ? Archive->GetStartOffset() : 0;
    const FString ContentRange = Response ? Response->GetHeader(TEXT("Content-Range")) : FString();
    const bool bAcceptedStatus = Package && Response
        && IsReleaseAssetResponse(Response->GetEffectiveURL(), Package->Url)
        && PaxUpdate::IsAcceptedDownloadResponse(Response->GetResponseCode(), StartOffset, Package->Size, ContentRange);
    const bool bDone = Package && bConnected && bAcceptedStatus && Archive
        && Archive->VerifyAndPublish(Package->Sha256, Destination);
    if (!bDone)
    {
        if (Package && Archive)
        {
            const int64 Written = Archive->GetWrittenBytes();
            const bool bPartialValid = Written > 0 && Written < Package->Size;
            const bool bKeepResume = bPartialValid && (bAcceptedStatus || (!Response && !bConnected)
                || (StartOffset > 0 && Written == StartOffset));
            if (bKeepResume)
            {
                Archive->PreservePartial();
            }
        }
        ReceivedBytes = 0;
        const bool bResumeRejected = Package && StartOffset > 0 && Response
            && !PaxUpdate::IsAcceptedDownloadResponse(Response->GetResponseCode(), StartOffset, Package->Size, ContentRange);
        Fail(bResumeRejected
            ? LOCTEXT("ResumeRejected", "Der Download konnte nicht fortgesetzt werden. Bitte versuche es erneut.")
            : LOCTEXT("DownloadVerificationFailure", "Der Download war unvollständig oder konnte nicht geprüft werden. Bitte versuche es erneut."));
        return;
    }
    DownloadedPath = Destination;
    ReceivedBytes = Package->Size;
    State = EPaxUpdateState::Downloaded;
}

void UPaxUpdateSubsystem::CancelDownload()
{
    if (State == EPaxUpdateState::Downloading)
    {
        CancelRequest(DownloadRequest);
        DownloadArchive.Reset();
        DownloadDestination.Reset();
        ReceivedBytes = 0;
        State = EPaxUpdateState::Available;
    }
}

void UPaxUpdateSubsystem::InstallDownloaded()
{
    if ((State != EPaxUpdateState::Downloaded && State != EPaxUpdateState::Failed)
        || DownloadedPath.IsEmpty() || !GetAvailableRelease() || InstallFuture.IsValid())
    {
        return;
    }
    InstallError.Reset();
    FailedReason = FText::GetEmpty();
#if PLATFORM_WINDOWS
    StartWindowsInstall();
#elif PLATFORM_ANDROID
    FString Error;
    State = EPaxUpdateState::Installing;
    if (!LaunchAndroidPackageInstaller(DownloadedPath, Release.Version.GetVersionCode(), Error))
    {
        InstallError = Error;
        Fail(FText::FromString(Error));
        return;
    }
    State = EPaxUpdateState::Installed;
#else
    Fail(LOCTEXT("InstallUnsupported", "Die Installation aus dem Spiel wird auf dieser Plattform nicht unterstützt."));
#endif
}

void UPaxUpdateSubsystem::StartWindowsInstall()
{
#if PLATFORM_WINDOWS
    const FString VersionRoot = FPaths::ProjectUserDir() / TEXT("UpdateVersions") / Release.Tag;
    const FString Launcher = VersionRoot / TEXT("PaxAeterna.exe");
    const FString Shipping = VersionRoot / TEXT("PaxAeterna/Binaries/Win64/PaxAeterna-Win64-Shipping.exe");
    PendingVersionRoot = VersionRoot;
    PendingExecutable = Launcher;
    if (IFileManager::Get().FileExists(*Launcher) && IFileManager::Get().FileExists(*Shipping))
    {
        LaunchWindowsExecutable();
        return;
    }

    TArray<PaxUpdateArchive::FEntry> Entries;
    FString Error;
    if (!PaxUpdateArchive::ReadEntries(DownloadedPath, Entries, Error)
        || (!Error.IsEmpty()) || !PaxUpdateArchive::HasWindowsReleaseLayout(Entries))
    {
        InstallError = Error.IsEmpty() ? TEXT("Das Update enthält nicht die erwarteten Programmdateien.") : Error;
        Fail(FText::FromString(InstallError));
        return;
    }
    PendingStagingRoot = VersionRoot + TEXT(".staging-") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
    IFileManager::Get().DeleteDirectory(*PendingStagingRoot, false, true);
    TSharedPtr<FInstallJob, ESPMode::ThreadSafe> Job = MakeShared<FInstallJob, ESPMode::ThreadSafe>();
    Job->ArchivePath = DownloadedPath;
    Job->Entries = MoveTemp(Entries);
    Job->StagingRoot = PendingStagingRoot;
    InstallJob = Job;
    InstallFuture = Async(EAsyncExecution::ThreadPool, [Job]()
    {
        FString ExtractError;
        const bool bExtracted = PaxUpdateArchive::ExtractTo(Job->ArchivePath, Job->Entries, Job->StagingRoot, ExtractError);
        Job->Error = ExtractError;
        Job->bOk = bExtracted;
        return bExtracted;
    });
    InstallTicker = FTSTicker::GetCoreTicker().AddTicker(
        FTickerDelegate::CreateWeakLambda(this, [this](float DeltaSeconds) { return TickInstall(DeltaSeconds); }));
    State = EPaxUpdateState::Installing;
#else
    Fail(LOCTEXT("InstallUnsupported", "Die Installation aus dem Spiel wird auf dieser Plattform nicht unterstützt."));
#endif
}

bool UPaxUpdateSubsystem::TickInstall(float)
{
#if PLATFORM_WINDOWS
    if (!InstallFuture.IsValid()) { return false; }
    if (!InstallFuture.IsReady()) { return true; }
    const bool bTaskFinished = InstallFuture.Get();
    InstallFuture = TFuture<bool>();
    InstallTicker.Reset();
    const TSharedPtr<FInstallJob, ESPMode::ThreadSafe> Job = MoveTemp(InstallJob);
    if (!bTaskFinished || !Job.IsValid() || !Job->bOk)
    {
        IFileManager::Get().DeleteDirectory(*PendingStagingRoot, false, true);
        InstallError = Job.IsValid() && !Job->Error.IsEmpty()
            ? Job->Error : TEXT("Das Update konnte nicht entpackt und geprüft werden.");
        Fail(FText::FromString(InstallError));
        return false;
    }

    IFileManager::Get().DeleteDirectory(*PendingVersionRoot, false, true);
    if (!IFileManager::Get().Move(*PendingVersionRoot, *PendingStagingRoot, true, false, false, true))
    {
        IFileManager::Get().DeleteDirectory(*PendingStagingRoot, false, true);
        InstallError = TEXT("Der neue Versionsordner konnte nicht angelegt werden.");
        Fail(FText::FromString(InstallError));
        return false;
    }
    const FString Shipping = PendingVersionRoot / TEXT("PaxAeterna/Binaries/Win64/PaxAeterna-Win64-Shipping.exe");
    if (!IFileManager::Get().FileExists(*PendingExecutable) || !IFileManager::Get().FileExists(*Shipping))
    {
        InstallError = TEXT("Die Installation ist unvollständig. Bitte versuche es erneut.");
        Fail(FText::FromString(InstallError));
        return false;
    }
    const FPaxUpdatePackage* Package = GetPlatformPackage();
    const FString Receipt = FString::Printf(TEXT("version=%s\npackage=%s\nsha256=%s\ninstalled_at=%s\n"),
        *Release.Tag, Package ? *Package->Name : TEXT(""), Package ? *Package->Sha256 : TEXT(""),
        *FDateTime::UtcNow().ToIso8601());
    FFileHelper::SaveStringToFile(Receipt, *(PendingVersionRoot / TEXT("pax-update-install.txt")));
    LaunchWindowsExecutable();
    return false;
#else
    return false;
#endif
}

void UPaxUpdateSubsystem::LaunchWindowsExecutable()
{
#if PLATFORM_WINDOWS
    if (!IFileManager::Get().FileExists(*PendingExecutable))
    {
        InstallError = TEXT("Die neue Programmdatei wurde nicht gefunden.");
        Fail(FText::FromString(InstallError));
        return;
    }
    const FString WorkingDirectory = FPaths::GetPath(PendingExecutable);
    uint32 ProcessId = 0;
    const FProcHandle Process = FPlatformProcess::CreateProc(*PendingExecutable, TEXT(""),
        true, false, false, &ProcessId, 0, *WorkingDirectory, nullptr, nullptr);
    if (!Process.IsValid())
    {
        InstallError = TEXT("Die neue Version konnte nicht gestartet werden. Bitte starte sie von Hand.");
        Fail(FText::FromString(InstallError));
        return;
    }
    State = EPaxUpdateState::Installed;
    FailedReason = FText::GetEmpty();
    FPlatformMisc::RequestExit(false);
#endif
}

void UPaxUpdateSubsystem::OpenReleasePage()
{
    const FString Url = Release.HtmlUrl.IsEmpty()
        ? FString(TEXT("https://github.com/chaotiKKK/pax-aeterna/releases/latest")) : Release.HtmlUrl;
    FPlatformProcess::LaunchURL(*Url, nullptr, nullptr);
}

void UPaxUpdateSubsystem::StopRequests()
{
    CancelRequest(CheckRequest);
    CancelRequest(DownloadRequest);
    CheckBuffer.Reset();
    DownloadArchive.Reset();
}

void UPaxUpdateSubsystem::Deinitialize()
{
    StopRequests();
    if (InstallTicker.IsValid())
    {
        FTSTicker::GetCoreTicker().RemoveTicker(InstallTicker);
        InstallTicker.Reset();
    }
    Super::Deinitialize();
}

void UPaxUpdateSubsystem::Fail(const FText& Reason)
{
    FailedReason = Reason;
    State = EPaxUpdateState::Failed;
}

const FPaxUpdateRelease* UPaxUpdateSubsystem::GetAvailableRelease() const
{
    return Release.Tag.IsEmpty() ? nullptr : &Release;
}

const FPaxUpdatePackage* UPaxUpdateSubsystem::GetPlatformPackage() const
{
    if (const FPaxUpdateRelease* Available = GetAvailableRelease())
    {
#if PLATFORM_WINDOWS
        return &Available->Windows;
#elif PLATFORM_ANDROID
        return &Available->Android;
#else
        (void)Available;
#endif
    }
    return nullptr;
}

uint64 UPaxUpdateSubsystem::GetExpectedBytes() const
{
    const FPaxUpdatePackage* Package = GetPlatformPackage();
    return Package ? static_cast<uint64>(Package->Size) : 0;
}

float UPaxUpdateSubsystem::GetProgress() const
{
    if (State == EPaxUpdateState::Downloaded || State == EPaxUpdateState::Installed) { return 1.f; }
    if (State != EPaxUpdateState::Downloading) { return 0.f; }
    const uint64 Expected = GetExpectedBytes();
    return Expected > 0 ? FMath::Clamp(static_cast<float>(ReceivedBytes) / static_cast<float>(Expected), 0.f, 1.f) : 0.f;
}

FString UPaxUpdateSubsystem::GetAvailableVersionText() const
{
    return Release.Tag.StartsWith(TEXT("v")) ? Release.Tag.RightChop(1) : Release.Tag;
}

FText UPaxUpdateSubsystem::GetStatusText() const
{
    switch (State)
    {
    case EPaxUpdateState::Idle:
        return FText::FromString(FPaxLocalization::Translate(TEXT("Nach Updates suchen")));
    case EPaxUpdateState::Checking:
        return FText::FromString(FPaxLocalization::Translate(TEXT("Suche nach Updates …")));
    case EPaxUpdateState::Current:
        return FText::FromString(FPaxLocalization::Format(TEXT("Version %s ist aktuell."), *LocalVersionText));
    case EPaxUpdateState::Available:
        return FText::FromString(FPaxLocalization::Format(TEXT("Version %s ist verfügbar."), *GetAvailableVersionText()));
    case EPaxUpdateState::Downloading:
        return FText::FromString(FPaxLocalization::Format(TEXT("Update wird geladen … %d %%"),
            FMath::RoundToInt(GetProgress() * 100.f)));
    case EPaxUpdateState::Downloaded:
        return FText::FromString(FPaxLocalization::Format(TEXT("Update %s ist geprüft und bereit zur Installation."),
            *GetAvailableVersionText()));
    case EPaxUpdateState::Installing:
#if PLATFORM_ANDROID
        return FText::FromString(FPaxLocalization::Translate(TEXT("Update wird geprüft und an Android übergeben …")));
#else
        return FText::FromString(FPaxLocalization::Translate(TEXT("Update wird entpackt und geprüft …")));
#endif
    case EPaxUpdateState::Installed:
#if PLATFORM_ANDROID
        return FText::FromString(FPaxLocalization::Translate(TEXT("Android-Installer geöffnet. Bestätige die Installation im Systemdialog.")));
#else
        return FText::FromString(FPaxLocalization::Translate(TEXT("Neue Version startet …")));
#endif
    case EPaxUpdateState::Failed:
        return FailedReason;
    default:
        return FText::GetEmpty();
    }
}

#undef LOCTEXT_NAMESPACE
