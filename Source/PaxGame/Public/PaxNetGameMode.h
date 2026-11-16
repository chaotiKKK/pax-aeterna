#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"

#include "FPaxNetTypes.h"


#include "PaxNetGameMode.generated.h"

class APaxGalaxyMapActor;
class APlayerController;
class UPaxSessionSubsystem;
class APaxNetPlayerState;
struct FPaxNetSnapshot;
class UPaxNetSessionWidget;

/**
 * Task 3 (M6): LAN-Gamemode (Host-autoritativ).
 *
 * Der Host (Listen-Server) besitzt den echten `FPaxGameState`, validiert Befehle
 * der Gaste und pusht Snapshots per Multicast. Gaste schicken nur Befehle
 * (`Server*`-RPCs) und wenden Snapshots an (`ApplySnapshot`).
 *
 * Standalone (kein Netzwerk) verhaelt sich der Mode wie ein Host mit einem
 * Spieler - so bleiben Automation-Tests ohne zweiten Prozess gruen.
 */
UCLASS()
class PAXGAME_API APaxNetGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	APaxNetGameMode();

	virtual void BeginPlay() override;

	/** Task 3 (M6): Session + PlayerState + Snapshot initialisieren (idempotent). */
	void InitNet();

	// --- RPCs: Client -> Server (Gast schickt Befehle) ---
	UFUNCTION(Server, Reliable, WithValidation)
	void ServerEndCycle();

	UFUNCTION(Server, Reliable, WithValidation)
	void ServerBuild(int32 SystemId, int32 BuildingTypeId);

	UFUNCTION(Server, Reliable, WithValidation)
	void ServerChooseResearch(int32 PathId, int32 DecisionId);

	UFUNCTION(Server, Reliable, WithValidation)
	void ServerSetDesign(int32 HullClassId, const TArray<int32>& ModuleIds);

	UFUNCTION(Server, Reliable, WithValidation)
	void ServerDiplomacy(int32 Action, int32 FactionB, int32 Value);

	UFUNCTION(Server, Reliable, WithValidation)
	void ServerBattle(int32 PlayerTactic);

	// --- RPCs: Server -> Clients (Host verteilt Snapshots) ---
	// Snapshots reisen als serialisierte Bytes (FArrayProperty) - struct-Parameter
	// sind keine USTRUCT und koennen nicht direkt im RPC stehen.
	UFUNCTION(NetMulticast, Reliable)
	void MulticastPushSnapshotBytes(const TArray<uint8>& SnapshotBytes);

	UFUNCTION(NetMulticast, Reliable)
	void MulticastPushCombat(int32 RoundCount);

	/** True, wenn dieser GameMode Autoritaet hat (Standalone/Listen-Server). */
	UFUNCTION(BlueprintCallable, Category = "Pax|Net")
	bool IsHostAuthority() const;

	/** Host: Snapshot aus dem Session-State bauen und an alle verteilen. */
	void PushSnapshot();

	/** Session (Host-Autoritaet). */
	UPaxSessionSubsystem* GetSession() const { return Session; }

	/** Letzter gepushter Snapshot (Tests/Debug). */
	const FPaxNetSnapshot& GetLastSnapshot() const { return LastSnapshot; }

	/** Anzahl empfangener Snapshots (Tests). */
	int32 GetSnapshotPushCount() const { return SnapshotPushCount; }

protected:
	/** Session aus GameInstance holen oder Fallback (idempotent). */
	UPaxSessionSubsystem* EnsureSession();

	/** Fraktion des anfragenden Spielers (PlayerState), -1 wenn unbekannt. */
	int32 GetRequestingFactionId() const;

	/** Host-PlayerState (erster PlayerState mit bIsHost), null wenn keiner. */
	APaxNetPlayerState* GetHostPlayerState() const;

	/** Baut das Start-/Verbindungs-Widget ein (Task 4). */
	void BuildNetWidget(APlayerController* PC);

	UPROPERTY()
	TObjectPtr<UPaxSessionSubsystem> Session;

	// NetWidget (Task 4) kommt spaeter als eigenes UCLASS - hier nur ein Handle.
	UPROPERTY()
	TObjectPtr<UUserWidget> NetWidget;

	/** Zuletzt gepushter Snapshot (Referenz fuer Tests). */
	FPaxNetSnapshot LastSnapshot;

	/** Anzahl Multicast-Pushes (Tests). */
	int32 SnapshotPushCount = 0;
};