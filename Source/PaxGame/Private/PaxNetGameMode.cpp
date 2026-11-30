#include "PaxNetGameMode.h"

#include "Engine/GameInstance.h"
#include "UObject/Package.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/GameStateBase.h"
#include "Blueprint/UserWidget.h"
#include "Logging/LogMacros.h"

#include "PaxNetPlayerState.h"
#include "PaxNetSessionWidget.h"
#include "Blueprint/UserWidget.h"
#include "PaxSession.h"
#include "PaxNetLibrary.h"

APaxNetGameMode::APaxNetGameMode()
{
	// Task 3 (M6): LAN nutzt den Standard-PlayerController (Eingabe ist nicht
	// netzwerkspezifisch); PlayerStateClass erhaelt Fraktion + Host-Flag.
	PlayerStateClass = APaxNetPlayerState::StaticClass();
	DefaultPawnClass = nullptr;
}

void APaxNetGameMode::BeginPlay()
{
	Super::BeginPlay();
	InitNet();
}

void APaxNetGameMode::InitNet()
{
	Session = EnsureSession();
	if (Session == nullptr)
	{
		UE_LOG(LogTemp, Warning, TEXT("PaxNet: keine Session - LAN-Modus ohne Zustand"));
		return;
	}

	// Host-PlayerState markieren (erster PlayerController = Host).
	if (APlayerController* PC = GetWorld() != nullptr ? GetWorld()->GetFirstPlayerController() : nullptr)
	{
		if (APaxNetPlayerState* PS = Cast<APaxNetPlayerState>(PC->PlayerState))
		{
			PS->SetHostFlag(true);
			PS->SetFaction(0);
		}
	}

	BuildNetWidget(GetWorld() != nullptr ? GetWorld()->GetFirstPlayerController() : nullptr);

	// Host pusht initial, damit Gaste den Grundzustand sehen.
	if (SnapshotPushCount == 0)
	{
		PushSnapshot();
	}

	UE_LOG(LogTemp, Log, TEXT("PaxNet: GameMode gestartet (Host-Autoritaet %d, Zyklus %d)"),
		IsHostAuthority() ? 1 : 0, Session->GetCycle());
}

UPaxSessionSubsystem* APaxNetGameMode::EnsureSession()
{
	if (Session == nullptr)
	{
		if (UGameInstance* GameInstance = GetGameInstance())
		{
			Session = GameInstance->GetSubsystem<UPaxSessionSubsystem>();
		}
	}

	if (Session == nullptr)
	{
		UGameInstance* FallbackGameInstance = NewObject<UGameInstance>(GetTransientPackage());
		Session = NewObject<UPaxSessionSubsystem>(FallbackGameInstance);
		UE_LOG(LogTemp, Log, TEXT("PaxNet: Session als Fallback-Subsystem erzeugt"));
	}

	if (Session->GetState().Factions.size() < 2u)
	{
		Session->StartNewGame(42, 0);
	}

	return Session;
}

bool APaxNetGameMode::IsHostAuthority() const
{
	// Autoritaet hat der Server (Standalone/Listen-Server) immer.
	return GetLocalRole() == ROLE_Authority;
}

int32 APaxNetGameMode::GetRequestingFactionId() const
{
	// Gast-Befehle tragen die Fraktion im PlayerState; ohne PlayerState -1.
	for (APlayerState* PS : GameState->PlayerArray)
	{
		if (APaxNetPlayerState* NetPS = Cast<APaxNetPlayerState>(PS))
		{
			return NetPS->GetFactionId();
		}
	}
	return -1;
}

APaxNetPlayerState* APaxNetGameMode::GetHostPlayerState() const
{
	if (GameState == nullptr)
	{
		return nullptr;
	}
	for (APlayerState* PS : GameState->PlayerArray)
	{
		if (APaxNetPlayerState* NetPS = Cast<APaxNetPlayerState>(PS))
		{
			if (NetPS->IsHostPlayer())
			{
				return NetPS;
			}
		}
	}
	return nullptr;
}

