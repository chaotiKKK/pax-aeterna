#include "PaxCampaignSubsystem.h"
#include "PaxUiTheme.h"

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

	bool CopyFileAtomically(const FString& Source, const FString& Destination)
	{
		if (!IFileManager::Get().FileExists(*Source)) { return false; }
		const FString DestinationDirectory = FPaths::GetPath(Destination);
		if (!DestinationDirectory.IsEmpty()) { IFileManager::Get().MakeDirectory(*DestinationDirectory, true); }
		const FString Temporary = Destination + TEXT(".") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".tmp");
		if (IFileManager::Get().Copy(*Temporary, *Source, true) != COPY_OK)
		{
			IFileManager::Get().Delete(*Temporary, false, false);
			return false;
		}
		if (!ReplaceSlot(Temporary, Destination))
		{
			IFileManager::Get().Delete(*Temporary, false, false);
			return false;
		}
		return true;
	}
}

FString UPaxCampaignSubsystem::SaveDirectory() const
{
	return SaveDirectoryOverride.IsEmpty() ? FPaths::ProjectSavedDir() / TEXT("SaveGames/Campaign") : SaveDirectoryOverride;
}

FString UPaxCampaignSubsystem::SavePath(int32 Slot) const
{
	return Slot >= 1 && Slot <= LastAutosaveSlot ? SaveDirectory() / FString::Printf(TEXT("slot-%d.paxsave"), Slot) : FString();
}

TArray<FString> UPaxCampaignSubsystem::SaveCandidatePaths(int32 Slot) const
{
	TArray<FString> Paths;
	const FString Primary = SavePath(Slot);
	if (Primary.IsEmpty()) { return Paths; }
	Paths.Add(Primary);
	if (Slot < AutosaveSlot)
	{
		Paths.Add(Primary + TEXT(".bak"));
		return Paths;
	}
	// Automatic saves fall back from the newest copy to the older ones and then
	// to the legacy single-slot backup file.
	for (int32 Older = Slot + 1; Older <= LastAutosaveSlot; ++Older) { Paths.Add(SavePath(Older)); }
	for (int32 Backup = Slot; Backup <= LastAutosaveSlot; ++Backup) { Paths.Add(SavePath(Backup) + TEXT(".bak")); }
	return Paths;
}

FString UPaxCampaignSubsystem::GetDefaultExportPath(int32 Slot) const
{
	if (Slot < 1 || Slot > LastAutosaveSlot) { return FString(); }
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("SaveGames/Exports")
		/ FString::Printf(TEXT("PaxAeterna-Slot-%d.paxsave"), Slot));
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

bool UPaxCampaignSubsystem::ReadReadableSave(int32 Slot, FPaxCampaign& OutCampaign, double& OutRemainder,
	int32& OutSpeed, bool& OutUserPause, bool& OutEventPause, uint32& OutMask, FString& OutReason,
	FString* OutPath, bool* OutUsedBackup, TArray<uint8>* OutBytes) const
{
	const TArray<FString> Candidates = SaveCandidatePaths(Slot);
	for (int32 Index = 0; Index < Candidates.Num(); ++Index)
	{
		const FString& Path = Candidates[Index];
		const int64 Size = IFileManager::Get().FileSize(*Path);
		if (Size < 41 || Size > MaxEnvelopeBytes) { continue; }
		TArray<uint8> Bytes;
		FPaxCampaign Candidate;
		double Rest = 0.0; int32 Tempo = 0; bool User = false, Event = false; uint32 Mask = 0; FString Reason;
		if (!FFileHelper::LoadFileToArray(Bytes, *Path)
			|| !DecodeEnvelope(Bytes, Candidate, Rest, Tempo, User, Event, Mask, Reason)) { continue; }
		OutCampaign = MoveTemp(Candidate);
		OutRemainder = Rest; OutSpeed = Tempo; OutUserPause = User; OutEventPause = Event; OutMask = Mask; OutReason = Reason;
		if (OutPath) { *OutPath = Path; }
		if (OutUsedBackup) { *OutUsedBackup = Index > 0; }
		if (OutBytes) { *OutBytes = MoveTemp(Bytes); }
		return true;
	}
	return false;
}

