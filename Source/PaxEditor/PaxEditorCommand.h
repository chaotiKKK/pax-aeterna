#pragma once

#include "CoreMinimal.h"
#include "Containers/Array.h"
#include "GameFramework/Actor.h"
#include "Math/UnrealMathUtility.h"

class UWorld;

/**
 * PaxEditor-Command fuer die Graubild-Szene (Bootstrap).
 * Stellt sicher, dass fuer die Graubild-Szene eine World mit
 * Stern-Platzhalter verfuegbar ist.
 */
class FPaxEditorCommand
{
public:
	/**
	 * Fuehrt den Bootstrap der Graubild-Szene aus: loggt den Start und
	 * stellt sicher, dass eine World mit Stern-Platzhaltern bereitgestellt wird.
	 *
	 * @return true bei Erfolg, false bei Misserfolg.
	 */
	bool Bootstrap();

private:
	/** Laufzeitlich angelegte Stern-Platzhalter des Bootstrap-Laufs. */
	TArray<AActor*> SpawnedStars;
};
