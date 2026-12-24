#include "PaxCampaignSubsystem.h"
#include "PaxCampaignNetCommand.h"
#include "PaxLanRequestedMode.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Compression.h"
#include "Misc/Crc.h"
#include "PaxGalaxyPlayerController.h"

namespace
{
	bool IsRangeTactic(const FPaxCampaignNetCommand& Command)
	{
		return Command.Kind == static_cast<int32>(EPaxCampaignCommandKind::Tactic)
			&& Command.Tactic == static_cast<int32>(EPaxCampaignTactic::KeepRange);
	}

	bool IsEscort(const FPaxCampaignNetCommand& Command)
	{
		return Command.Kind == static_cast<int32>(EPaxCampaignCommandKind::EscortShip);
	}

	bool IsAssaultCease(const FPaxCampaignNetCommand& Command)
	{
		return Command.Kind == static_cast<int32>(EPaxCampaignCommandKind::CeasePlanetAssault);
	}
}

FPaxCampaignNetCommand FPaxCampaignNetCommand::FromDomain(const FPaxCampaignCommand& C, uint64 Generation)
{
	FPaxCampaignNetCommand N;
	N.Kind = static_cast<int32>(C.Kind); N.PlanetId = C.PlanetId; N.DefinitionId = C.DefinitionId;
	N.DesignId = C.DesignId; N.Revision = C.Revision; N.ShipId = C.ShipId;
	N.DestinationSystemId = C.DestinationSystemId; N.TargetShipId = C.TargetShipId;
	N.X = C.X; N.Y = C.Y; N.Name = UTF8_TO_TCHAR(C.Name.c_str()); N.HullId = C.HullId; N.CoreId = C.CoreId;
	N.Tactic = static_cast<int32>(C.Tactic); N.BattleId = C.BattleId;
	for (int32 Id : C.ModuleIds) { N.ModuleIds.Add(Id); }
	for (int32 Id : C.ShipIds) { N.ShipIds.Add(Id); }
	for (int32 Id : C.WaypointSystemIds) { N.WaypointSystemIds.Add(Id); }
	if (N.IsFleetRoute() || IsRangeTactic(N) || IsAssaultCease(N) || IsEscort(N)) { N.CampaignGeneration = Generation; }
	return N;
}

FPaxCampaignCommand FPaxCampaignNetCommand::ToDomain(int32 AssignedEmpireId) const
{
	FPaxCampaignCommand C;
	C.Kind = static_cast<EPaxCampaignCommandKind>(Kind); C.EmpireId = AssignedEmpireId;
	C.PlanetId = PlanetId; C.DefinitionId = DefinitionId; C.DesignId = DesignId; C.Revision = Revision;
	C.ShipId = ShipId; C.DestinationSystemId = DestinationSystemId; C.TargetShipId = TargetShipId;
	C.X = X; C.Y = Y; C.Name = TCHAR_TO_UTF8(*Name); C.HullId = HullId; C.CoreId = CoreId;
	C.Tactic = static_cast<EPaxCampaignTactic>(Tactic); C.BattleId = BattleId;
	for (int32 Id : ModuleIds) { C.ModuleIds.push_back(Id); }
	for (int32 Id : ShipIds) { C.ShipIds.push_back(Id); }
	for (int32 Id : WaypointSystemIds) { C.WaypointSystemIds.push_back(Id); }
	return C;
}

bool FPaxCampaignNetCommand::IsFleetRoute() const
{
	return Kind >= static_cast<int32>(EPaxCampaignCommandKind::FleetRouteSet)
		&& Kind <= static_cast<int32>(EPaxCampaignCommandKind::FleetRouteCancel);
}

bool FPaxCampaignNetCommand::IsForCampaignGeneration(uint64 AuthorityGeneration) const
{
	return (!IsFleetRoute() && !IsRangeTactic(*this) && !IsAssaultCease(*this) && !IsEscort(*this))
		|| (CampaignGeneration != 0 && CampaignGeneration == AuthorityGeneration);
}