bool UPaxCampaignSubsystem::SaveAutosave()
{
	if (!HasActiveGame()) { LastError = TEXT("Es läuft noch keine Partie."); return false; }
	if (IsNetworkClient()) { LastError = TEXT("In einer LAN-Partie speichert der Host."); return false; }
	const TArray<uint8> Bytes = EncodeEnvelope(false);
	if (Bytes.IsEmpty()) { LastError = TEXT("Die Kampagne konnte nicht vollständig gespeichert werden."); return false; }
	FPaxCampaign Verification;
	double Rest = 0.0; int32 Tempo = 0; bool User = false, Event = false; uint32 Mask = 0; FString Reason;
	if (!DecodeEnvelope(Bytes, Verification, Rest, Tempo, User, Event, Mask, Reason))
	{
		LastError = TEXT("Die Spielstandprüfung ist fehlgeschlagen. Die bisherigen automatischen Speicherungen bleiben erhalten.");
		return false;
	}
	IFileManager::Get().MakeDirectory(*SaveDirectory(), true);
	const FString NewestPath = SavePath(AutosaveSlot);
	const FString PreviousPath = SavePath(AutosaveSlot + 1);
	const FString OldestPath = SavePath(AutosaveSlot + 2);
	const FString Temporary = NewestPath + TEXT(".") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".tmp");
	if (!FFileHelper::SaveArrayToFile(Bytes, *Temporary))
	{
		LastError = TEXT("Der automatische Spielstand konnte nicht geschrieben werden.");
		return false;
	}
	// Keep three complete generations: newest -> 6, previous -> 7, oldest -> 8.
	if (IFileManager::Get().FileExists(*PreviousPath) && !CopyFileAtomically(PreviousPath, OldestPath))
	{
		IFileManager::Get().Delete(*Temporary, false, false);
		LastError = TEXT("Die vorherige automatische Speicherung konnte nicht gesichert werden.");
		return false;
	}
	if (IFileManager::Get().FileExists(*NewestPath) && !CopyFileAtomically(NewestPath, PreviousPath))
	{
		IFileManager::Get().Delete(*Temporary, false, false);
		LastError = TEXT("Die vorherige automatische Speicherung konnte nicht gesichert werden.");
		return false;
	}
	if (!ReplaceSlot(Temporary, NewestPath))
	{
		IFileManager::Get().Delete(*Temporary, false, false);
		LastError = TEXT("Der neue automatische Spielstand konnte nicht übernommen werden. Die bisherigen Speicherungen bleiben erhalten.");
		return false;
	}
	LastError.Empty(); OnCampaignChanged.Broadcast();
	UE_LOG(LogTemp, Display, TEXT("PaxCampaign autosave slot=%d bytes=%d hash=%llu"), AutosaveSlot, Bytes.Num(), Campaign.StateHash());
	return true;
}

bool UPaxCampaignSubsystem::SaveBeforeExit()
{
	return SaveAutosave();
}

bool UPaxCampaignSubsystem::SaveSlot(int32 Slot)
{
	if (Slot == AutosaveSlot) { return SaveAutosave(); }
	const FString Path = SavePath(Slot);
	if (Path.IsEmpty() || Slot > AutosaveSlot) { LastError = TEXT("Ungültiger Speicherplatz."); return false; }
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

bool UPaxCampaignSubsystem::ExportSlot(int32 Slot, const FString& DestinationPath)
{
	if (Slot < 1 || Slot > LastAutosaveSlot) { LastError = TEXT("Ungültiger Speicherplatz."); return false; }
	if (IsNetworkClient()) { LastError = TEXT("In einer LAN-Partie verwaltet der Host die Spielstände."); return false; }
	const FString TrimmedDestination = DestinationPath.TrimStartAndEnd();
	if (TrimmedDestination.IsEmpty()) { LastError = TEXT("Der Exportpfad ist leer."); return false; }
	const FString Destination = FPaths::ConvertRelativePathToFull(TrimmedDestination);
	for (const FString& Candidate : SaveCandidatePaths(Slot))
	{
		if (FPaths::ConvertRelativePathToFull(Candidate) == Destination)
		{
			LastError = TEXT("Das Exportziel darf nicht der Spielstand selbst sein."); return false;
		}
	}
	FPaxCampaign Source;
	double Rest = 0.0; int32 Tempo = 0; bool User = false, Event = false; uint32 Mask = 0; FString Reason;
	TArray<uint8> Bytes;
	FString SourcePath; bool bUsedBackup = false;
	if (!ReadReadableSave(Slot, Source, Rest, Tempo, User, Event, Mask, Reason, &SourcePath, &bUsedBackup, &Bytes))
	{
		LastError = TEXT("Kein lesbarer Spielstand in diesem Speicherplatz."); return false;
	}
	const FString DestinationDirectory = FPaths::GetPath(Destination);
	if (!DestinationDirectory.IsEmpty()) { IFileManager::Get().MakeDirectory(*DestinationDirectory, true); }
	const FString Temporary = Destination + TEXT(".") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".tmp");
	if (!FFileHelper::SaveArrayToFile(Bytes, *Temporary))
	{
		LastError = TEXT("Der Spielstand konnte nicht exportiert werden."); return false;
	}
	if (!ReplaceSlot(Temporary, Destination))
	{
		IFileManager::Get().Delete(*Temporary, false, false);
		LastError = TEXT("Der Spielstand konnte nicht exportiert werden."); return false;
	}
	LastError.Empty();
	UE_LOG(LogTemp, Display, TEXT("PaxCampaign export slot=%d source=%s fallback=%d bytes=%d"),
		Slot, *SourcePath, bUsedBackup ? 1 : 0, Bytes.Num());
	return true;
}

