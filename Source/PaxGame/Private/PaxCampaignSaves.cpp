#include "PaxCampaignSubsystem.h"

#include "HAL/FileManager.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#elif PLATFORM_ANDROID
#include "Android/AndroidPlatformFile.h"
#else
#include <cstdio>
#endif

namespace
{
	constexpr int64 MaxCampaignBytes = 2 * 1024 * 1024;
	constexpr int64 MaxEnvelopeBytes = MaxCampaignBytes + 1024;
	constexpr uint32 EnvelopeVersion = 1;
	const uint8 Magic[8] = {'P', 'A', 'X', 'C', 'A', 'M', '0', '1'};

	bool ReplaceSlot(const FString& Source, const FString& Destination)
	{
		// GenericFileManager::Move first deletes Destination. Keep the old name
		// until the same-directory platform replacement succeeds instead.
#if PLATFORM_WINDOWS
		const FString SourcePath = FPaths::ConvertRelativePathToFull(Source);
		const FString DestinationPath = FPaths::ConvertRelativePathToFull(Destination);
		return ::MoveFileExW(*SourcePath, *DestinationPath, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#elif PLATFORM_ANDROID
		// Android maps Unreal's project-relative save paths into the app sandbox.
		// The physical platform file maps both paths before its atomic rename.
		return IAndroidPlatformFile::GetPlatformPhysical().MoveFile(*Destination, *Source);
#else
		return std::rename(TCHAR_TO_UTF8(*Source), TCHAR_TO_UTF8(*Destination)) == 0;
#endif
	}
}

FString UPaxCampaignSubsystem::SaveDirectory() const
{
	return SaveDirectoryOverride.IsEmpty() ? FPaths::ProjectSavedDir() / TEXT("SaveGames/Campaign") : SaveDirectoryOverride;
}

FString UPaxCampaignSubsystem::SavePath(int32 Slot) const
{
	return Slot >= 1 && Slot <= AutosaveSlot ? SaveDirectory() / FString::Printf(TEXT("slot-%d.paxsave"), Slot) : FString();
}

void UPaxCampaignSubsystem::SetSaveDirectoryForTesting(const FString& Directory)
{
	SaveDirectoryOverride = FPaths::ConvertRelativePathToFull(Directory);
	FPaths::NormalizeDirectoryName(SaveDirectoryOverride);
}

TArray<uint8> UPaxCampaignSubsystem::EncodeEnvelope(bool bForNetwork) const
{
	const std::vector<uint8_t> Domain = Campaign.Serialize();
	TArray<uint8> Bytes;
	if (!HasActiveGame() || Domain.empty() || Domain.size() > MaxCampaignBytes) { return Bytes; }
	const FString Reason = bForNetwork ? GetPauseReason() : EventPauseReason;
	const FTCHARToUTF8 ReasonUtf8(*Reason);
	if (ReasonUtf8.Length() > 512) { return Bytes; }
	FMemoryWriter Writer(Bytes, true);
	Writer.Serialize(const_cast<uint8*>(Magic), 8);
	uint32 Version = EnvelopeVersion, DomainLength = static_cast<uint32>(Domain.size()), Checksum = 0;
	Writer << Version << DomainLength << Checksum;
	double Remainder = ClockRemainder;
	int32 StoredSpeed = Speed;
	uint32 Mask = AutoPauseMask;
	uint8 Flags = bForNetwork ? (IsPaused() ? 1 : 0) : ((bUserPaused ? 1 : 0) | (bEventPaused ? 2 : 0));
	uint32 ReasonLength = ReasonUtf8.Length();
	Writer << Remainder << StoredSpeed << Mask << Flags << ReasonLength;
	Writer.Serialize(const_cast<ANSICHAR*>(ReasonUtf8.Get()), ReasonLength);
	Writer.Serialize(const_cast<uint8_t*>(Domain.data()), DomainLength);
	if (Writer.IsError() || Bytes.Num() > MaxEnvelopeBytes) { return {}; }
	Checksum = FCrc::MemCrc32(Bytes.GetData() + 20, Bytes.Num() - 20);
	Writer.Seek(16); Writer << Checksum;
	return Bytes;
}

bool UPaxCampaignSubsystem::DecodeEnvelope(const TArray<uint8>& Bytes, FPaxCampaign& OutCampaign,
	double& OutRemainder, int32& OutSpeed, bool& OutUserPause, bool& OutEventPause,
	uint32& OutMask, FString& OutReason, std::vector<uint8_t>* OutDomainPayload) const
{
	if (Bytes.Num() < 41 || Bytes.Num() > MaxEnvelopeBytes || FMemory::Memcmp(Bytes.GetData(), Magic, 8) != 0) { return false; }
	FMemoryReader Reader(Bytes, true);
	Reader.Seek(8);
	uint32 Version = 0, DomainLength = 0, Checksum = 0, Mask = 0, ReasonLength = 0;
	double Remainder = 0.0;
	int32 StoredSpeed = 0;
	uint8 Flags = 0;
	Reader << Version << DomainLength << Checksum;
	if (Version != EnvelopeVersion || DomainLength == 0 || DomainLength > MaxCampaignBytes
		|| Checksum != FCrc::MemCrc32(Bytes.GetData() + 20, Bytes.Num() - 20)) { return false; }
	Reader << Remainder << StoredSpeed << Mask << Flags << ReasonLength;
	if (Reader.IsError() || !FMath::IsFinite(Remainder) || Remainder < 0.0 || Remainder >= FPaxCampaign::TickSeconds
		|| (StoredSpeed != 1 && StoredSpeed != 2 && StoredSpeed != 4) || (Mask & ~ValidAutoPauseMask) != 0 || Flags > 3
		|| ReasonLength > 512 || Reader.TotalSize() - Reader.Tell() != int64(ReasonLength) + DomainLength) { return false; }
	TArray<ANSICHAR> ReasonBytes;
	ReasonBytes.SetNumZeroed(ReasonLength + 1);
	if (ReasonLength) { Reader.Serialize(ReasonBytes.GetData(), ReasonLength); }
	std::vector<uint8_t> Domain(DomainLength);
	Reader.Serialize(Domain.data(), DomainLength);
	if (Reader.IsError() || !FPaxCampaign::Deserialize(Domain, OutCampaign)) { return false; }
	OutRemainder = Remainder; OutSpeed = StoredSpeed; OutMask = Mask;
	OutUserPause = (Flags & 1) != 0; OutEventPause = (Flags & 2) != 0;
	OutReason = FString(UTF8_TO_TCHAR(ReasonBytes.GetData()));
	if (OutDomainPayload) { *OutDomainPayload = MoveTemp(Domain); }
	return true;
}

bool UPaxCampaignSubsystem::SaveSlot(int32 Slot)
{
	const FString Path = SavePath(Slot);
	if (Path.IsEmpty()) { LastError = TEXT("Ungültiger Speicherplatz."); return false; }
	if (!HasActiveGame()) { LastError = TEXT("Es läuft noch keine Partie."); return false; }
	if (IsNetworkClient()) { LastError = TEXT("In einer LAN-Partie speichert der Host."); return false; }
	const TArray<uint8> Bytes = EncodeEnvelope(false);
	if (Bytes.IsEmpty()) { LastError = TEXT("Die Kampagne konnte nicht vollständig gespeichert werden."); return false; }
	FPaxCampaign Verification;
	double Rest = 0.0; int32 Tempo; bool User, Event; uint32 Mask; FString Reason;
	if (!DecodeEnvelope(Bytes, Verification, Rest, Tempo, User, Event, Mask, Reason))
	{
		LastError = TEXT("Die Spielstandprüfung ist fehlgeschlagen. Der bisherige Speicherplatz bleibt erhalten."); return false;
	}
	IFileManager::Get().MakeDirectory(*SaveDirectory(), true);
	const FString Temporary = Path + TEXT(".") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".tmp");
	if (!FFileHelper::SaveArrayToFile(Bytes, *Temporary)) { LastError = TEXT("Der Spielstand konnte nicht geschrieben werden."); return false; }
	if (IFileManager::Get().FileExists(*Path))
	{
		if (IFileManager::Get().Copy(*(Path + TEXT(".bak")), *Path, true) != COPY_OK)
		{
			IFileManager::Get().Delete(*Temporary, false, false);
			LastError = TEXT("Die vorherige Speicherfassung konnte nicht gesichert werden."); return false;
		}
	}
	if (!ReplaceSlot(Temporary, Path))
	{
		IFileManager::Get().Delete(*Temporary, false, false);
		LastError = TEXT("Der neue Spielstand konnte nicht übernommen werden. Die Sicherung bleibt erhalten."); return false;
	}
	LastError.Empty(); OnCampaignChanged.Broadcast();
	UE_LOG(LogTemp, Display, TEXT("PaxCampaign save slot=%d bytes=%d hash=%llu"), Slot, Bytes.Num(), Campaign.StateHash());
	return true;
}

