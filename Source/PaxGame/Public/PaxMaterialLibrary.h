#pragma once

#include "CoreMinimal.h"

#include "PaxMaterialLibrary.generated.h"

class UMaterialInterface;
class UMaterialInstanceDynamic;

/**
 * Materialbibliothek: Unlit-Emissive-Materialien zur Laufzeit erzeugt (keine Asset-Abhaengigkeiten).
 * Farbe steuert ein Vektor-Parameter ("StarColor"), der mit dem Root-Eingang EmissiveColor verbunden ist.
 */
UCLASS()
class PAXGAME_API UPaxMaterialLibrary : public UObject
{
	GENERATED_BODY()

public:
	/**
	 * Unlit-Oberflaechenmaterial mit einem Vektor-Parameter, der mit dem Root-Eingang
	 * EmissiveColor verbunden ist. Ohne Emissive-Anbindung (API-Drift/ohne Editor)
	 * bleibt die Farbe weiss (Warnung im Log, Tests haengen nicht an der Farbe).
	 */
	static UMaterialInterface* CreateEmissiveMaterial(UObject* Outer, FName ColorParamName);

	/** Materialinstanz des Elternteils mit gesetztem Farb-Parameter. */
	static UMaterialInstanceDynamic* CreateEmissiveInstance(UObject* Outer, UMaterialInterface* Parent, const FLinearColor& Color, FName ColorParamName);
};
