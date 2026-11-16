#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"

#include "PaxNetPlayerState.generated.h"

/**
 * Task 3 (M6): PlayerState fuer LAN-Partien.
 *
 * Hael(t) die Fraktion (0 = Concordia, 1 = Korrath) und ob dieser Spieler der
 * Host (Listen-Server) ist. Der Host validiert Befehle gegen diese Fraktion.
 */
UCLASS()
class PAXGAME_API APaxNetPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	/** Fraktion des Spielers (0/1). */
	UFUNCTION(BlueprintCallable, Category = "Pax|Net")
	int32 GetFactionId() const { return FactionId; }

	/** Setzt die Fraktion (Host weist beim Beitritt zu). */
	void SetFaction(int32 InFactionId) { FactionId = InFactionId; }

	/** True, wenn dieser Spieler der Host (Listen-Server) ist. */
	UFUNCTION(BlueprintCallable, Category = "Pax|Net")
	bool IsHostPlayer() const { return bIsHost; }

	/** Host-Flag setzen (vom GameMode beim Login). */
	void SetHostFlag(bool bInIsHost) { bIsHost = bInIsHost; }

protected:
	/** Fraktion (0/1). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pax|Net")
	int32 FactionId = 0;

	/** Host-Flag (nur auf dem Server gesetzt). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pax|Net")
	bool bIsHost = false;
};