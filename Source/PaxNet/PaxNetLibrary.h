#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "FPaxNetTypes.h"

#include "PaxNetLibrary.generated.h"

class FPaxGameState;

/**
 * Task 2 (M6): Konvertierung zwischen Simulationszustand und Netzwerk-Snapshot.
 *
 * Bewusst schlank (keine UObject-Abhaengigkeiten): nur `ToSnapshot`. Das
 * Client-seitige Anwenden des Snapshots lebt in `UPaxNetSessionSubsystem`
 * (PaxGame), damit PaxNet nicht von PaxGame abhaengt.
 */
UCLASS()
class PAXNET_API UPaxNetLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Host: Simulationszustand -> Snapshot (engine-frei, feste Felder). */
	static FPaxNetSnapshot ToSnapshot(const FPaxGameState& State);

	/**
	 * Host-Validierung: darf die Fraktion FactionId den Befehl Command ausfuehren?
	 * -1/ungueltig -> false. Bei Cmd_Build/Cmd_Battle muss die Fraktion im
	 * Snapshot existieren.
	 */
	static bool ValidateCommand(const FPaxNetSnapshot& Snapshot, int32 Command, int32 FactionId, int32 FactionB);

	/** Protokollversion-Konstante (Slice). */
	static constexpr int32 ProtocolVersion = 1;
};