bool FPaxCampaignNetCommand::IsWellFormed() const
{
	if (Kind < 0 || (Kind > static_cast<int32>(EPaxCampaignCommandKind::EscortShip)
		&& Kind != static_cast<int32>(EPaxCampaignCommandKind::AutoResolve)
		&& Kind != static_cast<int32>(EPaxCampaignCommandKind::DecisionEvent)
		&& Kind != static_cast<int32>(EPaxCampaignCommandKind::CancelJob)
		&& Kind != static_cast<int32>(EPaxCampaignCommandKind::ColonyAutoBuild)
		&& Kind != static_cast<int32>(EPaxCampaignCommandKind::Discovery)
		&& Kind != static_cast<int32>(EPaxCampaignCommandKind::AutoExplore)
		&& Kind != static_cast<int32>(EPaxCampaignCommandKind::ColonyAutoBuildFocus))
		|| Tactic < 0 || (Tactic > static_cast<int32>(EPaxCampaignTactic::Shield) && !IsRangeTactic(*this))
		|| Name.Len() > 64 || ModuleIds.Num() > 64
		|| ShipIds.Num() > FPaxCampaign::MaxCommandShips
		|| WaypointSystemIds.Num() > FPaxCampaign::MaxFleetRouteWaypoints
		|| FMath::Abs(int64(X)) > 100000 || FMath::Abs(int64(Y)) > 100000) { return false; }
	for (int32 Id : {PlanetId, DefinitionId, DesignId, Revision, ShipId, DestinationSystemId, TargetShipId, HullId, CoreId, BattleId})
	{
		if (Id < 0 || Id > 1000000000) { return false; }
	}
	if (Kind == static_cast<int32>(EPaxCampaignCommandKind::Salvage) &&
		(ShipId == 0 || DestinationSystemId == 0 || !ShipIds.IsEmpty()
		|| (DefinitionId != static_cast<int32>(EPaxSalvageChoice::Materials) && DefinitionId != static_cast<int32>(EPaxSalvageChoice::Research))))
	{
		return false;
	}
	if (Kind == static_cast<int32>(EPaxCampaignCommandKind::Discovery) &&
		(ShipId == 0 || DestinationSystemId == 0 || !ShipIds.IsEmpty()
		|| (DefinitionId != static_cast<int32>(EPaxDiscoveryChoice::SensorData) && DefinitionId != static_cast<int32>(EPaxDiscoveryChoice::Materials))))
	{
		return false;
	}
	if (IsFleetRoute())
	{
		if (CampaignGeneration == 0 || DefinitionId < 1 || DefinitionId > 9 || PlanetId || ShipId
			|| DestinationSystemId || TargetShipId || X || Y || DesignId || Revision || !ModuleIds.IsEmpty()
			|| !Name.IsEmpty() || HullId != 2 || CoreId != 6 || Tactic != 0) { return false; }
		const bool bSet = Kind == static_cast<int32>(EPaxCampaignCommandKind::FleetRouteSet);
		if (bSet ? ShipIds.IsEmpty() || WaypointSystemIds.Num() < 2 : !ShipIds.IsEmpty() || !WaypointSystemIds.IsEmpty())
		{
			return false;
		}
		int32 Previous = 0;
		for (int32 SystemId : WaypointSystemIds)
		{
			if (SystemId <= 0 || SystemId >= 1000000000 || SystemId == Previous) { return false; }
			Previous = SystemId;
		}
	}
	else
	{
		const bool bRangeTactic = IsRangeTactic(*this);
		const bool bAssaultCease = IsAssaultCease(*this);
		const bool bRequiresIndividualShip = bRangeTactic || bAssaultCease || IsEscort(*this);
		if (!WaypointSystemIds.IsEmpty() || ((CampaignGeneration != 0) != bRequiresIndividualShip)
			|| (bRequiresIndividualShip && (ShipId == 0 || !ShipIds.IsEmpty()))) { return false; }
        if (IsEscort(*this) && (DefinitionId == 0 || PlanetId || DesignId || Revision || DestinationSystemId
            || X || Y || !Name.IsEmpty() || !ModuleIds.IsEmpty() || HullId != 2 || CoreId != 6 || Tactic != 0)) { return false; }
		if (bAssaultCease && (PlanetId == 0 || DefinitionId || DesignId || Revision || DestinationSystemId
			|| TargetShipId || X || Y || !Name.IsEmpty() || !ModuleIds.IsEmpty()
			|| HullId != 2 || CoreId != 6 || Tactic != 0)) { return false; }
		if (Kind == static_cast<int32>(EPaxCampaignCommandKind::AutoResolve)
			&& (BattleId <= 0 || PlanetId || DefinitionId || DesignId || Revision || ShipId
				|| DestinationSystemId || TargetShipId || X || Y || !Name.IsEmpty()
				|| !ModuleIds.IsEmpty() || !ShipIds.IsEmpty()
				|| HullId != 2 || CoreId != 6 || Tactic != 0)) { return false; }
		if (Kind == static_cast<int32>(EPaxCampaignCommandKind::DecisionEvent)
			&& (DefinitionId < 1 || DefinitionId > static_cast<int32>(FPaxCampaign::MaxDecisionEvents)
				|| Revision < 1 || Revision > 3 || PlanetId || DesignId || ShipId
				|| DestinationSystemId || TargetShipId || X || Y || !Name.IsEmpty()
				|| !ModuleIds.IsEmpty() || !ShipIds.IsEmpty() || BattleId
				|| HullId != 2 || CoreId != 6 || Tactic != 0)) { return false; }
		if (Kind == static_cast<int32>(EPaxCampaignCommandKind::CancelJob)
			&& (DefinitionId <= 0 || PlanetId || DesignId || Revision || ShipId
				|| DestinationSystemId || TargetShipId || X || Y || !Name.IsEmpty()
				|| !ModuleIds.IsEmpty() || !ShipIds.IsEmpty() || BattleId
				|| HullId != 2 || CoreId != 6 || Tactic != 0)) { return false; }
		if (Kind == static_cast<int32>(EPaxCampaignCommandKind::ColonyAutoBuild)
			&& (PlanetId <= 0 || (DefinitionId != 0 && DefinitionId != 1) || DesignId || Revision || ShipId
				|| DestinationSystemId || TargetShipId || X || Y || !Name.IsEmpty()
				|| !ModuleIds.IsEmpty() || !ShipIds.IsEmpty() || BattleId
				|| HullId != 2 || CoreId != 6 || Tactic != 0)) { return false; }
		if (Kind == static_cast<int32>(EPaxCampaignCommandKind::AutoExplore)
			&& ((DefinitionId != 0 && DefinitionId != 1) || PlanetId || DesignId || Revision
				|| DestinationSystemId || TargetShipId || X || Y || !Name.IsEmpty()
				|| !ModuleIds.IsEmpty() || BattleId || HullId != 2 || CoreId != 6 || Tactic != 0
				|| ((ShipId == 0) == ShipIds.IsEmpty()))) { return false; }
		if (Kind == static_cast<int32>(EPaxCampaignCommandKind::ColonyAutoBuildFocus)
			&& (PlanetId <= 0 || DefinitionId > 4 || DesignId || Revision || ShipId
				|| DestinationSystemId || TargetShipId || X || Y || !Name.IsEmpty()
				|| !ModuleIds.IsEmpty() || !ShipIds.IsEmpty() || BattleId
				|| HullId != 2 || CoreId != 6 || Tactic != 0)) { return false; }
	}
	for (int32 Id : ModuleIds) { if (Id <= 0 || Id >= 1000000000) { return false; } }
	TSet<int32> UniqueShips;
	for (int32 Id : ShipIds)
	{
		if (Id <= 0 || Id >= 1000000000 || UniqueShips.Contains(Id)) { return false; }
		UniqueShips.Add(Id);
	}
	return true;
}

