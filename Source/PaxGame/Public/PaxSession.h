#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "FPaxGameState.h" // PaxSim

#include "PaxSession.generated.h"

/**
 * Session-Subsystem (Task 2/M4): haelt den Simulationszustand (FPaxGameState) und
 * bietet eine Fassade fuer HUD und GameMode. Engine-freie Regeln bleiben in PaxSim,
 * dieses Subsystem bindet sie an UObject/GarbageCollection.
 */
UCLASS()
class PAXGAME_API UPaxSessionSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/** Startet ein neues Spiel (Seed, Spieler-Fraktion 0 = Concordia, 1 = Korrath). */
	void StartNewGame(int32 Seed, int32 PlayerFactionId);

	/** Rechnet einen Zyklus (PaxSim-Regeln) und schreibt den Bericht. */
	void EndCycle();

	/** Baut ein Gebäude (Typ 1..6) im System; false bei unbekanntem Typ. */
	bool Build(int32 SystemId, int32 BuildingTypeId);

	/** Setzt die exklusive Forschungsentscheidung (PathId 0 = Flux, 1 = Aegis). */
	bool ChooseResearch(int32 PathId, int32 DecisionId);

	/** Speichert ein Schiffsdesign (Rumpfklasse + Modul-Ids). */
	bool SetDesign(int32 HullClassId, const TArray<int32>& ModuleIds);

	/** Diplomatie-Aktion (Geschenk/Pakt/Krieg/Frieden/Spionage) gegen Fraktion B. */
	bool DiplomacyAction(int32 Action, int32 FactionB, int32 Value);

	int32 GetCycle() const { return State.Cycle; }
	const FPaxGameState& GetState() const { return State; }
	FPaxGameState& GetMutableState() { return State; }
	int32 GetPlayerFactionId() const { return PlayerFactionId; }

	/** Formatierte Ressourcenleiste fuer das HUD ("E 100  L 10  I 5  F 2"). */
	FString GetResourceLine() const;

	/** Task 2 (M6): Snapshot (Netzwerk) in den Session-State uebernehmen (Gast). */
	bool ApplySnapshot(const struct FPaxNetSnapshot& Snapshot);

private:
	FPaxGameState State{1, "Pax"};
	int32 PlayerFactionId = 0;
	int32 NextDesignId = 1;

	void EnsureFactions();
};