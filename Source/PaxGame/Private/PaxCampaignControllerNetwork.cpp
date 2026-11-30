#include "PaxGalaxyPlayerController.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "Net/UnrealNetwork.h"
#include "PaxCampaignSubsystem.h"
#include "PaxGameAudioSubsystem.h"

namespace
{
	constexpr int32 ChunkBytes = 1024;
	constexpr int32 MaxPacketBytes = 2 * 1024 * 1024 + 4096;
}

void APaxGalaxyPlayerController::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(APaxGalaxyPlayerController, CampaignEmpireId);
}

void APaxGalaxyPlayerController::SetCampaignEmpire(int32 EmpireId)
{
	if (!HasAuthority() || EmpireId < 0 || EmpireId > 1) { return; }
	CampaignEmpireId = EmpireId;
	ClientCampaignIdentity(EmpireId);
	ForceNetUpdate();
}

void APaxGalaxyPlayerController::OnRep_CampaignEmpire()
{
	if (IsLocalController())
	{
		if (UPaxCampaignSubsystem* Session = CampaignSession()) { Session->SetLocalEmpireId(CampaignEmpireId); }
	}
}

void APaxGalaxyPlayerController::ClientCampaignIdentity_Implementation(int32 EmpireId)
{
	if (EmpireId < 0 || EmpireId > 1) { return; }
	CampaignEmpireId = EmpireId;
	OnRep_CampaignEmpire();
	if (HasActorBegunPlay() && IsLocalController()) { EnsureCampaignShell(); }
}

bool APaxGalaxyPlayerController::AllowNetworkRequest()
{
	const double Now = FPlatformTime::Seconds();
	if (Now - RequestWindowTime >= 1.0) { RequestWindowTime = Now; RequestsInWindow = 0; }
	return ++RequestsInWindow <= 32;
}

void APaxGalaxyPlayerController::SendCampaignCommand(const FPaxCampaignCommand& Command)
{
	UPaxCampaignSubsystem* Session = CampaignSession();
	const auto Wire = FPaxCampaignNetCommand::FromDomain(Command, Session ? Session->GetPresentationGeneration() : 0);
    if (Wire.IsWellFormed())
    {
        if(IsLocalController()&&GetNetMode()==NM_Client){if(auto* Audio=UPaxGameAudioSubsystem::Get(this)){Audio->MarkRemoteCommandPending();}}
        ServerCampaignCommand(Wire);
    }
    else
    {
        // A local wire-validation error is not a host acknowledgement and must
        // not consume the audio token of another command already in flight.
        if(Session){Session->ReceiveCommandResult(false,TEXT("Der Befehl enthält ungültige Daten."));}
        if(IsLocalController()){PublishOrderResult(false);}
    }
}

void APaxGalaxyPlayerController::ServerCampaignCommand_Implementation(FPaxCampaignNetCommand Command)
{
	if (!IsCampaignMode() || !AllowNetworkRequest() || !Command.IsWellFormed())
	{
		ClientCampaignResult(false, TEXT("Der Befehl wurde abgewiesen.")); return;
	}
	UPaxCampaignSubsystem* Session = CampaignSession();
	if (!Session) { ClientCampaignResult(false, TEXT("Die Kampagne ist noch nicht bereit.")); return; }
	if (!Command.IsForCampaignGeneration(Session->GetPresentationGeneration()))
	{
		ClientCampaignResult(false, TEXT("Der Befehl gehört zu einem früheren Spielstand."));
		return;
	}
	const FPaxCampaignResult Result = Session->ApplyAuthorityCommand(Command.ToDomain(CampaignEmpireId), CampaignEmpireId);
	ClientCampaignResult(Result.Ok(), UTF8_TO_TCHAR(Result.Message.c_str()));
	UE_LOG(LogTemp, Display, TEXT("PaxCampaign server command empire=%d kind=%d accepted=%d hash=%llu"),
		CampaignEmpireId, Command.Kind, Result.Ok(), Session->GetCampaign()->StateHash());
}

void APaxGalaxyPlayerController::RequestCampaignPause(bool bPaused)
{
	ServerCampaignPause(bPaused);
}

void APaxGalaxyPlayerController::ServerCampaignPause_Implementation(bool bPaused)
{
	if (!IsCampaignMode() || !AllowNetworkRequest()) { return; }
	if (UPaxCampaignSubsystem* Session = CampaignSession()) { Session->SetAuthorityPause(bPaused); }
}

void APaxGalaxyPlayerController::ClientCampaignResult_Implementation(bool bSuccess, const FString& Message)
{
	if (UPaxCampaignSubsystem* Session = CampaignSession()) { Session->ReceiveCommandResult(bSuccess, Message); }
    if(IsLocalController()&&GetNetMode()==NM_Client)
    {if(auto* Audio=UPaxGameAudioSubsystem::Get(this)){Audio->ConfirmRemoteCommandResult(bSuccess);}}
}

