#pragma once

#include "CoreMinimal.h"
#include "FPaxCampaign.h"

/**
 * Presentation helpers for the campaign goal rule. The goal is stored in the campaign setup
 * (FPaxCampaignSetup::CampaignGoal); the simulation evaluates progress, warns at 75 % and 90 %
 * and ends the campaign when the player goal is reached.
 */
struct PAXGAME_API FPaxCampaignGoalTracker
{
    static constexpr int32 ResearchTargetTechs = FPaxCampaign::GoalResearchTechs;
    static constexpr int32 EconomyTargetResources = FPaxCampaign::GoalEconomyResources;

    static FPaxCampaignGoalProgress Evaluate(const FPaxCampaign& Domain, int32 EmpireId, EPaxCampaignGoal Goal);
    /** Progress towards the goal stored in the campaign setup. */
    static FPaxCampaignGoalProgress Current(const FPaxCampaign& Domain, int32 EmpireId);
    /** Warning level derived from progress: 0 none, 1 from 75 %, 2 from 90 %. */
    static int32 WarningLevel(const FPaxCampaignGoalProgress& Progress);
    /** Localized goal name, e.g. "Vorherrschaft". */
    static FString GoalName(EPaxCampaignGoal Goal);
    /** Localized numbers only, e.g. "3/5 Systeme", "9/48 Technologien", "3000/4000 Ressourcen". */
    static FString SummaryText(const FPaxCampaignGoalProgress& Progress);
    /** Localized goal and numbers, e.g. "Vorherrschaft: 3/5 Systeme". */
    static FString DetailText(const FPaxCampaignGoalProgress& Progress);
    /** Localized one-line status, e.g. "Partieziel · Vorherrschaft: 3/5 Systeme · Fast erreicht". */
    static FString Headline(const FPaxCampaignGoalProgress& Progress, bool bOpponent = false);
    /** Localized warning suffix with separator, e.g. " · Fast erreicht"; empty below 75 %. */
    static FString WarningSuffix(int32 Level);
    /** Localized rival strip line, e.g. "Rivale (Aszendenten): 9/48 Technologien · Fast erreicht". */
    static FString RivalStatusText(const FPaxCampaignGoalProgress& Progress, const FString& RivalName);
    /** Localized rival briefing title for warning levels 1 and 2. */
    static FString RivalWarningTitle(int32 Level);
    /** Localized rival briefing detail with progress, percentage and the 100 % win rule. */
    static FString RivalWarningDetail(const FPaxCampaignGoalProgress& Progress, const FString& RivalName);
    /** Localized rival line with owner name, e.g. "Gegnerisches Partieziel · Forschung: 9/48 Technologien – Aszendenten". */
    static FString OpponentHeadline(const FPaxCampaignGoalProgress& Progress, const FString& OpponentName);
    /** Localized explanation of the goal. */
    static FString Description(EPaxCampaignGoal Goal);
    /** Localized short explanation for compact status lines. */
    static FString ShortDescription(EPaxCampaignGoal Goal);
};
