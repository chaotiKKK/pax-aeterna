#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"

#include "PaxMaterialLibrary.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;

/**
 * Materialbibliothek (M3): Emissive-Farbmaterial fuer Sterne, Routen und Planeten.
 *
 * Elternmaterial ist das Engine-Emissive-Material
 * (`/Engine/EngineMaterials/EmissiveMeshMaterial`): unlit, in jedem Build (auch
 * ohne Editor) vorhanden und mit dem Vektor-Parameter "Color" versehen.
 * Ist es nicht ladbar, wird ein eigenes UMaterial erzeugt (nur WITH_EDITOR
 * vollstaendig angebunden, sonst weiss).
 *
 * Wichtig: CreateEmissiveMaterial liefert ein *Elternmaterial* (UMaterial oder
 * UMaterialInstanceConstant), CreateEmissiveInstance erzeugt daraus eine MID.
 */
UCLASS()
class PAXGAME_API UPaxMaterialLibrary : public UObject
{
	GENERATED_BODY()

public:
	/** Elternmaterial: Engine-Emissive-Material, sonst Fallback (siehe Klassenkommentar). */
	static UMaterialInterface* CreateEmissiveMaterial(UObject* Outer, FName ColorParamName);

	/** MID des Elternmaterials mit gesetztem Farb-Parameter. */
	static UMaterialInstanceDynamic* CreateEmissiveInstance(UObject* Outer, UMaterialInterface* Parent, const FLinearColor& Color, FName ColorParamName);

	/** Ein-Schritt-Aufruf: Elternmaterial + MID mit Farbe. */
	static UMaterialInstanceDynamic* CreateEmissiveMID(UObject* Outer, const FLinearColor& Color, FName ColorParamName);
};