#pragma once

#include "CoreMinimal.h"
#include "FPaxCampaign.h"

/**
 * Read-only command briefing and chronicle models derived from the current campaign state.
 * They never mutate simulation state, never enter saves or network traffic and have no
 * widget dependencies, so the shell, tests and future surfaces share one source of truth.
 */
namespace PaxBriefing
{
    enum class EPaxBriefingKind : uint8
    {
        IncomingBattle,
        LowHull,
        LowSupply,
        ColonyOpportunity,
        Research,
        IdleShipyard,
        FrontierCrisis,
        FreePortRaid,
        DecisionEvent,
        CampaignGoalRivalWarning
    };

    enum class EPaxBriefingSeverity : uint8 { Critical, Warning, Opportunity, Info };
    enum class EPaxBriefingTarget : uint8 { Battle, Ship, Planet, Research, Empire };

    struct FPaxBriefingItem
    {
        EPaxBriefingKind Kind = EPaxBriefingKind::Research;
        EPaxBriefingSeverity Severity = EPaxBriefingSeverity::Info;
        EPaxBriefingTarget Target = EPaxBriefingTarget::Empire;
        int32 EntityId = 0;
        int32 SecondaryId = 0;
        FString Title;
        FString Detail;
        FString ActionLabel;
    };

    /**
     * Builds the most urgent player-facing situations, most urgent first. The ordering is
     * deterministic (urgency rank, local tie-break key, entity IDs), so the same state always
     * yields the same briefing. MaxItems is clamped to at least zero.
     */
    PAXGAME_API TArray<FPaxBriefingItem> BuildBriefing(const FPaxCampaign& Domain, int32 PlayerEmpireId, int32 MaxItems = 4);
}

namespace PaxChronicle
{
    enum class EPaxChronicleFilter : uint8 { All, Military, Research, Empire };

    struct FPaxChronicleEntry
    {
        uint64 Sequence = 0;
        uint64 Tick = 0;
        EPaxCampaignEventKind Kind = EPaxCampaignEventKind::ResearchCompleted;
        EPaxChronicleFilter Category = EPaxChronicleFilter::Empire;
        FString TimeText;
        FString Title;
        FString Detail;
        int32 BattleId = 0;
        int32 EntityId = 0;
    };

    /**
     * Returns the player-relevant event history newest first. Enemy-only events are omitted,
     * except finished battles that included a player ship (for example an enemy victory).
     * MaxEntries is clamped to 0..64.
     */
    PAXGAME_API TArray<FPaxChronicleEntry> Build(const FPaxCampaign& Domain, int32 PlayerEmpireId,
        EPaxChronicleFilter Filter = EPaxChronicleFilter::All, int32 MaxEntries = 8);
}
