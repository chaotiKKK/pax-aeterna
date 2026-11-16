#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "PaxInfoPanels.generated.h"

class UPaxSessionSubsystem;
class APaxGalaxyMapActor;
class UPanelWidget;
class UTextBlock;
class UButton;

/**
 * Systempanel (Task 5/M4): zeigt das ausgewaehlte System (Titel, Position, Gebaeude)
 * und bietet "Gebaeude bauen" (Energieanlage Typ 1).
 */
UCLASS()
class PAXGAME_API UPaxSystemPanel : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual TSharedRef<SWidget> RebuildWidget() override;

	void Bind(UPaxSessionSubsystem* InSession, APaxGalaxyMapActor* InMap) { Session = InSession; Map = InMap; }
	void ShowSystem(int32 SystemId);
	void Refresh();

	/** Baut den Widget-Baum (idempotent), falls AddToViewport noch nicht lief. */
	void EnsureBuilt();

	UTextBlock* GetTitleText() const { return TitleText; }
	UTextBlock* GetBodyText() const { return BodyText; }
	UButton* GetBuildButton() const { return BuildButton; }
	UPanelWidget* GetRoot() const { return Root; }
	int32 GetSelectedSystemId() const { return SelectedSystemId; }

	UFUNCTION()
	void HandleBuild();

protected:
	UPROPERTY()
	TObjectPtr<UPanelWidget> Root;

	UPROPERTY()
	TObjectPtr<UTextBlock> TitleText;

	UPROPERTY()
	TObjectPtr<UTextBlock> BodyText;

	UPROPERTY()
	TObjectPtr<UButton> BuildButton;

	UPROPERTY()
	TObjectPtr<UPaxSessionSubsystem> Session;

	UPROPERTY()
	TObjectPtr<APaxGalaxyMapActor> Map;

	int32 SelectedSystemId = -1;
};

/**
 * Forschungspanel (Task 6/M4): zeigt beide Pfade (Flux/Aegis) mit Stufe und
 * Entscheidung; Buttons fuer die exklusiven Entscheidungen.
 */
UCLASS()
class PAXGAME_API UPaxResearchPanel : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual TSharedRef<SWidget> RebuildWidget() override;

	void Bind(UPaxSessionSubsystem* InSession) { Session = InSession; }
	void Refresh();

	/** Baut den Widget-Baum (idempotent), falls AddToViewport noch nicht lief. */
	void EnsureBuilt();

	UTextBlock* GetBodyText() const { return BodyText; }

	UFUNCTION()
	void HandleChooseFlux();

	UFUNCTION()
	void HandleChooseAegis();

protected:
	UPROPERTY()
	TObjectPtr<UPanelWidget> Root;

	UPROPERTY()
	TObjectPtr<UTextBlock> BodyText;

	UPROPERTY()
	TObjectPtr<UPaxSessionSubsystem> Session;
};

/**
 * Designer-Panel (Task 6/M4): zeigt Rumpf + Module (Korvette: 2 Plaetze, Energie 4)
 * und speichert ein Design aus den ersten beiden Modulen.
 */
UCLASS()
class PAXGAME_API UPaxDesignerPanel : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual TSharedRef<SWidget> RebuildWidget() override;

	void Bind(UPaxSessionSubsystem* InSession) { Session = InSession; }
	void Refresh();

	/** Baut den Widget-Baum (idempotent), falls AddToViewport noch nicht lief. */
	void EnsureBuilt();

	UTextBlock* GetBodyText() const { return BodyText; }

	UFUNCTION()
	void HandleAddModule();

	UFUNCTION()
	void HandleSaveDesign();

protected:
	UPROPERTY()
	TObjectPtr<UPanelWidget> Root;

	UPROPERTY()
	TObjectPtr<UTextBlock> BodyText;

	UPROPERTY()
	TObjectPtr<UPaxSessionSubsystem> Session;

	TArray<int32> SelectedModuleIds;
};

/**
 * Diplomatie-Panel (Task 7/M4): Beziehung, Geschenk, Spionage, Krieg.
 */
UCLASS()
class PAXGAME_API UPaxDiplomacyPanel : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual TSharedRef<SWidget> RebuildWidget() override;

	void Bind(UPaxSessionSubsystem* InSession) { Session = InSession; }
	void Refresh();

	/** Baut den Widget-Baum (idempotent), falls AddToViewport noch nicht lief. */
	void EnsureBuilt();

	UTextBlock* GetBodyText() const { return BodyText; }

	UFUNCTION()
	void HandleGift();

	UFUNCTION()
	void HandleEspionage();

	UFUNCTION()
	void HandleWar();

protected:
	UPROPERTY()
	TObjectPtr<UPanelWidget> Root;

	UPROPERTY()
	TObjectPtr<UTextBlock> BodyText;

	UPROPERTY()
	TObjectPtr<UButton> GiftButton;

	UPROPERTY()
	TObjectPtr<UButton> EspionageButton;

	UPROPERTY()
	TObjectPtr<UButton> WarButton;

	UPROPERTY()
	TObjectPtr<UPaxSessionSubsystem> Session;
};