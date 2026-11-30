#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "PaxAstrolabeWidget.generated.h"

/** Native vector artwork: reusable star-chart panorama and category instruments. */
UCLASS()
class PAXGAME_API UPaxAstrolabeWidget : public UWidget
{
    GENERATED_BODY()
public:
    void SetMotif(int32 InMotif) { Motif = InMotif; }
    virtual void ReleaseSlateResources(bool bReleaseChildren) override;
protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
private:
    int32 Motif = 0;
    TSharedPtr<SWidget> Chart;
};
