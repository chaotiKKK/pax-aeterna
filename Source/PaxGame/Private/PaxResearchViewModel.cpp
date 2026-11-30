#include "PaxResearchViewModel.h"
#include <algorithm>
#include <unordered_map>
#include <unordered_set>

namespace
{
    std::string SearchText(const std::string& Input)
    {
        std::string Result;
        for (size_t Index = 0; Index < Input.size(); ++Index)
        {
            const unsigned char C = static_cast<unsigned char>(Input[Index]);
            if (C == 0xC3 && Index+1 < Input.size())
            {
                const unsigned char Next = static_cast<unsigned char>(Input[Index+1]);
                const char* Replacement = Next == 0x84 || Next == 0xA4 ? "ae" : Next == 0x96 || Next == 0xB6 ? "oe"
                    : Next == 0x9C || Next == 0xBC ? "ue" : Next == 0x9F ? "ss" : nullptr;
                if (Replacement) { Result += Replacement; ++Index; continue; }
            }
            Result += C >= 'A' && C <= 'Z' ? static_cast<char>(C-'A'+'a') : static_cast<char>(C);
        }
        const size_t First = Result.find_first_not_of(" \t\r\n");
        if (First == std::string::npos) { return {}; }
        return Result.substr(First,Result.find_last_not_of(" \t\r\n")-First+1);
    }
}

FPaxResearchGraph FPaxResearchViewModel::BuildGraph(const std::vector<FPaxResearchTechDefinition>& Technologies,
    const std::vector<FPaxResearchLineDefinition>& Lines)
{
    FPaxResearchGraph Graph;
    Graph.Nodes.reserve(Technologies.size());
    std::unordered_map<int32_t, const FPaxResearchTechDefinition*> ById;
    std::unordered_map<int32_t, std::vector<const FPaxResearchTechDefinition*>> ByLine;
    for (const auto& Tech : Technologies)
    {
        ById.emplace(Tech.Id, &Tech);
        ByLine[Tech.LineId].push_back(&Tech);
    }

    // Catalog tiers are local to each line. Cross-line prerequisites therefore
    // determine the global columns independently of the displayed tier.
    std::unordered_map<int32_t, int32_t> Columns;
    std::unordered_set<int32_t> Visiting;
    const auto ComputeColumn = [&](const auto& Self, const FPaxResearchTechDefinition& Tech) -> int32_t
    {
        const auto Existing = Columns.find(Tech.Id);
        if (Existing != Columns.end()) { return Existing->second; }
        if (!Visiting.insert(Tech.Id).second) { return 0; }
        int32_t Column = 0;
        for (int32_t Requirement : Tech.Prerequisites)
        {
            const auto Predecessor = ById.find(Requirement);
            if (Predecessor != ById.end()) { Column = std::max(Column, 1 + Self(Self, *Predecessor->second)); }
        }
        Visiting.erase(Tech.Id);
        Columns.emplace(Tech.Id, Column);
        return Column;
    };
    for (const auto& Tech : Technologies)
    {
        ComputeColumn(ComputeColumn, Tech);
        std::unordered_set<int32_t> Added;
        for (int32_t Requirement : Tech.Prerequisites)
        {
            if (ById.count(Requirement) && Added.insert(Requirement).second) { Graph.Edges.push_back({Requirement, Tech.Id}); }
        }
    }

    std::vector<const FPaxResearchLineDefinition*> OrderedLines;
    OrderedLines.reserve(Lines.size());
    for (const auto& Line : Lines) { OrderedLines.push_back(&Line); }
    std::stable_sort(OrderedLines.begin(), OrderedLines.end(), [](const auto* A, const auto* B)
    {
        return A->CategoryId < B->CategoryId;
    });
    int32_t Row = 0;
    const auto PlaceLine = [&](int32_t LineId)
    {
        const auto Group = ByLine.find(LineId);
        if (Group == ByLine.end()) { return; }
        std::unordered_map<int32_t, int32_t> RowsPerColumn;
        int32_t LineHeight = 1;
        for (const auto* Tech : Group->second)
        {
            const int32_t Column = Columns.at(Tech->Id);
            const int32_t Offset = RowsPerColumn[Column]++;
            Graph.Nodes.push_back({Tech->Id, Column, Row + Offset});
            LineHeight = std::max(LineHeight, Offset + 1);
        }
        Row += LineHeight;
        ByLine.erase(Group);
    };
    for (const auto* Line : OrderedLines) { PlaceLine(Line->Id); }
    for (const auto& Tech : Technologies) { PlaceLine(Tech.LineId); }
    return Graph;
}

std::vector<int32_t> FPaxResearchViewModel::Filter(const std::vector<FPaxResearchTechDefinition>& Technologies,
    const std::vector<FPaxResearchViewState>& States, const FPaxResearchViewFilter& Filter)
{
    std::unordered_map<int32_t,EPaxResearchViewStatus> Status;
    for (const auto& State : States) { Status[State.TechId] = State.Status; }
    const std::string Query = SearchText(Filter.Query);
    std::vector<int32_t> Result;
    for (const auto& Tech : Technologies)
    {
        if (Filter.CategoryId && Tech.CategoryId != Filter.CategoryId) { continue; }
        if (Filter.LineId && Tech.LineId != Filter.LineId) { continue; }
        const auto Found = Status.find(Tech.Id);
        const auto Current = Found == Status.end() ? EPaxResearchViewStatus::Locked : Found->second;
        if (Filter.Status != EPaxResearchViewStatus::All && Current != Filter.Status) { continue; }
        if (!Query.empty() && SearchText(Tech.Name+" "+Tech.Key+" "+Tech.Description).find(Query) == std::string::npos) { continue; }
        Result.push_back(Tech.Id);
    }
    return Result;
}

int32_t FPaxResearchViewModel::SelectVisible(const std::vector<int32_t>& VisibleIds, int32_t SelectedId)
{
    if (std::find(VisibleIds.begin(),VisibleIds.end(),SelectedId) != VisibleIds.end()) { return SelectedId; }
    return VisibleIds.empty() ? 0 : VisibleIds.front();
}
