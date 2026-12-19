#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "FPaxCampaign.h"
#include "PaxCampaignSubsystem.generated.h"

DECLARE_MULTICAST_DELEGATE(FPaxCampaignNotification);

struct FPaxCampaignSaveSlotInfo
{
	int32 Slot = 0;
	bool bExists = false;
	bool bValid = false;
	FString Title;
	FString Detail;
	FDateTime Timestamp;
};

/** The authoritative campaign facade. UI, camera and save files never own a second simulation. */
UCLASS()
class PAXGAME_API UPaxCampaignSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	bool HasActiveGame() const { return Campaign.GetState().bActive; }
	const FPaxCampaign* GetCampaign() const { return &Campaign; }
	int32 GetPlayerEmpireId() const { return PlayerEmpireId; }
	FString GetLastError() const { return LastError; }
	bool NewCampaign(const FPaxCampaignSetup& Setup);
	bool SubmitCommand(const FPaxCampaignCommand& Command);
	/** Manual slots remain 1..5. The newest automatic save is slot 6, followed by the two previous copies 7 and 8. */
	static constexpr int32 AutosaveSlot = 6;
	static constexpr int32 AutosaveSlotCount = 3;
	static constexpr int32 LastAutosaveSlot = AutosaveSlot + AutosaveSlotCount - 1;
	static constexpr double AutosaveIntervalSeconds = 180.0;
	bool SaveSlot(int32 Slot);
	/** Writes the newest automatic save and rotates the two previous ones. */
	bool SaveAutosave();
	/** Automatic save used when the game is closed. */
	bool SaveBeforeExit();
	bool LoadSlot(int32 Slot, bool bUpgradeForPlay = false);
	bool ExportSlot(int32 Slot, const FString& DestinationPath);
	bool ImportSlot(const FString& SourcePath, int32 Slot);
	FString GetDefaultExportPath(int32 Slot) const;
	TArray<FPaxCampaignSaveSlotInfo> GetSaveSlots() const;
	/** Deterministic autosave clock used by tests; the normal ticker feeds the same counter. */
	void AdvanceAutosaveForTesting(double RealSeconds) { AccumulateAutosave(RealSeconds); }
	/** Applies the presentation-level AI behavior (0 defensive, 1 balanced, 2 aggressive). */
	void SetAiAggression(int32 Value);
	int32 GetAiAggression() const { return AiAggression; }

	EPaxCampaignOutcome GetOutcome() const { return CampaignOutcome; }
	bool HasEnded() const { return CampaignOutcome != EPaxCampaignOutcome::Ongoing; }
	bool IsPaused() const { return HasEnded() || bAuxiliaryModeActive || bUserPaused || bMenuPaused || bEventPaused || bRemotePaused; }
	FString GetPauseReason() const;
	void SetUserPaused(bool bPaused);
	void SetMenuPaused(bool bPaused);
	void SetAuxiliaryModeActive(bool bActive) { bAuxiliaryModeActive=bActive; }
	void AcknowledgeEventPause();
	int32 GetSpeed() const { return Speed; }
	void SetSpeed(int32 NewSpeed);
	/** Presentation-only orbital time-lapse: 1x, 30x or 120x. Never touches simulation or saves. */
	int32 GetPresentationOrbitScale() const { return PresentationOrbitScale; }
	void SetPresentationOrbitScale(int32 NewScale);
	FString GetTimeText() const;
	bool GetAutoPause(int32 EventKind) const;
	void SetAutoPause(int32 EventKind, bool bEnabled);

	bool HostCampaign(const FPaxCampaignSetup& Setup);
	bool JoinCampaign(const FString& Address);
	FString GetNetworkStatus() const { return NetworkStatus; }
	bool IsNetworkClient() const;
	bool IsNetworkSynchronized() const { return !bConnectionLost && (!IsNetworkClient() || bNetworkClientSynchronized); }
	bool IsCommandPending() const { return bCommandPending; }

	FPaxCampaignNotification OnCampaignChanged;
	FPaxCampaignNotification OnCampaignReplaced;
	FPaxCampaignNotification OnClockChanged;

	/** Engine/network adapters. The caller must derive EmpireId from the owned connection. */
	FPaxCampaignResult ApplyAuthorityCommand(const FPaxCampaignCommand& Command, int32 AssignedEmpireId);
	void SetLocalEmpireId(int32 EmpireId);
	void SetNetworkStatus(const FString& Status);
	void ReceiveCommandResult(bool bSuccess, const FString& Message);
	TArray<uint8> BuildNetworkSnapshot() const;
	bool ApplyNetworkSnapshot(const TArray<uint8>& Bytes);
	void SetRemoteEmpireConnected(int32 EmpireId, bool bConnected);
	void SetAuthorityPause(bool bPaused);
	void SetAuthoritySpeed(int32 NewSpeed);

	/** Deterministic engine-clock boundary also exercised by native integration tests. */
	void AdvanceForTesting(double RealSeconds);
