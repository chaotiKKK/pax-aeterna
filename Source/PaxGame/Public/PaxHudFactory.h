#pragma once

#include "CoreMinimal.h"

class UWidgetTree;
class UTextBlock;
class UButton;
class UPanelWidget;
class UWidget;

/**
 * UMG-Fabrik (Task 3/M4): baut Widgets komplett aus Code (Design §3.2
 * "Fabrika statt Einzelwidgets"). Keine Blueprint-Assets, keine WBP-Dateien.
 */
namespace PaxHudFactory
{
	/** Textblock mit Font-Groesse und Farbe. */
	UTextBlock* MakeText(UWidgetTree* Tree, const FString& Text, int32 Size, FLinearColor Color);

	/** Button mit Textlabel (OnClicked wird vom Aufrufer gebunden). */
	UButton* MakeButton(UWidgetTree* Tree, const FString& Text);

	/** Vertikale Box (Panel-Container). */
	UPanelWidget* MakeVertical(UWidgetTree* Tree);

	/** Horizontale Box (Zeilen-Container). */
	UPanelWidget* MakeHorizontal(UWidgetTree* Tree);

	/** Canvas-Slot setzen (Position/Groesse in Pixel). */
	void Place(UWidget* Widget, float X, float Y, float Width, float Height);
}