#include "PaxCampaignSubsystem.h"
#include "PaxUiTheme.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/ConfigCacheIni.h"
#include "PaxGalaxyPlayerController.h"
#include "PaxGameUserSettings.h"
#include "PaxStartupGuard.h"
#include "PaxCampaignFlow.h"
#include "PaxSectorSurvivalGameState.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/PlatformTime.h"
#include "RHIGlobals.h"

namespace
{
	FString EventLabel(EPaxCampaignEventKind Kind)
	{
		switch (Kind)
		{
		case EPaxCampaignEventKind::ResearchCompleted: return TEXT("Forschung abgeschlossen");
		case EPaxCampaignEventKind::BuildingCompleted: return TEXT("Gebäude fertiggestellt");
		case EPaxCampaignEventKind::ShipCompleted: return TEXT("Schiff fertiggestellt");
		case EPaxCampaignEventKind::RefitCompleted: return TEXT("Umrüstung abgeschlossen");
		case EPaxCampaignEventKind::Colonized: return TEXT("Kolonie gegründet");
		case EPaxCampaignEventKind::Arrived: return TEXT("Flotte angekommen");
		case EPaxCampaignEventKind::BattleStarted: return TEXT("Gefecht begonnen");
		case EPaxCampaignEventKind::BattleEnded: return TEXT("Gefecht beendet");
		case EPaxCampaignEventKind::ShipDestroyed: return TEXT("Schiff verloren");
		case EPaxCampaignEventKind::FlagshipLost: return TEXT("Flaggschiff verloren");
		case EPaxCampaignEventKind::AbilityExecuted: return TEXT("Operation abgeschlossen");
		case EPaxCampaignEventKind::AbilityFailed: return TEXT("Operation fehlgeschlagen");
		case EPaxCampaignEventKind::DiplomacyChanged: return TEXT("Diplomatischer Status geändert");
		case EPaxCampaignEventKind::JumpDetected: return TEXT("Fremden Sprung erkannt");
		default: return TEXT("Wichtiges Ereignis");
		}
	}
}

void UPaxCampaignSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	bInitialized = true;
	// One compact line per start: selected renderer adapter, driver and elapsed
	// seconds since process start. It makes a future start hang diagnosable.
	{
		const FString Line = FString::Printf(TEXT("PaxStartup %s adapter='%s' driver='%s' elapsed=%.2fs\n"),
			*FDateTime::Now().ToString(TEXT("%Y-%m-%d %H:%M:%S")), *FString(GRHIAdapterName),
			*FString(GRHIAdapterInternalDriverVersion), FPlatformTime::Seconds() - GStartTime);
		UE_LOG(LogTemp, Display, TEXT("%s"), *Line.TrimEnd());
		FFileHelper::SaveStringToFile(Line, *(FPaths::ProjectSavedDir() / TEXT("Logs/PaxStartup.txt")),
			FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
	}
	FPaxStartupGuard::UpdateCurrentGraphics();
	if (FPaxStartupGuard::HasPendingIncident())
	{
		const FPaxStartupDiagnosis& Diagnosis = FPaxStartupGuard::GetDiagnosis();
		const FString Line = FString::Printf(TEXT("PaxStartupGuard previous-start-aborted phase='%s' resolution='%s' window='%s' quality=%d consecutive=%d safeMode=%d\n"),
			*Diagnosis.Previous.Phase, *Diagnosis.Previous.Resolution, *Diagnosis.Previous.WindowMode,
			Diagnosis.Previous.Quality, Diagnosis.ConsecutiveAborts, Diagnosis.Previous.bSafeMode ? 1 : 0);
		UE_LOG(LogTemp, Warning, TEXT("%s"), *Line.TrimEnd());
		FFileHelper::SaveStringToFile(Line, *(FPaths::ProjectSavedDir() / TEXT("Logs/PaxStartup.txt")),
			FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
	}
	int32 SavedMask = static_cast<int32>(AutoPauseMask);
	if (GConfig && GConfig->GetInt(TEXT("PaxAeterna.Campaign"), TEXT("AutoPauseMask"), SavedMask, GGameUserSettingsIni))
	{
		AutoPauseMask = static_cast<uint32>(SavedMask) & ValidAutoPauseMask;
	}
	int32 SavedOrbitScale = PresentationOrbitScale;
	if (GConfig && GConfig->GetInt(TEXT("PaxAeterna.Campaign"), TEXT("PresentationOrbitScale"), SavedOrbitScale, GGameUserSettingsIni)
		&& (SavedOrbitScale == 1 || SavedOrbitScale == 30 || SavedOrbitScale == 120))
	{
		PresentationOrbitScale = SavedOrbitScale;
	}
	if (const auto* Preferences = UPaxGameUserSettings::GetPaxSettings()) { AiAggression = Preferences->GetAiAggression(); }
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &ThisClass::TickCampaign));
	if (GEngine)
	{
		NetworkFailureHandle = GEngine->OnNetworkFailure().AddWeakLambda(this,
			[this](UWorld* World, UNetDriver*, ENetworkFailure::Type, const FString& Error)
			{
				if (World && World != GetWorld()) { return; }
				if(bAuxiliaryModeActive||(GetWorld()&&GetWorld()->GetGameState<APaxSectorSurvivalGameState>())){return;}
				LastError = TEXT("Verbindung fehlgeschlagen: ") + Error;
				NetworkStatus = LastError;
				bCommandPending = false;
				bHostTravelPending = false;
				bNetworkClientSynchronized = false;
				bConnectionLost = true;
				bUserPaused = bRemotePaused = true;
				OnCampaignChanged.Broadcast();
			});
	}
}

