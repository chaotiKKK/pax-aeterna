#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"

#include "PaxSelection.generated.h"

class APaxGalaxyMapActor;

/**
 * Broadcast: SystemId des ausgewaehlten Sterns (Pax.GalaxyMap, Task 6/M3).
 * Wird bei Positionsauswahl und Ray-Auswahl per Broadcast gefeuert;
 * -1 = Auswahl wurde aufgehoben.
 */
DECLARE_MULTICAST_DELEGATE_OneParam(FPaxOnSystemSelected, int32);

/**
 * Pax-Auswahl: Stern per Positionsauswahl (innerhalb SelectRadius) oder
 * per Line Trace (Ray) auf die Stern-Instanzen der PaxSim-Galaxie auswaehlen.
 * Fuehrt bei Selektion einen offenen Auswahlring um den Stern mit.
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
	 * Offener Auswahlring um den Stern, null bei keiner Auswahl.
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
 * Offener Auswahlring um den selektierten Stern (Task 6/M3, PaxGame).
 * Instanzierte Engine-Cube-Segmente lassen den Stern und nahe Planeten frei.
 * Emissive-Farbe ueber die PaxMaterialLibrary (Parameter "StarColor").
 */
UCLASS()
class PAXGAME_API APaxSelectionRingActor : public AActor
{
	GENERATED_BODY()

public:
	APaxSelectionRingActor();

	/** Base mesh interface; the component is an instanced, hollow outline. */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> RingMesh;

	/** Legacy scale units: XY multiplies a 50cm radius; Z multiplies 100cm depth. */
	void SetRingScale(float XY, float Z);
};
