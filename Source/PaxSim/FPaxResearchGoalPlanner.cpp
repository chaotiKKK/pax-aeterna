#include "FPaxResearchGoalPlanner.h"

#include <algorithm>
#include <unordered_map>
#include <unordered_set>

namespace
{
    struct FGoalWalk
    {
        const std::unordered_map<int32_t, const FPaxResearchTechDefinition*>& ById;
        const std::unordered_set<int32_t>& Completed;
        const std::string& Race;
        std::unordered_map<int32_t, uint8_t> VisitState;
        std::vector<int32_t> FullPath;

        bool Visit(int32_t Id)
        {
            const auto Found = ById.find(Id);
            if (Found == ById.end()) { return false; }
            const auto State = VisitState.find(Id);
            if (State != VisitState.end())
            {
                if (State->second == 2) { return true; }
                if (State->second == 1) { return false; }
            }
            const auto* Tech = Found->second;
            if (!Tech->RaceKey.empty() && Tech->RaceKey != Race) { return false; }
            VisitState[Id] = 1;
            for (const int32_t Prerequisite : Tech->Prerequisites)
            {
                if (!Visit(Prerequisite)) { return false; }
            }
            VisitState[Id] = 2;
            FullPath.push_back(Id);
            return true;
        }
    };

}

FPaxResearchGoalPlanView FPaxResearchGoalPlanner::Build(const std::vector<FPaxResearchTechDefinition>& Technologies,
    const FPaxResearchGoalPlannerInput& Input)
{
    FPaxResearchGoalPlanView View;
    View.GoalTechId = Input.GoalTechId;
    View.ActiveTechId = Input.ActiveTechId;
    View.bPaused = Input.bPaused;
    if (!Input.bExpandedCatalog)
    {
        View.Blocker = EPaxResearchGoalBlocker::RulesProfile;
        return View;
    }
    if (Input.GoalTechId == 0)
    {
        View.Blocker = EPaxResearchGoalBlocker::UnknownProject;
        return View;
    }

    std::unordered_map<int32_t, const FPaxResearchTechDefinition*> ById;
    ById.reserve(Technologies.size());
    for (const auto& Tech : Technologies) { ById.emplace(Tech.Id, &Tech); }
    const auto Goal = ById.find(Input.GoalTechId);
    if (Goal == ById.end())
    {
        View.Blocker = EPaxResearchGoalBlocker::UnknownProject;
        return View;
    }
    if (!Goal->second->RaceKey.empty() && Goal->second->RaceKey != Input.RaceKey)
    {
        View.Blocker = EPaxResearchGoalBlocker::ForeignRace;
        return View;
    }

    std::unordered_set<int32_t> Completed;
    Completed.reserve(Input.CompletedTechIds.size());
    for (const int32_t Id : Input.CompletedTechIds) { Completed.insert(Id); }
    const bool bAlreadyCompleted = Completed.count(Input.GoalTechId) != 0;
    FGoalWalk Walk{ById, Completed, Input.RaceKey, {}, {}};
    if (!Walk.Visit(Input.GoalTechId))
    {
        if (bAlreadyCompleted) { View.bGoalReached = true; return View; }
        View.Blocker = EPaxResearchGoalBlocker::UnreachablePrerequisite;
        return View;
    }
    View.FullPath = std::move(Walk.FullPath);
    View.TotalSteps = static_cast<int32_t>(View.FullPath.size());
    for (const int32_t Id : View.FullPath)
    {
        if (Completed.count(Id)) { ++View.CompletedInClosure; }
        else { View.Steps.push_back(Id); }
    }
    View.RemainingSteps = static_cast<int32_t>(View.Steps.size());
    if (bAlreadyCompleted || View.Steps.empty())
    {
        View.bGoalReached = true;
        View.CurrentStepOrdinal = 0;
        return View;
    }
    if (Input.ActiveTechId != 0 && !Completed.count(Input.ActiveTechId))
    {
        const auto ActiveIt = std::find(View.Steps.begin(), View.Steps.end(), Input.ActiveTechId);
        if (ActiveIt != View.Steps.end())
        {
            // A running project that belongs to the plan is always finished first,
            // even when another independent prerequisite of the goal is still missing.
            View.bActiveInPlan = true;
            const int32_t Active = *ActiveIt;
            View.Steps.erase(ActiveIt);
            View.Steps.insert(View.Steps.begin(), Active);
        }
        else
        {
            View.bBlockedByOtherProject = true;
        }
    }
    View.CurrentStepOrdinal = View.CompletedInClosure + 1;
    return View;
}