void UPaxCampaignSubsystem::Deinitialize()
{
	if (HasActiveGame() && !IsNetworkClient()) { SaveAutosave(); }
	FPaxStartupGuard::MarkCleanExit();
	if (TickHandle.IsValid()) { FTSTicker::GetCoreTicker().RemoveTicker(TickHandle); TickHandle.Reset(); }
	if (GEngine && NetworkFailureHandle.IsValid()) { GEngine->OnNetworkFailure().Remove(NetworkFailureHandle); }
	OnCampaignChanged.Clear(); OnCampaignReplaced.Clear(); OnClockChanged.Clear();
	bInitialized = false;
	Super::Deinitialize();
}

bool UPaxCampaignSubsystem::NewCampaign(const FPaxCampaignSetup& Setup)
{
	if (IsNetworkClient()) { LastError = TEXT("Nur der Host kann eine neue Partie starten."); return false; }
	FPaxCampaign Candidate;
	const FPaxCampaignResult Result = Candidate.NewGame(Setup);
	if (!Result) { LastError = UTF8_TO_TCHAR(Result.Message.c_str()); return false; }
	Campaign = MoveTemp(Candidate);
	++CampaignGeneration;
	Campaign.SetPresentationOrbitScale(PresentationOrbitScale);
	if (const auto* Preferences = UPaxGameUserSettings::GetPaxSettings()) { AiAggression = Preferences->GetAiAggression(); }
	Campaign.SetAiAggression(AiAggression);
	AutosaveElapsed = 0.0;
	for (int32 EmpireId : RemoteEmpires) { Campaign.SetEmpireAI(EmpireId, false); }
	PlayerEmpireId = 0;
	ClockRemainder = ClockNotificationElapsed = NetworkPublishElapsed = 0.0;
	Speed = 1;
	bUserPaused = bMenuPaused = bEventPaused = bRemotePaused = bCommandPending = false;
	bNetworkClientSynchronized = false;
	bConnectionLost = false;
	EventPauseReason.Empty(); LastError.Empty();
	NotifyReplaced();
	return true;
}

FPaxCampaignResult UPaxCampaignSubsystem::ApplyAuthorityCommand(const FPaxCampaignCommand& Command, int32 AssignedEmpireId)
{
	if (!IsNetworkSynchronized())
	{
		LastError = TEXT("Die Verbindung zur Kampagne ist unterbrochen. Bitte neu verbinden oder eine Partie laden/starten.");
		return {EPaxCampaignError::NotOwner, TCHAR_TO_UTF8(*LastError)};
	}
	if (IsNetworkClient())
	{
		return {EPaxCampaignError::NotOwner, "Befehle werden vom Host geprüft."};
	}
	if (HasEnded())
	{
		LastError = TEXT("Die Kampagne ist beendet.");
		return {EPaxCampaignError::Inactive, TCHAR_TO_UTF8(*LastError)};
	}
	FPaxCampaignCommand Verified = Command;
	Verified.EmpireId = AssignedEmpireId;
	const FPaxCampaignResult Result = Campaign.ApplyCommand(Verified);
	LastError = Result ? FString() : FString(UTF8_TO_TCHAR(Result.Message.c_str()));
	if (Result)
	{
		ProcessNewEvents();
		UpdateOutcome();
		OnCampaignChanged.Broadcast();
		PublishNetworkSnapshot();
	}
	return Result;
}