void APaxNetGameMode::PushSnapshot()
{
	if (Session == nullptr)
	{
		return;
	}

	LastSnapshot = UPaxNetLibrary::ToSnapshot(Session->GetState());
	LastSnapshot.HostPlayerIndex = 0;
	LastSnapshot.ActiveFactionId = Session->GetPlayerFactionId();

	SnapshotPushCount++;
	UE_LOG(LogTemp, Log, TEXT("PaxNet: host pushed snapshot (Zyklus %d, %d Flotten)"),
		LastSnapshot.Cycle, LastSnapshot.Fleets.size());

	// Im Netzwerk an alle Gaste verteilen; standalone ist das ein No-Op.
	MulticastPushSnapshotBytes(TArray<uint8>());
}

void APaxNetGameMode::BuildNetWidget(APlayerController* PC)
{
	if (PC == nullptr)
	{
		return;
	}

	NetWidget = CreateWidget<UPaxNetSessionWidget>(PC, UPaxNetSessionWidget::StaticClass());
	if (NetWidget != nullptr)
	{
		NetWidget->AddToViewport(20);
		UE_LOG(LogTemp, Log, TEXT("PaxNet: Verbindungs-UI eingeblendet"));
	}
}

void APaxNetGameMode::MulticastPushSnapshotBytes_Implementation(const TArray<uint8>& SnapshotBytes)
{
	// Empfaenger: alle Gaste (Clients). Auf dem Host ein Log.
	UE_LOG(LogTemp, Verbose, TEXT("PaxNet: MulticastPushSnapshotBytes (%d Bytes)"), SnapshotBytes.Num());
}

void APaxNetGameMode::MulticastPushCombat_Implementation(int32 RoundCount)
{
	// Gaste spielen das Protokoll als 3D-Sequenz ab.
	UE_LOG(LogTemp, Verbose, TEXT("PaxNet: MulticastPushCombat (%d Runden)"), RoundCount);
}

// --- Server-RPCs -----------------------------------------------------------

void APaxNetGameMode::ServerEndCycle_Implementation()
{
	if (!IsHostAuthority())
	{
		return;
	}
	if (Session == nullptr)
	{
		return;
	}

	const int32 FactionId = GetRequestingFactionId();
	const FPaxNetSnapshot Snapshot = UPaxNetLibrary::ToSnapshot(Session->GetState());
	if (!UPaxNetLibrary::ValidateCommand(Snapshot, FPaxNetSnapshot::Cmd_EndCycle, FactionId, -1))
	{
		UE_LOG(LogTemp, Warning, TEXT("PaxNet: EndCycle von Fraktion %d abgelehnt"), FactionId);
		return;
	}

	Session->EndCycle();
	PushSnapshot();
}

bool APaxNetGameMode::ServerEndCycle_Validate()
{
	return true;
}

void APaxNetGameMode::ServerBuild_Implementation(int32 SystemId, int32 BuildingTypeId)
{
	if (!IsHostAuthority())
	{
		return;
	}
	if (Session == nullptr)
	{
		return;
	}

	const int32 FactionId = GetRequestingFactionId();
	const FPaxNetSnapshot Snapshot = UPaxNetLibrary::ToSnapshot(Session->GetState());
	if (!UPaxNetLibrary::ValidateCommand(Snapshot, FPaxNetSnapshot::Cmd_Build, FactionId, -1))
	{
		UE_LOG(LogTemp, Warning, TEXT("PaxNet: Build von Fraktion %d abgelehnt"), FactionId);
		return;
	}

	if (Session->Build(SystemId, BuildingTypeId))
	{
		PushSnapshot();
	}
}

bool APaxNetGameMode::ServerBuild_Validate(int32 SystemId, int32 BuildingTypeId)
{
	return true;
}