bool UPaxCampaignSubsystem::HostCampaign(const FPaxCampaignSetup& Setup)
{
	if (!GetWorld() || !GetWorld()->GetFirstPlayerController()) { LastError = TEXT("Ein lokaler Spieler wird benötigt."); return false; }
	if (!NewCampaign(Setup)) { return false; }
	bHostTravelPending = true;
	bUserPaused = true;
	NetworkStatus = TEXT("LAN-Host wird gestartet · bei Bedarf mit Fortsetzen beginnen");
	UGameplayStatics::OpenLevel(GetWorld(), FName(TEXT("/Game/Pax/Maps/Galaxy")), true, TEXT("listen"));
	return true;
}

bool UPaxCampaignSubsystem::JoinCampaign(const FString& Address)
{
	const FString Trimmed = Address.TrimStartAndEnd();
	if (Trimmed.IsEmpty() || Trimmed.Len() > 253)
	{
		LastError = TEXT("Bitte eine LAN-Adresse wie 192.168.1.10:7777 eingeben."); return false;
	}
	for (TCHAR Character : Trimmed)
	{
		if (!FChar::IsAlnum(Character) && Character != TEXT('.') && Character != TEXT('-') && Character != TEXT(':')
			&& Character != TEXT('_') && Character != TEXT('[') && Character != TEXT(']'))
		{
			LastError = TEXT("Die LAN-Adresse enthält ungültige Zeichen."); return false;
		}
	}
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC) { LastError = TEXT("Ein lokaler Spieler wird benötigt."); return false; }
	bNetworkClientSynchronized = false; bConnectionLost = false; bMenuPaused = true; LastError.Empty();
	NetworkStatus = TEXT("Verbinde mit ") + Trimmed;
	PC->ClientTravel(PaxLanRequestedMode::ForJoin(Trimmed,PaxLanRequestedMode::EMode::Campaign), TRAVEL_Absolute);
	OnCampaignChanged.Broadcast();
	return true;
}

