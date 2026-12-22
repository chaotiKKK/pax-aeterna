#pragma once
#include "FPaxCampaign.h"
#include <cstdint>

// Single owner for the stance and counter numbers that the battle resolver
// applies (FPaxCampaignAdvancedCombat.cpp) and that every player-facing
// tactic text, the balance report and its generator must show. Change the
// constants or counter rows in FPaxCampaignAdvancedCombat.cpp together with
// the descriptive texts; FPaxTacticBalance() and the counter helpers below
// expose those exact values to the UI so the numbers cannot drift apart.
struct FPaxTacticBalanceValues
{
    int32_t HoldHitBonusPercent = 0;
    int32_t HoldHullDefencePercent = 0;
    int32_t HoldFiringPointPercent = 0;
    int32_t BreakthroughDamageBonusPercent = 0;
    int32_t BreakthroughEvasionPenaltyPercent = 0;
    int32_t BreakthroughSpeedPercent = 0;
    int32_t BreakthroughClosingRangePercent = 0;
    int32_t ShieldAbsorptionBonusPercent = 0;
    int32_t ShieldDamagePenaltyPercent = 0;
    int32_t ShieldHullDefencePercent = 0;
    int32_t ShieldShieldRegenBonusPercent = 0;
    int32_t ShieldSpeedPercent = 0;
    int32_t ShieldPlasmaDotResistancePercent = 0;
    int32_t KeepRangeEvasionBonusPercent = 0;
    int32_t KeepRangeDamagePenaltyPercent = 0;
    int32_t KeepRangeStandoffInnerPercent = 0;
    int32_t KeepRangeStandoffOuterPercent = 0;
    int32_t StandardSpeedPercent = 0;
};

PAXSIM_API const FPaxTacticBalanceValues& FPaxTacticBalance();
PAXSIM_API int32_t FPaxTacticCounterHitPercent(EPaxCampaignTactic Attacker, EPaxCampaignTactic Defender);
PAXSIM_API int32_t FPaxTacticCounterDamagePercent(EPaxCampaignTactic Attacker, EPaxCampaignTactic Defender);
