#pragma once

#include "CoreMinimal.h"
#include "Containers/Array.h"
#include "GameFramework/Actor.h"
#include "Math/UnrealMathUtility.h"

class UWorld;

/**
 * PaxEditor-Command fuer die Graubild-Szene (Bootstrap) und Headless-Screenshots (MapScreenshot).
 */
class FPaxEditorCommand
{
public:
	/**
	 * Fuehrt den Bootstrap der Graubild-Szene aus: loggt den Start und
	 * stellt sicher, dass fuer die Graubild-Szene eine World mit
	 * Stern-Platzhaltern verfuegbar ist.
	 */
	static void Bootstrap();

	/**
	 * Erstellt ein Headless-Screenshot der Galaxiekarte (SceneCapture2D -> PNG)
	 * und speichert es unter dem uebergebenen Pfad.
	 *
	 * @param Args  Console-Command-Argumente (optional: erste Arg = PNG-Dateipfad).
	 * @param World World, in dem das SceneCapture rendert.
	 */
	static void ScreenshotMap(const TArray<FString>& Args, UWorld* World);

private:
	/** Laufzeitlich angelegte Stern-Platzhalter des Bootstrap-Laufs. */
	static TArray<AActor*> SpawnedStars;
};
