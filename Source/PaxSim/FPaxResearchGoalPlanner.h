#pragma once

#include "FPaxResearchCatalog.h"

#include <cstdint>
#include <string>
#include <vector>

#ifndef PAXSIM_API
#define PAXSIM_API
#endif

/**
 * Engine-free research goal planner.
 *
 * It works on a plain catalog snapshot and never touches campaign state, saves,
 * commands or Slate. The domain feeds it the current empire snapshot and uses
 * the result for the goal path, goal validation, banner progress and tests.
 */
enum class EPaxResearchGoalBlocker : int32_t
{
    None,
    UnknownProject,
    RulesProfile,
    ForeignRace,
    UnreachablePrerequisite,
};

struct FPaxResearchGoalPlannerInput
{
    int32_t GoalTechId = 0;
    std::vector<int32_t> CompletedTechIds;
    int32_t ActiveTechId = 0;
    bool bPaused = false;
    bool bExpandedCatalog = true;
    std::string RaceKey;
};

struct FPaxResearchGoalPlanView
{
    int32_t GoalTechId = 0;
    EPaxResearchGoalBlocker Blocker = EPaxResearchGoalBlocker::None;
    /** Remaining projects in deterministic order: prerequisites first, goal last. Researched projects are skipped. */
    std::vector<int32_t> Steps;
    /** Complete transitive closure in the same order, including already researched projects. */
    std::vector<int32_t> FullPath;
    int32_t CompletedInClosure = 0;
    int32_t TotalSteps = 0;
    /** 1-based progress ordinal (completed closure projects + 1); 0 when reached or blocked. */
    int32_t CurrentStepOrdinal = 0;
    int32_t RemainingSteps = 0;
    int32_t ActiveTechId = 0;
    bool bActiveInPlan = false;
    bool bBlockedByOtherProject = false;
    bool bPaused = false;
    bool bGoalReached = false;
};

class PAXSIM_API FPaxResearchGoalPlanner
{
public:
    static FPaxResearchGoalPlanView Build(const std::vector<FPaxResearchTechDefinition>& Technologies,
        const FPaxResearchGoalPlannerInput& Input);
};