bool UPaxCampaignSubsystem::ImportSlot(const FString& SourcePath, int32 Slot)
{
	if (Slot < 1 || Slot >= AutosaveSlot) 
	{
		LastError = TEXT("Sicherungen können nur in die manuellen Speicherplätze 1 bis 5 importiert werden."); return false;
	}
	if (IsNetworkClient()) { LastError = TEXT("In einer LAN-Partie verwaltet der Host die Spielstände."); return false; }
	const FString TrimmedSource = SourcePath.TrimStartAndEnd();
	if (TrimmedSource.IsEmpty()) { LastError = TEXT("Der Importpfad ist leer."); return false; }
	const FString Source = FPaths::ConvertRelativePathToFull(TrimmedSource);
	const int64 Size = IFileManager::Get().FileSize(*Source);
	if (Size < 41 || Size > MaxEnvelopeBytes)
	{
		LastError = TEXT("Die Importdatei fehlt, ist beschädigt oder hat eine nicht unterstützte Größe."); return false;
	}
	TArray<uint8> Bytes;
	FPaxCampaign Candidate;
	double Rest = 0.0; int32 Tempo = 0; bool User = false, Event = false; uint32 Mask = 0; FString Reason;
	if (!FFileHelper::LoadFileToArray(Bytes, *Source)
		|| !DecodeEnvelope(Bytes, Candidate, Rest, Tempo, User, Event, Mask, Reason))
	{
		LastError = TEXT("Die Importdatei ist beschädigt oder hat ein nicht unterstütztes Format."); return false;
	}
	const FString Path = SavePath(Slot);
	IFileManager::Get().MakeDirectory(*SaveDirectory(), true);
	const FString Temporary = Path + TEXT(".") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".tmp");
	if (!FFileHelper::SaveArrayToFile(Bytes, *Temporary))
	{
		LastError = TEXT("Der importierte Spielstand konnte nicht geschrieben werden."); return false;
	}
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
		LastError = TEXT("Der importierte Spielstand konnte nicht geschrieben werden."); return false;
	}
	LastError.Empty(); OnCampaignChanged.Broadcast();
	UE_LOG(LogTemp, Display, TEXT("PaxCampaign import slot=%d source=%s bytes=%d"), Slot, *Source, Bytes.Num());
	return true;
}

