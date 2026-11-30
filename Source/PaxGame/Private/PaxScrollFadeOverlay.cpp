#include "PaxScrollFadeOverlay.h"

#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SLeafWidget.h"

namespace
{
    /** Four five-pixel strips: the darkest sits on the edge, the lightest blends inward. */
    constexpr float BandHeight = 5.f;
    const float BandAlphas[] = {.26f, .16f, .09f, .04f};
}

class SPaxScrollFadeOverlay : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SPaxScrollFadeOverlay) {}
    SLATE_END_ARGS()

    void Construct(const FArguments&) { SetCanTick(false); }

    void SetEdges(const TArray<FPaxScrollFadeEdge>& InEdges)
    {
        if (InEdges == Edges) { return; }
        Edges = InEdges;
        Invalidate(EInvalidateWidgetReason::Paint);
    }

    virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

    virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
        FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override
    {
        if (Edges.IsEmpty()) { return LayerId; }
        const FSlateBrush* Brush = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
        const FVector2D OverlaySize = AllottedGeometry.GetLocalSize();
        for (const FPaxScrollFadeEdge& Edge : Edges)
        {
            if (Edge.Size.X < 4.f || Edge.Size.Y < 4.f) { continue; }
            const FVector2D Origin = AllottedGeometry.AbsoluteToLocal(Edge.Min);
            for (int32 Strip = 0; Strip < UE_ARRAY_COUNT(BandAlphas); ++Strip)
            {
                FVector2D Position = Origin;
                FVector2D Size = FVector2D::ZeroVector;
                if (Edge.Side == 0) { Position.Y += Strip * BandHeight; Size = FVector2D(Edge.Size.X, BandHeight); }
                else if (Edge.Side == 1) { Position.Y += Edge.Size.Y - (Strip + 1) * BandHeight; Size = FVector2D(Edge.Size.X, BandHeight); }
                else if (Edge.Side == 2) { Position.X += Strip * BandHeight; Size = FVector2D(BandHeight, Edge.Size.Y); }
                else { Position.X += Edge.Size.X - (Strip + 1) * BandHeight; Size = FVector2D(BandHeight, Edge.Size.Y); }

                // Clip against the overlay so a partly scrolled-out box cannot draw outside it.
                const FVector2D Max = Position + Size;
                const FVector2D ClampedMin(FMath::Max(Position.X, 0.f), FMath::Max(Position.Y, 0.f));
                const FVector2D ClampedMax(FMath::Min(Max.X, OverlaySize.X), FMath::Min(Max.Y, OverlaySize.Y));
                if (ClampedMax.X <= ClampedMin.X || ClampedMax.Y <= ClampedMin.Y) { continue; }
                FSlateDrawElement::MakeBox(Out, LayerId,
                    AllottedGeometry.ToPaintGeometry(ClampedMax - ClampedMin,
                        FSlateLayoutTransform(ClampedMin)),
                    Brush, ESlateDrawEffect::None, FLinearColor(0.f, 0.f, 0.f, BandAlphas[Strip]));
            }
        }
        return LayerId + 1;
    }

private:
    TArray<FPaxScrollFadeEdge> Edges;
};

void UPaxScrollFadeOverlay::SetEdges(const TArray<FPaxScrollFadeEdge>& InEdges)
{
    Edges = InEdges;
    if (MyOverlay.IsValid()) { MyOverlay->SetEdges(InEdges); }
}

TSharedRef<SWidget> UPaxScrollFadeOverlay::RebuildWidget()
{
    MyOverlay = SNew(SPaxScrollFadeOverlay);
    return MyOverlay.ToSharedRef();
}

void UPaxScrollFadeOverlay::ReleaseSlateResources(bool bReleaseChildren)
{
    Super::ReleaseSlateResources(bReleaseChildren);
    MyOverlay.Reset();
}
