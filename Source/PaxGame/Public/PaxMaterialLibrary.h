#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"

#include "PaxMaterialLibrary.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;

/**
 * Materialbibliothek (M3): Emissive-Farbmaterial fuer Sterne, Routen und Planeten.
 *
 * Zwei Modi:
 * 1. Bevorzugt eine zur Laufzeit erzeugte MID des Engine-Emissive-Materials
 *    (`/Engine/EngineMaterials/EmissiveMeshMaterial`): unlit, in jedem Build korrekt,
 *    enthaelt den Parameter "Color".
 * 2. Fallback (falls das Engine-Material nicht ladbar ist): ein eigenes UMaterial mit
 *    Vektor-Parameter und Emissive-Anbindung (nur WITH_EDITOR, sonst weiss).
 *
 * Der Farbparameter ist in beiden Faellen "StarColor".
 */
UCLASS()
class PAXGAME_API UPaxMaterialLibrary : public UObject
{
	GENERATED_BODY()

public:
	/** Bevorzugt MID des Engine-Emissive-Materials, sonst Fallback (siehe Klassenkommentar). */
	static UMaterialInterface* CreateEmissiveMaterial(UObject* Outer, FName ColorParamName);

	/** Materialinstanz des Elternteils mit gesetztem Farb-Parameter. */
	static UMaterialInstanceDynamic* CreateEmissiveInstance(UObject* Outer, UMaterialInterface* Parent, const FLinearColor& Color, FName ColorParamName);

	/** Vollstaendiger Ein-Schritt-Aufruf: Elternmaterial + Instanz mit Farbe. */
	static UMaterialInstanceDynamic* CreateEmissiveMID(UObject* Outer, const FLinearColor& Color, FName ColorParamName);
};