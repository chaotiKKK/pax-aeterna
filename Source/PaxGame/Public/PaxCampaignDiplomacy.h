#pragma once

#include "CoreMinimal.h"
#include "FPaxCampaign.h"

/**
 * Presentation strings for the diplomacy card and the chronicle. Every value comes
 * from the fixed rules in FPaxCampaign, so UI, chronicle and tests share one source.
 */
namespace PaxDiplomacy
{
    /** Treaty or war level: Krieg, Kontakt, Handelsvertrag, Bündnis, Föderation. */
    PAXGAME_API FString LevelName(EPaxCampaignRelation Level);
    /** Thresholds and deltas of the fixed AI answer rules. */
    PAXGAME_API FString RuleSummary();
    /** Signed delta text, e.g. "+8" or "-4". */
    PAXGAME_API FString DeltaText(int32 Delta);
    /** Reason without delta, e.g. "Handelsvertrag abgelehnt (nötig 35)". */
    PAXGAME_API FString ReasonText(EPaxCampaignDiplomacyReason Reason);
    /** Delta and reason, e.g. "+8 · Kontakt angenommen". */
    PAXGAME_API FString ResultSummary(const FPaxCampaignRelation& Relation);
    /** Delta line of the card, e.g. "Letzte Änderung: +8 · Kontakt angenommen". */
    PAXGAME_API FString ChangeText(const FPaxCampaignRelation& Relation);
    /** Status line of the card, e.g. "Terraner · Beziehung: 28 / 100 · Kontakt". */
    PAXGAME_API FString RelationText(const FString& RivalName, const FPaxCampaignRelation& Relation);
}