void UPaxCampaignSubsystem::SetLocalEmpireId(int32 EmpireId)
{
	if (EmpireId < 0 || EmpireId > 1) { return; }
	PlayerEmpireId = EmpireId;
	UpdateOutcome();
	OnCampaignChanged.Broadcast();
}

void UPaxCampaignSubsystem::SetNetworkStatus(const FString& Status)
{
	NetworkStatus = Status;
	OnCampaignChanged.Broadcast();
}

void UPaxCampaignSubsystem::ReceiveCommandResult(bool bSuccess, const FString& Message)
{
	bCommandPending = false;
	LastError = bSuccess ? FString() : Message;
	OnCampaignChanged.Broadcast();
}

TArray<uint8> UPaxCampaignSubsystem::BuildNetworkSnapshot() const
{
	const TArray<uint8> Envelope = EncodeEnvelope(true);
	if (Envelope.IsEmpty()) { return {}; }
	const int32 Bound = FCompression::CompressMemoryBound(NAME_Zlib, Envelope.Num());
	if (Bound <= 0 || Bound > 2 * 1024 * 1024 + 4096) { return {}; }
	TArray<uint8> Packet; Packet.SetNumUninitialized(24 + Bound);
	Packet[0] = 'P'; Packet[1] = 'X'; Packet[2] = 'N'; Packet[3] = '2';
	const uint32 Length = Envelope.Num(), CRC = FCrc::MemCrc32(Envelope.GetData(), Envelope.Num());
	FMemory::Memcpy(Packet.GetData() + 4, &Length, 4); FMemory::Memcpy(Packet.GetData() + 8, &CRC, 4);
	int32 CompressedSize = Bound;
	if (!FCompression::CompressMemory(NAME_Zlib, Packet.GetData() + 24, CompressedSize, Envelope.GetData(), Envelope.Num())) { return {}; }
	FMemory::Memcpy(Packet.GetData() + 12, &CompressedSize, 4);
	FMemory::Memcpy(Packet.GetData() + 16, &CampaignGeneration, 8);
	Packet.SetNum(24 + CompressedSize);
	return Packet;
}

bool UPaxCampaignSubsystem::ApplyNetworkSnapshot(const TArray<uint8>& Bytes)
{
	if (!IsNetworkClient()) { LastError = TEXT("Netzwerkzustände sind nur für verbundene Clients bestimmt."); return false; }
	if (Bytes.Num() < 24 || Bytes.Num() > 2 * 1024 * 1024 + 4096
		|| Bytes[0] != 'P' || Bytes[1] != 'X' || Bytes[2] != 'N' || Bytes[3] != '2') { return false; }
	uint32 Length = 0, CRC = 0, CompressedSize = 0;
	uint64 Generation = 0;
	FMemory::Memcpy(&Length, Bytes.GetData() + 4, 4); FMemory::Memcpy(&CRC, Bytes.GetData() + 8, 4);
	FMemory::Memcpy(&CompressedSize, Bytes.GetData() + 12, 4);
	FMemory::Memcpy(&Generation, Bytes.GetData() + 16, 8);
	if (Generation == 0 || Length < 41 || Length > 2 * 1024 * 1024 + 1024 || CompressedSize != uint32(Bytes.Num() - 24)) { return false; }
	TArray<uint8> Envelope; Envelope.SetNumUninitialized(Length);
	if (!FCompression::UncompressMemory(NAME_Zlib, Envelope.GetData(), int64(Length), Bytes.GetData() + 24, int64(CompressedSize))
		|| FCrc::MemCrc32(Envelope.GetData(), Envelope.Num()) != CRC) { return false; }
	FPaxCampaign Candidate;
	std::vector<uint8_t> DomainPayload;
	double Rest; int32 Tempo; bool GlobalPause, Event; uint32 Mask; FString Reason;
	if (!DecodeEnvelope(Envelope, Candidate, Rest, Tempo, GlobalPause, Event, Mask, Reason, &DomainPayload)) { return false; }
	const bool bReplaced = !bNetworkClientSynchronized || !HasActiveGame()
		|| Generation != RemoteCampaignGeneration || Candidate.GetState().Tick < Campaign.GetState().Tick
		|| Campaign.GetState().Setup.Seed != Candidate.GetState().Setup.Seed
		|| Campaign.GetState().Setup.SystemCount != Candidate.GetState().Setup.SystemCount;
	const bool bDomainChanged = bReplaced || RemoteCampaignPayload != DomainPayload;
	const FString ConnectedStatus = TEXT("LAN · mit Host verbunden");
	const bool bClientStatusChanged = bConnectionLost || bCommandPending || !LastError.IsEmpty()
		|| NetworkStatus != ConnectedStatus || AutoPauseMask != Mask;
	// Clock and pause metadata can change without changing the campaign. Keep
	// the existing domain and controls for validated, byte-identical heartbeats.
	if (bDomainChanged)
	{
		Campaign = MoveTemp(Candidate);
		Campaign.SetPresentationOrbitScale(PresentationOrbitScale);
		RemoteCampaignPayload = MoveTemp(DomainPayload);
	}
	RemoteCampaignGeneration = Generation;
	ClockRemainder = Rest; Speed = Tempo; AutoPauseMask = Mask;
	bRemotePaused = GlobalPause; bUserPaused = bEventPaused = bDecisionEventPaused = bPeerDisconnected = false;
	EventPauseReason = Reason; bCommandPending = false;
	bNetworkClientSynchronized = true; LastError.Empty(); NetworkStatus = ConnectedStatus;
	bConnectionLost = false;
	LastObservedEvent = Campaign.GetState().NextEventSequence - 1;
	if (bReplaced) { bMenuPaused = false; NotifyReplaced(); }
	else
	{
		const bool bOutcomeChanged = UpdateOutcome();
		if (bDomainChanged || bClientStatusChanged || bOutcomeChanged) { OnCampaignChanged.Broadcast(); }
		OnClockChanged.Broadcast();
	}
	UE_LOG(LogTemp, Display, TEXT("PaxCampaign client snapshot empire=%d tick=%llu hash=%llu bytes=%d"),
		PlayerEmpireId, Campaign.GetState().Tick, Campaign.StateHash(), Bytes.Num());
	return true;
}