void APaxNetGameMode::ServerChooseResearch_Implementation(int32 PathId, int32 DecisionId)
{
	if (!IsHostAuthority())
	{
		return;
	}
	if (Session == nullptr)
	{
		return;
	}

	const int32 FactionId = GetRequestingFactionId();
	const FPaxNetSnapshot Snapshot = UPaxNetLibrary::ToSnapshot(Session->GetState());
	if (!UPaxNetLibrary::ValidateCommand(Snapshot, FPaxNetSnapshot::Cmd_ChooseResearch, FactionId, -1))
	{
		UE_LOG(LogTemp, Warning, TEXT("PaxNet: Forschung von Fraktion %d abgelehnt"), FactionId);
		return;
	}

	if (Session->ChooseResearch(PathId, DecisionId))
	{
		PushSnapshot();
	}
}

bool APaxNetGameMode::ServerChooseResearch_Validate(int32 PathId, int32 DecisionId)
{
	return true;
}

void APaxNetGameMode::ServerSetDesign_Implementation(int32 HullClassId, const TArray<int32>& ModuleIds)
{
	if (!IsHostAuthority())
	{
		return;
	}
	if (Session == nullptr)
	{
		return;
	}

	const int32 FactionId = GetRequestingFactionId();
	const FPaxNetSnapshot Snapshot = UPaxNetLibrary::ToSnapshot(Session->GetState());
	if (!UPaxNetLibrary::ValidateCommand(Snapshot, FPaxNetSnapshot::Cmd_SetDesign, FactionId, -1))
	{
		UE_LOG(LogTemp, Warning, TEXT("PaxNet: Design von Fraktion %d abgelehnt"), FactionId);
		return;
	}

	if (Session->SetDesign(HullClassId, ModuleIds))
	{
		PushSnapshot();
	}
}

bool APaxNetGameMode::ServerSetDesign_Validate(int32 HullClassId, const TArray<int32>& ModuleIds)
{
	return true;
}

void APaxNetGameMode::ServerDiplomacy_Implementation(int32 Action, int32 FactionB, int32 Value)
{
	if (!IsHostAuthority())
	{
		return;
	}
	if (Session == nullptr)
	{
		return;
	}

	const int32 FactionId = GetRequestingFactionId();
	const FPaxNetSnapshot Snapshot = UPaxNetLibrary::ToSnapshot(Session->GetState());
	if (!UPaxNetLibrary::ValidateCommand(Snapshot, FPaxNetSnapshot::Cmd_Diplomacy, FactionId, FactionB))
	{
		UE_LOG(LogTemp, Warning, TEXT("PaxNet: Diplomatie von Fraktion %d abgelehnt"), FactionId);
		return;
	}

	if (Session->DiplomacyAction(Action, FactionB, Value))
	{
		PushSnapshot();
	}
}

bool APaxNetGameMode::ServerDiplomacy_Validate(int32 Action, int32 FactionB, int32 Value)
{
	return true;
}

void APaxNetGameMode::ServerBattle_Implementation(int32 PlayerTactic)
{
	if (!IsHostAuthority())
	{
		return;
	}
	if (Session == nullptr)
	{
		return;
	}

	const int32 FactionId = GetRequestingFactionId();
	const FPaxNetSnapshot Snapshot = UPaxNetLibrary::ToSnapshot(Session->GetState());
	if (!UPaxNetLibrary::ValidateCommand(Snapshot, FPaxNetSnapshot::Cmd_Battle, FactionId, 1 - FactionId))
	{
		UE_LOG(LogTemp, Warning, TEXT("PaxNet: Gefecht von Fraktion %d abgelehnt"), FactionId);
		return;
	}

	// Host rechnet das Gefecht und pusht Ergebnis + Snapshot.
	FPaxGameState& State = Session->GetMutableState();
	const int32 EnemyFaction = (FactionId == 0) ? 1 : 0;
	const FSimCombatResult Result = State.ResolveBattle(0, FactionId, EnemyFaction, PlayerTactic, 2);
	MulticastPushCombat(static_cast<int32>(Result.Rounds.size()));
	PushSnapshot();
}

bool APaxNetGameMode::ServerBattle_Validate(int32 PlayerTactic)
{
	return true;
}