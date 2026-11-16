#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"

#include "PaxAssetLibrary.generated.h"

class UStaticMesh;

/**
 * Task 4 (M7): Zugriff auf die aus Blender importierten Meshes.
 *
 * Alle Pfade sind optional: fehlt ein Asset (z. B. im Automation-Lauf ohne
 * importierte Meshes), liefert die Bibliothek nullptr und der Aufrufer nutzt
 * Engine-Primitive. Kein Crash, keine Warnflut.
 */
UCLASS()
class PAXGAME_API UPaxAssetLibrary : public UObject
{
	GENERATED_BODY()

public:
	/** Schiffsklasse: 0 = Korvette, 1 = Kreuzer, 2 = Arche. */
	static UStaticMesh* LoadShipMesh(int32 ShipClass);

	/** Welttyp: 0 = Fels, 1 = Ozean, 2 = Gas. */
	static UStaticMesh* LoadPlanetMesh(int32 WorldType);

	/** Ringstation (Systemdetail). */
	static UStaticMesh* LoadStationMesh();

	/** Asteroid (0..2). */
	static UStaticMesh* LoadAsteroidMesh(int32 Index);

	/** Asset-Pfad (fuer Logs/Tests), leer wenn unbekannt. */
	static FString ShipMeshPath(int32 ShipClass);

	/** Cache leeren (Tests/Reload). */
	static void ClearCache();
};
