#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "FPaxSimTypes.h" // PaxSim (engine-frei)

#include "PaxBattleTacticsPanel.generated.h"

class APaxBattleSequenceActor;
class UPaxSessionSubsystem;
class UPanelWidget;
class UTextBlock;
class UButton;

/**
 * Taktik-Panel (Task 3/M5): Kartenwahl (Halten / Durchbruch / Schirm), Gefecht
 * starten, Ergebnis (Runden, Verluste) anzeigen. Reine C++-UMG-Generierung.
 *
 * Task 6/M7: Speed-Umschalter (1x/2x/4x) und Skip-Button fuer die laufende
 * Gefechts-Cinematic.
 */
UCLASS()
class PAXGAME_API UPaxBattleTacticsPanel : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual TSharedRef<SWidget> RebuildWidget() override;

	void Bind(UPaxSessionSubsystem* InSession) { Session = InSession; }
	void Refresh();

	/** Baut den Widget-Baum (idempotent), falls AddToViewport noch nicht lief. */
	void EnsureBuilt();

	UTextBlock* GetBodyText() const { return BodyText; }
	UTextBlock* GetResultText() const { return ResultText; }
	UTextBlock* GetStatusText() const { return StatusText; }
	UButton* GetHoldButton() const { return HoldButton; }
	UButton* GetBreakButton() const { return BreakButton; }
	UButton* GetShieldButton() const { return ShieldButton; }
	UButton* GetSpeedButton() const { return SpeedButton; }
	UButton* GetSkipButton() const { return SkipButton; }

	/** Speed-/Skip-Buttons an eine Gefechts-Sequenz binden (Task 6/M7). */
	void BindSequence(class APaxBattleSequenceActor* InSequence) { Sequence = InSequence; }

	/** Aktuelle Speed-Stufe (1, 2 oder 4) fuer Anzeige/Tests. */
	int32 GetSpeedStage() const { return SpeedStage; }

	/** Startet das Gefecht mit der gewaehlten Taktik (0 = Halten, 1 = Durchbruch, 2 = Schirm). */
	void StartBattle(int32 PlayerTactic);

	/** Zeigt ein Gefechtsergebnis im Ergebnistext (vom GameMode aufgerufen). */
	void ShowResult(const FSimCombatResult& Result);

	/** Letztes Gefechtsergebnis (fuer Anzeige/Tests). */
	const FSimCombatResult& GetLastResult() const { return LastResult; }

	UFUNCTION()
	void HandleHold();

	UFUNCTION()
	void HandleBreak();

	UFUNCTION()
	void HandleShield();

	/** Speed-Knopf: 1x -> 2x -> 4x -> 1x (Task 6/M7). */
	UFUNCTION()
	void HandleSpeed();

	/** Skip-Knopf: Springt in der laufenden Sequenz ans Ende (Task 6/M7). */
	UFUNCTION()
	void HandleSkip();

protected:
	UPROPERTY()
	TObjectPtr<UPanelWidget> Root;

	UPROPERTY()
	TObjectPtr<UTextBlock> BodyText;

	UPROPERTY()
	TObjectPtr<UTextBlock> ResultText;

	/** Statuszeile (Zyklus/Flotten/Relation) – getrennt vom Gefechtsergebnis. */
	UPROPERTY()
	TObjectPtr<UTextBlock> StatusText;

	UPROPERTY()
	TObjectPtr<UButton> HoldButton;

	UPROPERTY()
	TObjectPtr<UButton> BreakButton;

	UPROPERTY()
	TObjectPtr<UButton> ShieldButton;

	/** Speed-/Skip-Buttons (Task 6/M7). */
	UPROPERTY()
	TObjectPtr<UButton> SpeedButton;

	UPROPERTY()
	TObjectPtr<UButton> SkipButton;

	UPROPERTY()
	TObjectPtr<UPaxSessionSubsystem> Session;

	/** Gebundene Gefechts-Sequenz (Speed/Skip, Task 6/M7). */
	UPROPERTY()
	TObjectPtr<APaxBattleSequenceActor> Sequence;

	/** Speed-Stufe 1/2/4 (Task 6/M7). */
	int32 SpeedStage = 1;

	/** Zuletzt gewaehlte Taktik (0 = Halten, 1 = Durchbruch, 2 = Schirm). */
	int32 SelectedTactic = 0;

	/** Letztes Gefechtsergebnis (fuer Anzeige/Tests). */
	FSimCombatResult LastResult;
};