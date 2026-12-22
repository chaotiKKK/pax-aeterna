#pragma once

#include "CoreMinimal.h"
#include "PaxUiTheme.h"

class FPaxCampaign;

/** Veteran rank derived only from finished battle reports. Never stored, never changes the simulation. */
enum class EPaxShipVeterancy : uint8
{
    Recruit = 0,
    Seasoned = 1,
    Veteran = 2,
    Ace = 3
};

struct FPaxShipVeteranRecord
{
    int32 Battles = 0;
    int32 Wins = 0;
    int32 Survived = 0;
    int32 Kills = 0;
    uint64 DamageDealt = 0;
    uint64 DamageTaken = 0;
    EPaxShipVeterancy Rank = EPaxShipVeterancy::Recruit;
};

/**
 * Presentation-only ship identity. Callsigns are a pure function of the ship id, its owner and hull,
 * and the rank is computed from the completed battle reports that already exist in the campaign.
 * Nothing here is serialized, so saves and state hashes stay unchanged.
 */
struct PAXGAME_API FPaxShipIdentity
{
    /** Stable callsign such as "Vigil" for a ship; independent of language. */
    static FString Callsign(int32 ShipId, int32 OwnerEmpireId = 0, int32 HullId = 2);
    /**
     * Single resolver for every screen: looks up the ship's current design and
     * derives the callsign from the design's hull, never from the design id.
     */
    static FString CallsignFor(const FPaxCampaign& Domain, int32 ShipId);
    static EPaxShipVeterancy VeterancyRank(int32 Battles, int32 Wins, int32 Survived, int32 Kills);
    static FPaxShipVeteranRecord VeteranRecord(const FPaxCampaign& Domain, int32 ShipId);
    /** Localized rank name ("Rekrut", "Erprobt", "Veteran", "As"). */
    static FString RankLabel(EPaxShipVeterancy Rank);
    /** Label with class, callsign and rank badge when earned: "Korvette I „Vigil“ · Veteran". */
    static FString Label(const FPaxCampaign& Domain, int32 ShipId, const FString& ShipClass);
    /** "„Vigil“ · Veteran · 4 Einsätze · 3 Siege · 7 Abschüsse · 12000 Schaden". */
    static FString IdentityLine(const FPaxCampaign& Domain, int32 ShipId);
};
