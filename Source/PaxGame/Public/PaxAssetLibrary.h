#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"

#include "PaxAssetLibrary.generated.h"

class UStaticMesh;
class UMaterialInterface;
class FPaxCampaign;
struct FStreamableHandle;

/** Optional presentation assets; physical radii and identities remain in PaxSim. */
struct PAXGAME_API FPaxPlanetAppearance
{
	FName Variant;
	UStaticMesh* CoreMesh=nullptr;
	UStaticMesh* RingsMesh=nullptr;
	UMaterialInterface* SurfaceMaterial=nullptr;
	bool bImportedCore=false;
};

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

	/** Stable visual variant, independent of save data and gameplay rules. */
	static FName PlanetAppearanceVariant(int32 WorldType,int32 Seed,int32 SystemId,int32 PlanetId,double SolarNormalizedOrbit=1.);
	static FPaxPlanetAppearance LoadPhysicalPlanetAppearance(int32 WorldType,int32 Seed,int32 SystemId,int32 PlanetId,double SolarNormalizedOrbit=1.);
	static UStaticMesh* LoadPhysicalStarMesh();
	/** Keep the selected physical system's presentation assets resident while its map is in use. */
	static TSharedPtr<FStreamableHandle> RequestPhysicalSystemAssets(const FPaxCampaign& Campaign, int32 SystemId);
#if WITH_DEV_AUTOMATION_TESTS
	/** Scoped native fixtures substitute asset loading, never simulation data. */
	static void SetPhysicalPlanetMeshLoaderForTesting(TFunction<UStaticMesh*(const FString&)> Loader);
	static void SetPhysicalPlanetMaterialLoaderForTesting(TFunction<UMaterialInterface*(const FString&)> Loader);
#endif

	/** Ringstation (Systemdetail). */
	static UStaticMesh* LoadStationMesh();

	/** Asteroid (0..2). */
	static UStaticMesh* LoadAsteroidMesh(int32 Index);

	/** Asset-Pfad (fuer Logs/Tests), leer wenn unbekannt. */
	static FString ShipMeshPath(int32 ShipClass);

	/** Cache leeren (Tests/Reload). */
	static void ClearCache();
};