bool UPaxCampaignSubsystem::LoadSlot(int32 Slot, bool bUpgradeForPlay)
{
	const TArray<FString> Candidates = SaveCandidatePaths(Slot);
	if (Candidates.IsEmpty()) { LastError = TEXT("Ungültiger Speicherplatz."); return false; }
	if (IsNetworkClient()) { LastError = TEXT("In einer LAN-Partie lädt der Host."); return false; }
	FPaxCampaign Candidate;
	double Rest = 0.0; int32 Tempo = 0; bool User = false, Event = false; uint32 Mask = 0; FString Reason;
	FString LoadedPath; bool bUsedBackup = false;
	if (!ReadReadableSave(Slot, Candidate, Rest, Tempo, User, Event, Mask, Reason, &LoadedPath, &bUsedBackup))
	{
		bool bAnyExists = false;
		for (const FString& CandidatePath : Candidates) { bAnyExists |= IFileManager::Get().FileExists(*CandidatePath); }
		LastError = bAnyExists
			? TEXT("Der Spielstand ist beschädigt oder gehört zu einer nicht unterstützten Version. Die laufende Partie bleibt erhalten.")
			: TEXT("Der Spielstand fehlt, ist beschädigt oder hat eine nicht unterstützte Größe.");
		return false;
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
	bDecisionEventPaused = Event && Campaign.FindOpenDecisionEvent() != nullptr;
	bPeerDisconnected = false;
	AutosaveElapsed = 0.0;
	PlayerEmpireId = Campaign.GetState().PlayerEmpireId;
	bMenuPaused = bRemotePaused = bCommandPending = false;
	bConnectionLost = false;
	LastError.Empty(); NotifyReplaced(); PublishNetworkSnapshot();
	if (bUsedBackup)
	{
		UE_LOG(LogTemp, Warning, TEXT("PaxCampaign load slot=%d used fallback=%s"), Slot, *LoadedPath);
	}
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
	for (int32 Slot = 1; Slot <= LastAutosaveSlot; ++Slot)
	{
		const TArray<FString> Candidates = SaveCandidatePaths(Slot);
		bool bAnyExists = false;
		FDateTime FirstTimestamp = FDateTime::MinValue();
		for (const FString& CandidatePath : Candidates)
		{
			const FFileStatData Stat = MetadataFiles.GetStatData(*CandidatePath);
			if (!Stat.bIsValid || Stat.bIsDirectory) { continue; }
			bAnyExists = true;
			if (FirstTimestamp == FDateTime::MinValue()) { FirstTimestamp = Stat.ModificationTime; }
		}
		// Keep the five manual slots stable; only list automatic copies that exist.
		if (Slot >= AutosaveSlot && !bAnyExists) { continue; }
		FPaxCampaignSaveSlotInfo Info; Info.Slot = Slot; Info.bExists = bAnyExists;
		if (Slot == AutosaveSlot) { Info.Title = FPaxLocalization::Translate(TEXT("Automatisch gespeichert")); }
		else if (Slot == AutosaveSlot + 1) { Info.Title = FPaxLocalization::Translate(TEXT("Automatisch gespeichert · Vorheriger")); }
		else if (Slot == AutosaveSlot + 2) { Info.Title = FPaxLocalization::Translate(TEXT("Automatisch gespeichert · Älterer")); }
		else { Info.Title = FPaxLocalization::Format(TEXT("Speicherplatz %d"), Slot); }
		Info.Detail = bAnyExists ? FPaxLocalization::Translate(TEXT("Spielstand nicht lesbar")) : FPaxLocalization::Translate(TEXT("Leer"));
		FDateTime Timestamp = bAnyExists ? FirstTimestamp : FDateTime::MinValue();
		if (bAnyExists)
		{
			FPaxCampaign Read;
			double Rest = 0.0; int32 Tempo = 0; bool User = false, Event = false; uint32 Mask = 0; FString Reason;
			FString LoadedPath; bool bUsedBackup = false;
			Info.bValid = ReadReadableSave(Slot, Read, Rest, Tempo, User, Event, Mask, Reason, &LoadedPath, &bUsedBackup);
			if (Info.bValid)
			{
				const FFileStatData LoadedStat = MetadataFiles.GetStatData(*LoadedPath);
				if (LoadedStat.bIsValid && !LoadedStat.bIsDirectory) { Timestamp = LoadedStat.ModificationTime; }
				Info.Title += TEXT(" · ") + FString(UTF8_TO_TCHAR(Read.GetState().Setup.PlayerRace.Name.c_str()));
				Info.Detail = FormatCampaignClock(Read, Rest) + FPaxLocalization::Format(TEXT(" · %d Systeme · Seed %d"),
					Read.GetState().Setup.SystemCount, Read.GetState().Setup.Seed);
				if (bUsedBackup) { Info.Detail += TEXT(" · ") + FPaxLocalization::Translate(TEXT("Sicherung wird verwendet")); }
			}
		}
		if (Info.bExists && Timestamp != FDateTime::MinValue())
		{
			Info.Timestamp = Timestamp;
			Info.Detail += FPaxLocalization::Format(TEXT(" · Datei geändert %s UTC"), *Timestamp.ToString(TEXT("%d.%m.%Y %H:%M")));
		}
		Slots.Add(MoveTemp(Info));
	}
	return Slots;
}
