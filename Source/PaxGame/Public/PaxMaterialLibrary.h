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

	// --- Task 3 (M7): Master-Materialien (per Python erzeugt, mit Fallback) ---

	/** Laedt /Game/Pax/Materials/<Name>.<Name>; nullptr, wenn nicht vorhanden. */
	static UMaterialInterface* LoadMaster(const TCHAR* Name);

	/** Rumpf: PBR + Vertex-Farb-Akzent (M_PaxHull), Fallback Emissive. */
	static UMaterialInstanceDynamic* CreateHullInstance(UObject* Outer, const FLinearColor& Base, const FLinearColor& Accent, int32 Style = 0);

	/** Planet: Noise-Kontinente, 3 Welttypen (M_PaxPlanet), Fallback Emissive. */
	static UMaterialInstanceDynamic* CreatePlanetInstance(UObject* Outer, int32 WorldType);

	/** Stern: Emissive x Intensitaet (M_PaxStar), Fallback Emissive. */
	static UMaterialInstanceDynamic* CreateStarInstance(UObject* Outer, const FLinearColor& Color, float Intensity);

	/** Nebel: additive Noise-Ebene (M_PaxNebula), Fallback Emissive. */
	static UMaterialInstanceDynamic* CreateNebulaInstance(UObject* Outer, const FLinearColor& Color, float Density);

	/** Route: fliessende Dashes (M_PaxRoute), Fallback Emissive. */
	static UMaterialInstanceDynamic* CreateRouteInstance(UObject* Outer, const FLinearColor& Color, float Speed);
};
