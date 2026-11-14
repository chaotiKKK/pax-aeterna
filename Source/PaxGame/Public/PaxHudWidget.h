#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "PaxHudWidget.generated.h"

class UPaxSessionSubsystem;
class UPanelWidget;
class UTextBlock;
class UButton;

/**
 * HUD (Task 3/M4): Ressourcenleiste, Zyklustext und "Zyklus beenden"-Button.
 * Komplett aus Code gebaut (PaxHudFactory), keine Blueprint-Assets.
 */
UCLASS()
class PAXGAME_API UPaxHudWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual TSharedRef<SWidget> RebuildWidget() override;

	/** Session binden (PaxSession-Subsystem). */
	void BindSession(UPaxSessionSubsystem* InSession) { Session = InSession; }

	/** Baut den Widget-Baum (idempotent), falls AddToViewport noch nicht lief (Tests). */
	void EnsureBuilt();

	/** Texte aus der Session aktualisieren. */
	void Refresh();

	UPanelWidget* GetRoot() const { return Root; }
	UTextBlock* GetResourceText() const { return ResourceText; }
	UTextBlock* GetCycleText() const { return CycleText; }
	UButton* GetEndTurnButton() const { return EndTurnButton; }

	/** Callback des "Zyklus beenden"-Buttons. */
	UFUNCTION()
	void HandleEndTurn();

protected:
	UPROPERTY()
	TObjectPtr<UPanelWidget> Root;

	UPROPERTY()
	TObjectPtr<UTextBlock> ResourceText;

	UPROPERTY()
	TObjectPtr<UTextBlock> CycleText;

	UPROPERTY()
	TObjectPtr<UButton> EndTurnButton;

	UPROPERTY()
	TObjectPtr<UPaxSessionSubsystem> Session;
};