bool UPaxCampaignSubsystem::SubmitCommand(const FPaxCampaignCommand& Command)
{
	if (!IsNetworkSynchronized())
	{
		LastError = TEXT("Die Kampagne ist noch nicht synchronisiert. Bitte verbinden oder eine Partie laden/starten.");
		return false;
	}
	if (HasEnded()) { LastError = TEXT("Die Kampagne ist beendet."); return false; }
	if (IsNetworkClient())
	{
		APaxGalaxyPlayerController* PC = GetWorld() ? Cast<APaxGalaxyPlayerController>(GetWorld()->GetFirstPlayerController()) : nullptr;
		if (!PC || !bNetworkClientSynchronized) { LastError = TEXT("Noch keine Verbindung zur Kampagne."); return false; }
		bCommandPending = true; LastError.Empty();
		PC->SendCampaignCommand(Command);
		return true;
	}
	return ApplyAuthorityCommand(Command, PlayerEmpireId).Ok();
}

bool UPaxCampaignSubsystem::IsNetworkClient() const
{
	return GetWorld() && GetWorld()->GetNetMode() == NM_Client;
}

FString UPaxCampaignSubsystem::GetPauseReason() const
{
	if (bConnectionLost) { return FPaxLocalization::Translate(TEXT("Verbindung unterbrochen")); }
	if (HasEnded()) { return FPaxLocalization::Translate(TEXT("Kampagne beendet")); }
	if (bHostTravelPending) { return FPaxLocalization::Translate(TEXT("LAN-Partie wird gestartet")); }
	if (bMenuPaused) { return FPaxLocalization::Translate(IsNetworkClient() ? TEXT("Menü geöffnet (lokal)") : TEXT("Menü geöffnet")); }
	if (bUserPaused) { return FPaxLocalization::Translate(TEXT("Manuell pausiert")); }
	if (bEventPaused || bRemotePaused) { return EventPauseReason.IsEmpty() ? FPaxLocalization::Translate(TEXT("Vom Host pausiert")) : FPaxLocalization::Translate(EventPauseReason); }
	return FPaxLocalization::Translate(TEXT("Echtzeit"));
}

void UPaxCampaignSubsystem::SetUserPaused(bool bPaused)
{
	if (IsNetworkClient())
	{
		if (APaxGalaxyPlayerController* PC = Cast<APaxGalaxyPlayerController>(GetWorld()->GetFirstPlayerController())) { PC->RequestCampaignPause(bPaused); }
		return;
	}
	bUserPaused = bPaused;
	OnClockChanged.Broadcast(); PublishNetworkSnapshot();
}

void UPaxCampaignSubsystem::SetMenuPaused(bool bPaused)
{
	if (bMenuPaused == bPaused) { return; }
	bMenuPaused = bPaused;
	OnClockChanged.Broadcast();
	if (!IsNetworkClient()) { PublishNetworkSnapshot(); }
}

void UPaxCampaignSubsystem::AcknowledgeEventPause()
{
	if (IsNetworkClient())
	{
		if (APaxGalaxyPlayerController* PC = Cast<APaxGalaxyPlayerController>(GetWorld()->GetFirstPlayerController())) { PC->RequestCampaignPause(false); }
		return;
	}
	bEventPaused = false; EventPauseReason.Empty();
	OnClockChanged.Broadcast(); PublishNetworkSnapshot();
}

void UPaxCampaignSubsystem::SetSpeed(int32 NewSpeed)
{
	if (NewSpeed != 1 && NewSpeed != 2 && NewSpeed != 4) { return; }
	if (IsNetworkClient()) { LastError = TEXT("Das Tempo legt der Host fest."); OnCampaignChanged.Broadcast(); return; }
	Speed = NewSpeed;
	OnClockChanged.Broadcast(); PublishNetworkSnapshot();
}

