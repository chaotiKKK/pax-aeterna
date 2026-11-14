#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "PaxHudWidget.generated.h"

class UPaxSessionSubsystem;
class UPanelWidget;
class UTextBlock;
class UButton;
class UPaxSystemPanel;
class UPaxResearchPanel;
class UPaxDesignerPanel;
class UPaxDiplomacyPanel;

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

	/** Panels (Task 7/M4) – vom GameMode gesetzt, Refresh aktualisiert sie mit. */
	void SetPanels(UPaxSystemPanel* InSystem, UPaxResearchPanel* InResearch,
		UPaxDesignerPanel* InDesigner, UPaxDiplomacyPanel* InDiplomacy);

	/** Blendet das Systempanel ein (Auswahl aus M3). */
	void ShowSystemPanel(int32 SystemId);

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

	/** Panels (Task 7/M4), gesetzt vom GameMode. */
	UPROPERTY()
	TObjectPtr<UPaxSystemPanel> SystemPanel;

	UPROPERTY()
	TObjectPtr<UPaxResearchPanel> ResearchPanel;

	UPROPERTY()
	TObjectPtr<UPaxDesignerPanel> DesignerPanel;

	UPROPERTY()
	TObjectPtr<UPaxDiplomacyPanel> DiplomacyPanel;
};