#if PLATFORM_WINDOWS && !UE_BUILD_SHIPPING
	// Drives the normal clock from the dev-only replay without simultaneous free running.
	void SetPlaythroughControlsClock(bool bEnabled) { bPlaythroughControlsClock = bEnabled; }
#endif
	double GetClockRemainder() const { return ClockRemainder; }
	void SetSaveDirectoryForTesting(const FString& Directory);
	static constexpr uint32 ValidAutoPauseMask = (1u << (static_cast<uint32>(EPaxCampaignEventKind::JumpDetected)+1))-1u;
	void SetAutoPauseMaskForTesting(uint32 Mask) { AutoPauseMask = Mask & ValidAutoPauseMask; }
	FPaxCampaignResult SetEmpireAIForTesting(int32 EmpireId, bool bEnabled) { return Campaign.SetEmpireAI(EmpireId, bEnabled); }
	uint64 GetLastObservedEventSequence() const { return LastObservedEvent; }
	uint64 GetPresentationGeneration() const { return IsNetworkClient()?RemoteCampaignGeneration:CampaignGeneration; }

private:
	FPaxCampaign Campaign;
	EPaxCampaignOutcome CampaignOutcome = EPaxCampaignOutcome::Ongoing;
	int32 PlayerEmpireId = 0;
	int32 Speed = 1;
	int32 AiAggression = 1;
	double AutosaveElapsed = 0.0;
	int32 PresentationOrbitScale = 30;
	bool bUserPaused = false;
#if PLATFORM_WINDOWS && !UE_BUILD_SHIPPING
	bool bPlaythroughControlsClock = false;
#endif
	bool bMenuPaused = false;
	bool bAuxiliaryModeActive = false;
	bool bEventPaused = false;
	bool bRemotePaused = false;
	bool bCommandPending = false;
	bool bHostTravelPending = false;
	bool bInitialized = false;
	bool bNetworkClientSynchronized = false;
	bool bConnectionLost = false;
	uint32 AutoPauseMask = (1u << 0) | (1u << 4) | (1u << 6) | (1u << 7) | (1u << 9);
	double ClockRemainder = 0.0;
	double ClockNotificationElapsed = 0.0;
	double NetworkPublishElapsed = 0.0;
	uint64 LastObservedEvent = 0;
	uint64 CampaignGeneration = 1;
	uint64 RemoteCampaignGeneration = 0;
	std::vector<uint8_t> RemoteCampaignPayload;
	FString LastError;
	FString EventPauseReason;
	FString NetworkStatus = TEXT("Einzelspieler");
	FString SaveDirectoryOverride;
	FTSTicker::FDelegateHandle TickHandle;
	FDelegateHandle NetworkFailureHandle;
	TSet<int32> RemoteEmpires;

	bool TickCampaign(float RealSeconds);
	void AdvanceClock(double RealSeconds);
	void AccumulateAutosave(double RealSeconds);
	static FString FormatCampaignClock(const FPaxCampaign& Domain, double Remainder);
	bool ProcessNewEvents();
	bool UpdateOutcome();
	void NotifyReplaced();
	FString SaveDirectory() const;
	FString SavePath(int32 Slot) const;
	TArray<FString> SaveCandidatePaths(int32 Slot) const;
	bool ReadReadableSave(int32 Slot, FPaxCampaign& OutCampaign, double& OutRemainder,
		int32& OutSpeed, bool& OutUserPause, bool& OutEventPause, uint32& OutMask, FString& OutReason,
		FString* OutPath = nullptr, bool* OutUsedBackup = nullptr, TArray<uint8>* OutBytes = nullptr) const;
	TArray<uint8> EncodeEnvelope(bool bForNetwork) const;
	bool DecodeEnvelope(const TArray<uint8>& Bytes, FPaxCampaign& OutCampaign, double& OutRemainder,
		int32& OutSpeed, bool& OutUserPause, bool& OutEventPause, uint32& OutMask, FString& OutReason,
		std::vector<uint8_t>* OutDomainPayload = nullptr) const;
	void PublishNetworkSnapshot();
};