void UPaxCampaignSubsystem::SetRemoteEmpireConnected(int32 EmpireId, bool bConnected)
{
	if (IsNetworkClient() || EmpireId < 0 || EmpireId > 1) { return; }
	if (bConnected) { RemoteEmpires.Add(EmpireId); bPeerDisconnected = false; }
	else { RemoteEmpires.Remove(EmpireId); bPeerDisconnected = HasActiveGame() && !HasEnded(); }
	if (HasActiveGame() && !HasEnded()) { Campaign.SetEmpireAI(EmpireId, !bConnected); }
	NetworkStatus = bConnected ? TEXT("LAN · zwei Spieler verbunden") : TEXT("LAN · Verbindung getrennt");
	if (!bConnected && HasActiveGame())
	{
		bEventPaused = true;
		// Keep the mandatory decision-event reason until the answer; the disconnect pause
		// is restored by ProcessNewEvents as soon as the event is resolved.
		const bool bDecisionOpen = Campaign.FindOpenDecisionEvent() != nullptr && bDecisionEventPaused;
		if (!bDecisionOpen) { EventPauseReason = TEXT("Spielerverbindung getrennt"); }
	}
	OnCampaignChanged.Broadcast(); PublishNetworkSnapshot();
}

void UPaxCampaignSubsystem::SetAuthorityPause(bool bPaused)
{
	if (IsNetworkClient()) { return; }
	bUserPaused = bPaused;
	if (!bPaused) { bPlanningPausePending = false; }
	// A remote unpause request must not clear the host's mandatory decision event pause.
	const bool bDecisionOpen = HasActiveGame() && Campaign.FindOpenDecisionEvent() != nullptr;
	if (!bPaused && !bDecisionOpen) { bEventPaused = false; bDecisionEventPaused = false; EventPauseReason.Empty(); }
	OnClockChanged.Broadcast(); PublishNetworkSnapshot();
}

void UPaxCampaignSubsystem::SetAuthoritySpeed(int32 NewSpeed)
{
	if (!IsNetworkClient()) { SetSpeed(NewSpeed); }
}

void UPaxCampaignSubsystem::PublishNetworkSnapshot()
{
	UWorld* World = GetWorld();
	if (!World || !HasActiveGame() || World->GetNetMode() == NM_Standalone || IsNetworkClient()) { return; }
	const TArray<uint8> Bytes = BuildNetworkSnapshot();
	if (Bytes.IsEmpty()) { return; }
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		if (APaxGalaxyPlayerController* PC = Cast<APaxGalaxyPlayerController>(It->Get()); PC && !PC->IsLocalController())
		{
			PC->SendCampaignSnapshot(Bytes);
		}
	}
}
