#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "PaxFocusOverlay.generated.h"

class SPaxFocusOverlay;

/**
 * A full-screen, hit-test-invisible leaf that draws the Pax focus ring around one
 * absolute rectangle. It takes no layout space and never changes a sibling's
 * geometry, so the contract rows and the retro transition comparisons stay exact.
 */
UCLASS()
class PAXGAME_API UPaxFocusOverlay : public UWidget
{
    GENERATED_BODY()
public:
    void SetTarget(const FGeometry& AbsoluteGeometry);
    void ClearTarget();
    bool HasTarget() const { return bHasTarget; }
    FVector2D GetTargetSize() const { return TargetSize; }

    virtual void ReleaseSlateResources(bool bReleaseChildren) override;
protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
private:
    TSharedPtr<SPaxFocusOverlay> MyOverlay;
    bool bHasTarget = false;
    FVector2D TargetPosition = FVector2D::ZeroVector;
    FVector2D TargetSize = FVector2D::ZeroVector;
};
