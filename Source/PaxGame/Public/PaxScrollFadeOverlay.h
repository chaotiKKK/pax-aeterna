#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "PaxScrollFadeOverlay.generated.h"

class SPaxScrollFadeOverlay;

/** One painted edge band in absolute window space. Side: 0 top, 1 bottom, 2 left, 3 right. */
struct FPaxScrollFadeEdge
{
    FVector2D Min = FVector2D::ZeroVector;
    FVector2D Size = FVector2D::ZeroVector;
    uint8 Side = 0;

    bool operator==(const FPaxScrollFadeEdge& Other) const
    {
        return Side == Other.Side && Min == Other.Min && Size == Other.Size;
    }
};

/**
 * A full-screen, hit-test-invisible leaf that paints the scroll edge fades. It owns no
 * slot in any scroll box and takes no layout space, so offsets, padding and visible
 * content stay exactly where the scroll box put them.
 */
UCLASS()
class PAXGAME_API UPaxScrollFadeOverlay : public UWidget
{
    GENERATED_BODY()
public:
    void SetEdges(const TArray<FPaxScrollFadeEdge>& InEdges);
    int32 GetEdgeCount() const { return Edges.Num(); }
    virtual void ReleaseSlateResources(bool bReleaseChildren) override;
protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
private:
    TSharedPtr<SPaxScrollFadeOverlay> MyOverlay;
    TArray<FPaxScrollFadeEdge> Edges;
};
