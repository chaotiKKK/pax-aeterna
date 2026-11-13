#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"

#include "PaxSelection.generated.h"

class APaxGalaxyMapActor;
class AActor;

/**
 * Broadcast: SystemId des ausgewaehlten Sterns (Pax.GalaxyMap, Task 6/M3).
 * Wird bei Positionsauswahl und Ray-Auswahl per Broadcast gefeuert;
 * -1 = Auswahl wurde aufgehoben.
 */
DECLARE_MULTICAST_DELEGATE_OneParam(FPaxOnSystemSelected, int32);

/**
 * Pax-Auswahl: Stern per Positionsauswahl (innerhalb SelectRadius) oder
 * per Line Trace (Ray) auf die Stern-Instanzen der PaxSim-Galaxie auswaehlen.
 * Fuehrt beim Selektion einen Auswahlring (Disc) um den Stern aus.
 */
UCLASS()
class PAXGAME_API UPaxSelectionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/**
	 * Map setzen (fuer Positions- und Ray-Auswahl).
	 */
	void Initialize(APaxGalaxyMapActor* InMap);

	/**
	 * Direkte Positionsauswahl innerhalb SelectRadius.
	 * @return true bei Erfolg (Stern gefunden), false bei leerem Raum (Auswahl wird aufgehoben).
	 */
	bool SelectAtWorldPosition(const FVector& WorldPosition);

	/**
	 * Ray-Auswahl (Line Trace, ECC_Visibility) auf die Stern-Instanzen.
	 * @return true + Broadcast bei Erfolg, false bei leerem Ergebnis (Auswahl wird aufgehoben).
	 */
	bool SelectAtWorldRay(const FVector& RayOrigin, const FVector& RayDirection);

	/**
	 * Auswahl aufheben (SelectedSystemId = -1, Ring zerstoeren).
	 */
	void ClearSelection();

	/**
	 * Aktuell ausgewaehltes System (-1 = keine).
	 */
	int32 GetSelectedSystemId() const { return SelectedSystemId; }

	/**
	 * Auswahlring (Disc) um den Stern, null bei keiner Auswahl.
	 */
	AActor* GetSelectionRing() const { return SelectionRing; }

	/**
	 * Event: SystemId ausgewaehlt (-1 = zurueckgesetzt).
	 */
	FPaxOnSystemSelected OnSystemSelected;

	/**
	 * Suchradius (cm) fuer Positionsauswahl.
	 */
	static constexpr float SelectRadius = 3000.0f;

protected:
	UPROPERTY()
	TObjectPtr<APaxGalaxyMapActor> Map;

	UPROPERTY()
	TObjectPtr<AActor> SelectionRing;

	/** Aktuell ausgewaehltes System (-1 = keine). */
	int32 SelectedSystemId = -1;

private:
	void UpdateSelectionRing(const FVector& StarPosition);
};

/**
 * Auswahlring (Disc) um den selektierten Stern (Task 6/M3, PaxGame).
 * Flacher Sphere via Engine-BasicShape-Mesh, Emissive-Farbe ueber die
 * PaxMaterialLibrary (Parameter "StarColor").
 */
UCLASS()
class PAXGAME_API APaxSelectionRingActor : public AActor
{
	GENERATED_BODY()

public:
	APaxSelectionRingActor();

	/** Ring-Mesh (Disc/Sphere). */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> RingMesh;

	/** Skalierung festlegen: XY = Radius, Z = Dicke (flach). */
	void SetRingScale(float XY, float Z);
};
