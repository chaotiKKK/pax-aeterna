#pragma once

#include "PaxUpdateRelease.h"
#include "Async/Future.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "PaxUpdateSubsystem.generated.h"

class IHttpRequest;
class IHttpResponse;
class FPaxUpdateReleaseBuffer;
class FPaxUpdateDownloadArchive;
struct FPaxInstallJobMarker;

enum class EPaxUpdateState : uint8
{
    Idle,
    Checking,
    Current,
    Available,
    Downloading,
    Downloaded,
    Installing,
    Installed,
    Failed,
};

UCLASS()
class PAXGAME_API UPaxUpdateSubsystem : public UGameInstanceSubsystem
{
    GENERATED_BODY()

public:
    /** Ask GitHub for the latest complete Windows and Android release pair. */
    void CheckNow();
    /** Download the package for this platform into the user data folder. */
    void StartDownload();
    /** Cancel a running download and keep the offered release. */
    void CancelDownload();
    /** Install the verified package. Windows starts the new copy; Android opens the system installer. */
    void InstallDownloaded();
    /** Open the release page in the platform browser as a fallback. */
    void OpenReleasePage();
    virtual void Deinitialize() override;

    EPaxUpdateState GetState() const { return State; }
    bool IsBusy() const { return State == EPaxUpdateState::Checking || State == EPaxUpdateState::Downloading || State == EPaxUpdateState::Installing; }
    bool HasAvailableRelease() const { return GetAvailableRelease() != nullptr; }
    bool HasVerifiedDownload() const { return !DownloadedPath.IsEmpty(); }
    const FPaxUpdateRelease* GetAvailableRelease() const;
    const FPaxUpdatePackage* GetPlatformPackage() const;
    const FString& GetDownloadedPath() const { return DownloadedPath; }
    const FString& GetInstallError() const { return InstallError; }
    uint64 GetReceivedBytes() const { return ReceivedBytes; }
    uint64 GetExpectedBytes() const;
    float GetProgress() const;
    FText GetStatusText() const;
    FString GetLocalVersionText() const { return LocalVersionText; }
    FString GetAvailableVersionText() const;

private:
    void FinishCheck(TSharedPtr<IHttpRequest, ESPMode::ThreadSafe> Request,
        TSharedPtr<IHttpResponse, ESPMode::ThreadSafe> Response, bool bConnected);
    void FinishDownload(TSharedPtr<IHttpRequest, ESPMode::ThreadSafe> Request,
        TSharedPtr<IHttpResponse, ESPMode::ThreadSafe> Response, bool bConnected);
    bool TickInstall(float DeltaSeconds);
    void StartWindowsInstall();
    void LaunchWindowsExecutable();
    void StopRequests();
    void Fail(const FText& Reason);

    EPaxUpdateState State = EPaxUpdateState::Idle;
    FPaxUpdateVersion LocalVersion;
    FString LocalVersionText;
    FPaxUpdateRelease Release;
    FString DownloadedPath;
    FString DownloadDestination;
    uint64 ReceivedBytes = 0;
    FText FailedReason;
    TSharedPtr<IHttpRequest, ESPMode::ThreadSafe> CheckRequest;
    TSharedPtr<IHttpRequest, ESPMode::ThreadSafe> DownloadRequest;
    TSharedPtr<FPaxUpdateReleaseBuffer, ESPMode::ThreadSafe> CheckBuffer;
    TSharedPtr<FPaxUpdateDownloadArchive, ESPMode::ThreadSafe> DownloadArchive;

    // Windows install runs on a worker; the game thread only publishes the result.
    TFuture<bool> InstallFuture;
    struct FInstallJob;
    TSharedPtr<FInstallJob, ESPMode::ThreadSafe> InstallJob;
    FTSTicker::FDelegateHandle InstallTicker;
    FString PendingVersionRoot;
    FString PendingExecutable;
    FString PendingStagingRoot;
    FString InstallError;
};
