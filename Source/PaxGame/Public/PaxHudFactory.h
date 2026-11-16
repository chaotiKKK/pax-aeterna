#pragma once

#include "CoreMinimal.h"

#include "PaxUiStyle.h"

class UWidgetTree;
class UTextBlock;
class UButton;
class UPanelWidget;
class UWidget;
class UBorder;

/**
 * UMG-Fabrik (Task 3/M4, erweitert Task 5/M7): baut Widgets komplett aus Code
 * (Design §3.2 "Fabrik statt Einzelwidgets"). Keine Blueprint-Assets, keine WBP-Dateien.
 * Alle Farben/Groessen kommen aus UPaxUiStyleLibrary (Art Direction).
 */
namespace PaxHudFactory
{
	/** Textblock mit Font-Groesse und Farbe. */
	UTextBlock* MakeText(UWidgetTree* Tree, const FString& Text, int32 Size, FLinearColor Color);

	/** Textblock im Style-System (Rolle + Farbrolle). */
	UTextBlock* MakeStyledText(UWidgetTree* Tree, const FString& Text, EPaxTextRole Role, EPaxColorRole ColorRole);

	/** Button mit Textlabel (OnClicked wird vom Aufrufer gebunden). */
	UButton* MakeButton(UWidgetTree* Tree, const FString& Text);

	/** Button mit Style-System (Zustaende, Akzentkante, Typo). */
	UButton* MakeStyledButton(UWidgetTree* Tree, const FString& Text);

	/** Vertikale Box (Panel-Container). */
	UPanelWidget* MakeVertical(UWidgetTree* Tree);

	/** Horizontale Box (Zeilen-Container). */
	UPanelWidget* MakeHorizontal(UWidgetTree* Tree);

	/** Panel-Rahmen um beliebigen Inhalt (Brush, Innenabstand, Position/Groesse). */
	UBorder* MakePanelFrame(UWidgetTree* Tree, UWidget* Content, float X, float Y, float Width, float Height);

	/** Canvas-Slot setzen (Position/Groesse in Pixel). */
	void Place(UWidget* Widget, float X, float Y, float Width, float Height);
}
