#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"

#include "PaxGalaxyGameMode.generated.h"

class APaxGalaxyMapActor;
class APaxGalaxyCameraRig;
class UPaxSelectionComponent;
class UPaxSessionSubsystem;
class UPaxHudWidget;
class UPaxSystemPanel;
class UPaxResearchPanel;
class UPaxDesignerPanel;
class UPaxDiplomacyPanel;
class UPaxBattleTacticsPanel;
class APaxBattleSequenceActor;

/**
 * Galaxie-GameMode (Task 9/M3, Task 4/M4): spielbarer Einstieg.
 * StartPlay/BeginPlay spawnen Galaxiekarte (Sterne + Routen), Orbit-Kamera-Rig und
 * Auswahl, setzen das Kamera-Rig als View-Target und binden Session + HUD ein.
 */
UCLASS()
class PAXGAME_API APaxGalaxyGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	APaxGalaxyGameMode();

	virtual void StartPlay() override;
	virtual void BeginPlay() override;

	/**
	 * Baut Galaxie, Kamera-Rig und Auswahl in die Welt (idempotent).
	 * Statisch, damit Automatiktests denselben Pfad wie der Spielstart pruefen.
	 *
	 * @param World            Ziel-Welt.
	 * @param Seed             Simulations-Seed (deterministisch).
	 * @param SystemCount      Anzahl Systeme.
	 * @param OutRig           Kamera-Rig (oder null).
	 * @param OutSelection     Auswahlkomponente (oder null).
	 * @return Galaxie-Map-Actor (oder null).
	 */
	static APaxGalaxyMapActor* SpawnGalaxy(UWorld* World, int32 Seed, int32 SystemCount,
		APaxGalaxyCameraRig*& OutRig, UPaxSelectionComponent*& OutSelection,
		float StartDistance = 30000.0f, float StartPitch = -55.0f);

	/** Simulations-Seed des Starts. */
	int32 GetGalaxySeed() const { return GalaxySeed; }

	/** Systemanzahl des Starts. */
	int32 GetGalaxySystemCount() const { return GalaxySystemCount; }

	/** Session-Subsystem (FPaxGameState-Fassade). */
	UPaxSessionSubsystem* GetSession() const;

	/** Session aus der GameInstance holen oder als Fallback erzeugen (idempotent). */
	UPaxSessionSubsystem* EnsureSession();

	/** HUD-Widget (null, solange kein PlayerController existiert). */
	UPaxHudWidget* GetHud() const { return Hud; }

	/** Zyklus beenden (Session + HUD-Refresh). */
	void EndCycle();

	/** HUD-Texte aktualisieren. */
	void RefreshHud();

	/** Taktik-Panel (M5). */
	UPaxBattleTacticsPanel* GetTacticsPanel() const { return TacticsPanel; }

	/** Aktuelle 3D-Sequenz (null, wenn kein Gefecht laeuft). */
	APaxBattleSequenceActor* GetBattleSequence() const { return BattleSequence; }

	/** Startet ein Gefecht am aktuellen System (Taktik 0/1/2) und spielt die Sequenz. */
	void StartBattle(int32 PlayerTactic);

protected:
	/** Simulations-Seed (deterministisch, Default 42). */
	UPROPERTY(EditAnywhere, Category = "Pax|Galaxie")
	int32 GalaxySeed = 42;

	UPROPERTY(EditAnywhere, Category = "Pax|Galaxie")
	int32 GalaxySystemCount = 8;

	/** Startabstand der Kamera (cm) - sieht die komplette Karte. */
	UPROPERTY(EditAnywhere, Category = "Pax|Galaxie")
	float StartDistance = 30000.0f;

	/** Start-Pitch der Kamera (Grad, negativ = von oben). */
	UPROPERTY(EditAnywhere, Category = "Pax|Galaxie")
	float StartPitch = -55.0f;

	/** Spawn-Parameter: Kollision ignorieren (Karte liegt frei im Raum). */
	static FActorSpawnParameters MakeSpawnParameters();

	/** Key- und Ambient-Licht fuer die Szene (sonst schwarze Karte). */
	static void SpawnLighting(UWorld* World);

	UPROPERTY()
	TObjectPtr<APaxGalaxyMapActor> GalaxyMap;

	/** Session (Task 4/M4). */
	UPROPERTY()
	TObjectPtr<UPaxSessionSubsystem> Session;

	/** HUD (Task 4/M4). */
	UPROPERTY()
	TObjectPtr<UPaxHudWidget> Hud;

	/** Info-Panels (Task 5-7/M4). */
	UPROPERTY()
	TObjectPtr<UPaxSystemPanel> SystemPanel;

	UPROPERTY()
	TObjectPtr<UPaxResearchPanel> ResearchPanel;

	UPROPERTY()
	TObjectPtr<UPaxDesignerPanel> DesignerPanel;

	UPROPERTY()
	TObjectPtr<UPaxDiplomacyPanel> DiplomacyPanel;

	/** Taktik-Panel (M5). */
	UPROPERTY()
	TObjectPtr<UPaxBattleTacticsPanel> TacticsPanel;

	/** 3D-Sequenz (M5), wird pro Gefecht neu erzeugt. */
	UPROPERTY()
	TObjectPtr<APaxBattleSequenceActor> BattleSequence;
};