bool UPaxCampaignSubsystem::LoadSlot(int32 Slot, bool bUpgradeForPlay)
{
	const FString Path = SavePath(Slot);
	if (Path.IsEmpty()) { LastError = TEXT("Ungültiger Speicherplatz."); return false; }
	if (IsNetworkClient()) { LastError = TEXT("In einer LAN-Partie lädt der Host."); return false; }
	const int64 Size = IFileManager::Get().FileSize(*Path);
	if (Size < 41 || Size > MaxEnvelopeBytes) { LastError = TEXT("Der Spielstand fehlt, ist beschädigt oder hat eine nicht unterstützte Größe."); return false; }
	TArray<uint8> Bytes;
	FPaxCampaign Candidate;
	double Rest = 0.0; int32 Tempo; bool User, Event; uint32 Mask; FString Reason;
	if (!FFileHelper::LoadFileToArray(Bytes, *Path) || !DecodeEnvelope(Bytes, Candidate, Rest, Tempo, User, Event, Mask, Reason))
	{
		LastError = TEXT("Der Spielstand ist beschädigt oder gehört zu einer nicht unterstützten Version. Die laufende Partie bleibt erhalten."); return false;
	}
	if (bUpgradeForPlay && !Candidate.EnableFreeTravel())
	{
		LastError = TEXT("Der Spielstand konnte nicht auf die aktuellen Flugregeln umgestellt werden.");
		return false;
	}
	if (bUpgradeForPlay && Candidate.GetState().Setup.bExpandedCatalog && !Candidate.EnableRangeTactics())
	{
		LastError = TEXT("Der Spielstand konnte nicht auf die aktuellen Gefechtsregeln umgestellt werden.");
		return false;
	}
	if (bUpgradeForPlay && Candidate.GetState().Setup.bExpandedCatalog && !Candidate.EnableEscort(Rest))
	{
		LastError = TEXT("Der Spielstand konnte nicht auf Geleitschutz umgestellt werden.");
		return false;
	}
	Campaign = MoveTemp(Candidate);
	++CampaignGeneration;
	Campaign.SetPresentationOrbitScale(PresentationOrbitScale);
	if (Campaign.GetOutcome(Campaign.GetState().PlayerEmpireId) == EPaxCampaignOutcome::Ongoing)
	{
		for (int32 EmpireId : RemoteEmpires) { Campaign.SetEmpireAI(EmpireId, false); }
	}
	ClockRemainder = Rest; Speed = Tempo; bUserPaused = User; bEventPaused = Event; AutoPauseMask = Mask; EventPauseReason = Reason;
	AutosaveElapsed = 0.0; Campaign.SetAiAggression(AiAggression);
	PlayerEmpireId = Campaign.GetState().PlayerEmpireId;
	bMenuPaused = bRemotePaused = bCommandPending = false;
	bConnectionLost = false;
	LastError.Empty(); NotifyReplaced(); PublishNetworkSnapshot();
	UE_LOG(LogTemp, Display, TEXT("PaxCampaign load slot=%d tick=%llu hash=%llu"), Slot, Campaign.GetState().Tick, Campaign.StateHash());
	return true;
}

