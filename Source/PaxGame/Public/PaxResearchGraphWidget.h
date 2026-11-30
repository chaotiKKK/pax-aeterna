#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "PaxResearchViewModel.h"
#include "Styling/SlateBrush.h"
#include "PaxResearchGraphWidget.generated.h"

class SPaxResearchGraph;

DECLARE_DELEGATE_OneParam(FPaxGraphProjectSelected, int32);

/** Native Slate dependency map. Selection and availability remain owned by the research screen. */
UCLASS()
class PAXGAME_API UPaxResearchGraphWidget : public UWidget
{
    GENERATED_BODY()

public:
    FPaxGraphProjectSelected OnProjectSelected;

    void UpdateProjects(const std::vector<FPaxResearchViewState>& States,
        const std::vector<int32_t>& Matches, int32 SelectedId);
    float GetProjectProgress(int32 TechId) const;
    void ShowOverview();
    void FocusProject(int32 TechId);
    void AdjustZoom(float Factor);
    virtual void ReleaseSlateResources(bool bReleaseChildren) override;

protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;

private:
    UPROPERTY() FSlateBrush ResearchArtwork;
    TSharedPtr<SPaxResearchGraph> Graph;
    TMap<int32, FPaxResearchViewState> ProjectStates;
    TSet<int32> MatchingProjects;
    int32 SelectedProject = 0;
    int32 PendingFocus = 0;
    bool bHasData = false;
};
