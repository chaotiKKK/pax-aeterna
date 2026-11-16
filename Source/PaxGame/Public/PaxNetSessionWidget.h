#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "PaxNetSessionWidget.generated.h"

class UButton;
class UPanelWidget;
class UTextBlock;
class UEditableTextBox;

/**
 * Task 4 (M6): Start-/Verbindungs-UI fuer LAN-Partien.
 *
 * IP-Feld, Host- und Beitritt-Button, Statuszeile. Host oeffnet einen
 * Listen-Server (`OpenLevel <map>?listen`), Beitritt verbindet zu `Open <ip>`.
 * Alles aus Code (PaxHudFactory + UPaxUiStyleLibrary), keine Blueprint-Assets.
 */
UCLASS()
class PAXGAME_API UPaxNetSessionWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual TSharedRef<SWidget> RebuildWidget() override;

	/** Baut den Widget-Baum (idempotent), falls AddToViewport noch nicht lief. */
	void EnsureBuilt();

	UEditableTextBox* GetIpBox() const { return IpBox; }
	UButton* GetHostButton() const { return HostButton; }
	UButton* GetJoinButton() const { return JoinButton; }
	UTextBlock* GetStatusText() const { return StatusText; }

	/** Host: Listen-Server starten (Standard-IP bleibt lokal). */
	UFUNCTION()
	void HandleHost();

	/** Beitritt: Open <ip>. */
	UFUNCTION()
	void HandleJoin();

	/** Statuszeile setzen (Fehler/Erfolg). */
	void SetStatus(const FString& Text);

protected:
	UPROPERTY()
	TObjectPtr<UPanelWidget> Root;

	UPROPERTY()
	TObjectPtr<UEditableTextBox> IpBox;

	UPROPERTY()
	TObjectPtr<UButton> HostButton;

	UPROPERTY()
	TObjectPtr<UButton> JoinButton;

	UPROPERTY()
	TObjectPtr<UTextBlock> StatusText;
};