void APaxGalaxyPlayerController::SendCampaignSnapshot(const TArray<uint8>& Bytes)
{
	if (!HasAuthority() || IsLocalController() || Bytes.IsEmpty() || Bytes.Num() > MaxPacketBytes) { return; }
	if (Bytes == LastSentSnapshot || Bytes == OutgoingSnapshot || Bytes == NextOutgoingSnapshot) { return; }
	if (OutgoingSnapshot.IsEmpty())
	{
		OutgoingSnapshot = Bytes; OutgoingChunkIndex = 0; ++OutgoingTransferId;
	}
	else { NextOutgoingSnapshot = Bytes; } // Keep only the newest pending state.
}

void APaxGalaxyPlayerController::PumpCampaignNetwork(float DeltaTime)
{
	if (!HasAuthority() || IsLocalController() || OutgoingSnapshot.IsEmpty()) { return; }
	OutgoingByteBudget = FMath::Min(8192.0, OutgoingByteBudget + FMath::Max(0.0f, DeltaTime) * 64000.0);
	int32 Sent = 0;
	while (!OutgoingSnapshot.IsEmpty() && Sent < 8)
	{
		const int32 Offset = OutgoingChunkIndex * ChunkBytes;
		const int32 Count = FMath::Min(ChunkBytes, OutgoingSnapshot.Num() - Offset);
		if (Count <= 0 || OutgoingByteBudget < Count) { break; }
		TArray<uint8> Chunk; Chunk.Append(OutgoingSnapshot.GetData() + Offset, Count);
		const int32 Chunks = (OutgoingSnapshot.Num() + ChunkBytes - 1) / ChunkBytes;
		ClientCampaignSnapshotChunk(OutgoingTransferId, OutgoingChunkIndex, Chunks, OutgoingSnapshot.Num(), Chunk);
		OutgoingByteBudget -= Count; ++OutgoingChunkIndex; ++Sent;
		if (OutgoingChunkIndex == Chunks)
		{
			LastSentSnapshot = MoveTemp(OutgoingSnapshot);
			OutgoingSnapshot = MoveTemp(NextOutgoingSnapshot); NextOutgoingSnapshot.Reset();
			OutgoingChunkIndex = 0;
			if (!OutgoingSnapshot.IsEmpty()) { ++OutgoingTransferId; }
		}
	}
}

void APaxGalaxyPlayerController::ClientCampaignSnapshotChunk_Implementation(int32 TransferId, int32 ChunkIndex,
	int32 ChunkCount, int32 TotalBytes, const TArray<uint8>& Bytes)
{
	if (HasAuthority() || !IsLocalController() || TransferId <= LastCompletedTransferId || TotalBytes < 16
		|| TotalBytes > MaxPacketBytes || ChunkCount != (TotalBytes + ChunkBytes - 1) / ChunkBytes
		|| ChunkIndex < 0 || ChunkIndex >= ChunkCount || Bytes.Num() != FMath::Min(ChunkBytes, TotalBytes - ChunkIndex * ChunkBytes)) { return; }
	if (TransferId != IncomingTransferId)
	{
		if (TransferId < IncomingTransferId) { return; }
		IncomingTransferId = TransferId; IncomingChunkCount = ChunkCount; IncomingTotalBytes = TotalBytes;
		IncomingSnapshot.SetNumUninitialized(TotalBytes); IncomingChunks.Init(false, ChunkCount);
	}
	if (IncomingChunkCount != ChunkCount || IncomingTotalBytes != TotalBytes || IncomingChunks[ChunkIndex]) { return; }
	FMemory::Memcpy(IncomingSnapshot.GetData() + ChunkIndex * ChunkBytes, Bytes.GetData(), Bytes.Num());
	IncomingChunks[ChunkIndex] = true;
	int32 Received = 0;
	for (int32 Index = 0; Index < IncomingChunks.Num(); ++Index) { if (IncomingChunks[Index]) { ++Received; } }
	if (Received != IncomingChunkCount) { return; }
	if (UPaxCampaignSubsystem* Session = CampaignSession())
	{
		if (!Session->ApplyNetworkSnapshot(IncomingSnapshot))
		{
			Session->ReceiveCommandResult(false, TEXT("Ein ungültiger Kampagnenzustand wurde zurückgewiesen."));
		}
	}
	LastCompletedTransferId = TransferId;
	IncomingSnapshot.Reset(); IncomingChunks.Empty(); IncomingChunkCount = IncomingTotalBytes = 0;
}
