#pragma once

#include "CoreMinimal.h"
#include "FPaxCampaign.h"

/**
 * Read-only search index for the command palette ("Schnellzugriff").
 *
 * It never mutates simulation state, never enters saves or network traffic and has
 * no widget dependencies. The shell renders the returned entries and maps them back
 * to existing screens and selections; the model can therefore be tested on its own.
 */
namespace PaxQuickJump
{
    enum class EPaxQuickJumpKind : uint8 { Screen, Planet, Ship, System, Research };

    struct FPaxQuickJumpEntry
    {
        EPaxQuickJumpKind Kind = EPaxQuickJumpKind::Screen;
        /** Screen index for Screen entries, otherwise the simulation entity id. */
        int32 EntityId = 0;
        FString Title;
        FString Detail;
    };

    /** Folds case and common German umlauts so "tragheit" finds "Trägheitsdämpfer". */
    PAXGAME_API FString Normalize(const FString& Text);

    /**
     * Builds up to MaxResults ranked matches. With an empty query the main workspaces,
     * own colonies and own ships are suggested in a stable order; systems and research
     * projects appear when the player searches for them. The ordering is deterministic.
     */
    PAXGAME_API TArray<FPaxQuickJumpEntry> Build(const FPaxCampaign& Domain, int32 PlayerEmpireId,
        const FString& Query, int32 MaxResults = 8);
}