TArray<FPaxCampaignSaveSlotInfo> UPaxCampaignSubsystem::GetSaveSlots() const
{
	TArray<FPaxCampaignSaveSlotInfo> Slots;
#if PLATFORM_ANDROID
	// The Android GetTimeStamp implementation looks up packaged file manifests.
	// Physical stat resolves loose saves in the app sandbox and reports their UTC mtime.
	IAndroidPlatformFile& MetadataFiles = IAndroidPlatformFile::GetPlatformPhysical();
#else
	IFileManager& MetadataFiles = IFileManager::Get();
#endif
	for (int32 Slot = 1; Slot <= AutosaveSlot; ++Slot)
	{
		FPaxCampaignSaveSlotInfo Info; Info.Slot = Slot;
		const FString Path = SavePath(Slot);
		const FFileStatData Stat = MetadataFiles.GetStatData(*Path);
		Info.bExists = Stat.bIsValid && !Stat.bIsDirectory;
		// Keep the five manual slots stable; only list the automatic slot once it exists.
		if (Slot == AutosaveSlot && !Info.bExists) { continue; }
		const int64 Size = Info.bExists ? Stat.FileSize : -1;
		Info.Title = Slot == AutosaveSlot ? FString(TEXT("Automatisch gespeichert")) : FString::Printf(TEXT("Speicherplatz %d"), Slot);
		Info.Detail = Info.bExists ? TEXT("Spielstand nicht lesbar") : TEXT("Leer");
		if (Info.bExists) { Info.Timestamp = Stat.ModificationTime; }
		if (Size >= 41 && Size <= MaxEnvelopeBytes)
		{
			TArray<uint8> Bytes; FPaxCampaign Read;
			double Rest = 0.0; int32 Tempo; bool User, Event; uint32 Mask; FString Reason;
			Info.bValid = FFileHelper::LoadFileToArray(Bytes, *Path) && DecodeEnvelope(Bytes, Read, Rest, Tempo, User, Event, Mask, Reason);
			if (Info.bValid)
			{
				Info.Title += TEXT(" · ") + FString(UTF8_TO_TCHAR(Read.GetState().Setup.PlayerRace.Name.c_str()));
				Info.Detail = FormatCampaignClock(Read, Rest) + FString::Printf(TEXT(" · %d Systeme · Seed %d"),
					Read.GetState().Setup.SystemCount, Read.GetState().Setup.Seed);
			}
		}
		if (Info.bExists && Info.Timestamp != FDateTime::MinValue())
		{
			Info.Detail += FString::Printf(TEXT(" · Datei geändert %s UTC"), *Info.Timestamp.ToString(TEXT("%d.%m.%Y %H:%M")));
		}
		Slots.Add(MoveTemp(Info));
	}
	return Slots;
}
