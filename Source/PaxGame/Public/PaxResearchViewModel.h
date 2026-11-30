#pragma once

#ifdef PAXGAME_API
#include "CoreTypes.h"
#else
#define PAXGAME_API
#endif

#include "FPaxResearchCatalog.h"
#include <cstdint>
#include <string>
#include <vector>

/** Availability is supplied by the authoritative domain, never inferred here. */
enum class EPaxResearchViewStatus : int32_t { All, Available, Locked, Active, Paused, Complete };

struct FPaxResearchViewState
{
    int32_t TechId = 0;
    EPaxResearchViewStatus Status = EPaxResearchViewStatus::Locked;
    int32_t ProgressPermille = 0;
};

struct FPaxResearchViewFilter
{
    int32_t CategoryId = 0, LineId = 0;
    std::string Query;
    EPaxResearchViewStatus Status = EPaxResearchViewStatus::All;
};

struct FPaxResearchGraphNode
{
    int32_t TechId = 0;
    int32_t Column = 0;
    int32_t Row = 0;
};

struct FPaxResearchGraphEdge
{
    int32_t PrerequisiteId = 0;
    int32_t ProjectId = 0;
};

struct FPaxResearchGraph
{
    std::vector<FPaxResearchGraphNode> Nodes;
    std::vector<FPaxResearchGraphEdge> Edges;
};

/** Small engine-free presentation model shared by the native list and its tests. */
class PAXGAME_API FPaxResearchViewModel
{
public:
    static FPaxResearchGraph BuildGraph(const std::vector<FPaxResearchTechDefinition>& Technologies,
        const std::vector<FPaxResearchLineDefinition>& Lines);
    static std::vector<int32_t> Filter(const std::vector<FPaxResearchTechDefinition>& Technologies,
        const std::vector<FPaxResearchViewState>& States, const FPaxResearchViewFilter& Filter);
    static int32_t SelectVisible(const std::vector<int32_t>& VisibleIds, int32_t SelectedId);
};
