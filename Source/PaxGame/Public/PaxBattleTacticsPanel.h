#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "FPaxSimTypes.h" // PaxSim (engine-frei)

#include "PaxBattleTacticsPanel.generated.h"

class UPaxSessionSubsystem;
class UPanelWidget;
class UTextBlock;
class UButton;

/**
 * Taktik-Panel (Task 3/M5): Kartenwahl (Halten / Durchbruch / Schirm), Gefecht
 * starten, Ergebnis (Runden, Verluste) anzeigen. Reine C++-UMG-Generierung.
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

	UPROPERTY()
	TObjectPtr<UPaxSessionSubsystem> Session;

	/** Zuletzt gewaehlte Taktik (0 = Halten, 1 = Durchbruch, 2 = Schirm). */
	int32 SelectedTactic = 0;

	/** Letztes Gefechtsergebnis (fuer Anzeige/Tests). */
	FSimCombatResult LastResult;
};