void UPaxCampaignSubsystem::SetPresentationOrbitScale(int32 NewScale)
{
	if (NewScale != 1 && NewScale != 30 && NewScale != 120) { return; }
	if (PresentationOrbitScale == NewScale) { return; }
	PresentationOrbitScale = NewScale;
	Campaign.SetPresentationOrbitScale(NewScale);
	if (bInitialized && GConfig)
	{
		GConfig->SetInt(TEXT("PaxAeterna.Campaign"), TEXT("PresentationOrbitScale"), PresentationOrbitScale, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	// Purely presentational: no network snapshot and no simulation change.
	OnClockChanged.Broadcast();
}

FString UPaxCampaignSubsystem::GetTimeText() const
{
	return FormatCampaignClock(Campaign, ClockRemainder);
}

FString UPaxCampaignSubsystem::FormatCampaignClock(const FPaxCampaign& Domain, double Remainder)
{
	if (Domain.GetState().Setup.PhysicalWorldVersion == 1)
	{
		const double Fraction = FMath::Clamp(Remainder / FPaxCampaign::TickSeconds, 0.0, 1.0);
		const uint64 Minutes = static_cast<uint64>(FMath::Max(0.0, Domain.GetAstronomicalDays(Fraction)) * 1440.0);
		return FPaxLocalization::Format(TEXT("Tag %llu · %02llu:%02llu"), Minutes / 1440 + 1, (Minutes / 60) % 24, Minutes % 60);
	}
	const uint64 Seconds = static_cast<uint64>(Domain.GetState().Tick * FPaxCampaign::TickSeconds);
	return FPaxLocalization::Format(TEXT("Spielzeit %02llu:%02llu"), Seconds / 60, Seconds % 60);
}

bool UPaxCampaignSubsystem::GetAutoPause(int32 Kind) const
{
	return Kind >= 0 && Kind <= static_cast<int32>(EPaxCampaignEventKind::JumpDetected) && (AutoPauseMask & (1u << Kind)) != 0;
}

void UPaxCampaignSubsystem::SetAutoPause(int32 Kind, bool bEnabled)
{
	if (Kind < 0 || Kind > static_cast<int32>(EPaxCampaignEventKind::JumpDetected)) { return; }
	if (IsNetworkClient()) { LastError = TEXT("Autopause wird vom Host verwaltet."); return; }
	if (bEnabled) { AutoPauseMask |= 1u << Kind; } else { AutoPauseMask &= ~(1u << Kind); }
	if (bInitialized && GConfig)
	{
		GConfig->SetInt(TEXT("PaxAeterna.Campaign"), TEXT("AutoPauseMask"), static_cast<int32>(AutoPauseMask), GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	OnClockChanged.Broadcast();
}

bool UPaxCampaignSubsystem::ProcessNewEvents()
{
	bool bChanged = false;
	for (const FPaxCampaignEvent& Event : Campaign.GetState().Events)
	{
		if (Event.Sequence <= LastObservedEvent) { continue; }
		LastObservedEvent = Event.Sequence; bChanged = true;
		const bool bRelevant = Event.EmpireId < 0 || Event.EmpireId == PlayerEmpireId || !RemoteEmpires.IsEmpty();
		// A research goal starts its next step in the same tick. Auto-pausing on that
		// completion would stop the chain and make the running game look frozen.
		const auto* EventEmpire = Event.EmpireId >= 0 ? Campaign.FindEmpire(Event.EmpireId) : nullptr;
		const bool bGoalContinues = Event.Kind == EPaxCampaignEventKind::ResearchCompleted
			&& EventEmpire && EventEmpire->ResearchGoalTechId != 0;
		if (bRelevant && !bGoalContinues && GetAutoPause(static_cast<int32>(Event.Kind)))
		{
			bEventPaused = true; EventPauseReason = EventLabel(Event.Kind); ClockRemainder = 0.0;
		}
	}
	return bChanged;
}

bool UPaxCampaignSubsystem::UpdateOutcome()
{
	const EPaxCampaignOutcome Result = Campaign.GetOutcome(PlayerEmpireId);
	if (Result == CampaignOutcome) { return false; }
	CampaignOutcome = Result;
	if (HasEnded()) { ClockRemainder = 0.0; }
	return true;
}

void UPaxCampaignSubsystem::AdvanceClock(double RealSeconds)
{
	if (!HasActiveGame() || IsNetworkClient() || !IsNetworkSynchronized() || IsPaused() || bHostTravelPending || !FMath::IsFinite(RealSeconds) || RealSeconds <= 0.0) { return; }
	ClockRemainder += RealSeconds * Speed;
	const uint64 OldTick = Campaign.GetState().Tick;
	bool bChanged = false;
	while (ClockRemainder + 1.e-9 >= FPaxCampaign::TickSeconds)
	{
		ClockRemainder = FMath::Max(0.0, ClockRemainder - FPaxCampaign::TickSeconds);
		Campaign.AdvanceTicks(1);
		bChanged |= ProcessNewEvents();
		bChanged |= UpdateOutcome();
		if (IsPaused()) { ClockRemainder = 0.0; break; }
	}
	if (bChanged || OldTick / FPaxCampaign::EconomyPeriodTicks != Campaign.GetState().Tick / FPaxCampaign::EconomyPeriodTicks)
	{
		OnCampaignChanged.Broadcast();
	}
}

void UPaxCampaignSubsystem::AdvanceForTesting(double RealSeconds)
{
	AdvanceClock(RealSeconds);
}

void UPaxCampaignSubsystem::SetAiAggression(int32 Value)
{
	AiAggression = FMath::Clamp(Value, 0, 2);
	Campaign.SetAiAggression(AiAggression);
	OnCampaignChanged.Broadcast();
}

void UPaxCampaignSubsystem::AccumulateAutosave(double RealSeconds)
{
	if (!HasActiveGame() || HasEnded() || IsNetworkClient() || IsPaused() || bHostTravelPending
		|| !IsNetworkSynchronized() || !FMath::IsFinite(RealSeconds) || RealSeconds <= 0.0) { return; }
	AutosaveElapsed += RealSeconds;
	if (AutosaveElapsed >= AutosaveIntervalSeconds)
	{
		AutosaveElapsed = 0.0;
		SaveAutosave();
	}
}

bool UPaxCampaignSubsystem::TickCampaign(float RealSeconds)
{
	UWorld* World = GetWorld();
	if (bAuxiliaryModeActive || !PaxCampaignFlow::IsEnabled(World)) { return true; }
	if (bHostTravelPending && World->GetNetMode() == NM_ListenServer)
	{
		bHostTravelPending = false; NetworkStatus = TEXT("LAN-Host bereit"); OnCampaignChanged.Broadcast();
	}
#if PLATFORM_WINDOWS && !UE_BUILD_SHIPPING
	if (!bPlaythroughControlsClock)
#endif
	{
		// A long frame (start hitch, sleep/resume) must not become one huge
		// synchronous tick loop on the game thread.
		AdvanceClock(FMath::Clamp<double>(RealSeconds, 0.0, 0.25));
	}
	AccumulateAutosave(FMath::Clamp<double>(RealSeconds, 0.0, 0.25));
	ClockNotificationElapsed += RealSeconds;
	if (ClockNotificationElapsed >= 0.25) { ClockNotificationElapsed = 0.0; OnClockChanged.Broadcast(); }
	NetworkPublishElapsed += RealSeconds;
	if (NetworkPublishElapsed >= 0.5) { NetworkPublishElapsed = 0.0; PublishNetworkSnapshot(); }
	if (World->GetNetMode() == NM_ListenServer || World->GetNetMode() == NM_DedicatedServer)
	{
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			if (APaxGalaxyPlayerController* PC = Cast<APaxGalaxyPlayerController>(It->Get()); PC && !PC->IsLocalController())
			{
				PC->PumpCampaignNetwork(RealSeconds);
			}
		}
	}
	return true;
}

void UPaxCampaignSubsystem::NotifyReplaced()
{
	UpdateOutcome();
	LastObservedEvent = Campaign.GetState().NextEventSequence > 0 ? Campaign.GetState().NextEventSequence - 1 : 0;
	OnCampaignReplaced.Broadcast(); OnCampaignChanged.Broadcast(); OnClockChanged.Broadcast();
}
