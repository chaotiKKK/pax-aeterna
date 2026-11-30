#include "PaxFocusOverlay.h"

#include "PaxUiTheme.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SLeafWidget.h"

class SPaxFocusOverlay : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SPaxFocusOverlay) {}
    SLATE_END_ARGS()

    void Construct(const FArguments&) { SetCanTick(false); }

    void SetTarget(const FVector2D& InPosition, const FVector2D& InSize)
    {
        if (bHasTarget && TargetPosition == InPosition && TargetSize == InSize) { return; }
        TargetPosition = InPosition;
        TargetSize = InSize;
        bHasTarget = true;
        Invalidate(EInvalidateWidgetReason::Paint);
    }

    void ClearTarget()
    {
        if (!bHasTarget) { return; }
        bHasTarget = false;
        Invalidate(EInvalidateWidgetReason::Paint);
    }

    virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

    virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
        FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override
    {
        if (!bHasTarget || TargetSize.X <= 0.f || TargetSize.Y <= 0.f) { return LayerId; }

        const FVector2D OverlaySize = AllottedGeometry.GetLocalSize();
        // A two pixel breather keeps the ring off the control's own edge; the ring
        // itself is one pixel, exactly like the row and card focus frames.
        const FVector2D Min = AllottedGeometry.AbsoluteToLocal(TargetPosition) - FVector2D(2.f, 2.f);
        const FVector2D Max = Min + TargetSize + FVector2D(4.f, 4.f);
        const FVector2D ClampedMin(FMath::Max(Min.X, 0.f), FMath::Max(Min.Y, 0.f));
        const FVector2D ClampedMax(FMath::Min(Max.X, OverlaySize.X), FMath::Min(Max.Y, OverlaySize.Y));
        if (ClampedMax.X <= ClampedMin.X || ClampedMax.Y <= ClampedMin.Y) { return LayerId; }

        const FLinearColor Color = FPaxUiTheme::Cyan().CopyWithNewOpacity(.9f);
        const FSlateBrush* Brush = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
        const FVector2D Span = ClampedMax - ClampedMin;
        auto Edge = [&](const FVector2D& Position, const FVector2D& Size)
        {
            FSlateDrawElement::MakeBox(Out, LayerId,
                AllottedGeometry.ToPaintGeometry(Size, FSlateLayoutTransform(Position)),
                Brush, ESlateDrawEffect::None, Color);
        };
        Edge(ClampedMin, FVector2D(Span.X, 1.f));
        Edge(FVector2D(ClampedMin.X, ClampedMax.Y - 1.f), FVector2D(Span.X, 1.f));
        Edge(ClampedMin, FVector2D(1.f, Span.Y));
        Edge(FVector2D(ClampedMax.X - 1.f, ClampedMin.Y), FVector2D(1.f, Span.Y));
        return LayerId + 1;
    }

private:
    bool bHasTarget = false;
    FVector2D TargetPosition = FVector2D::ZeroVector;
    FVector2D TargetSize = FVector2D::ZeroVector;
};

void UPaxFocusOverlay::SetTarget(const FGeometry& AbsoluteGeometry)
{
    bHasTarget = true;
    TargetPosition = AbsoluteGeometry.GetAbsolutePosition();
    TargetSize = AbsoluteGeometry.GetAbsoluteSize();
    if (MyOverlay.IsValid()) { MyOverlay->SetTarget(TargetPosition, TargetSize); }
}

void UPaxFocusOverlay::ClearTarget()
{
    bHasTarget = false;
    if (MyOverlay.IsValid()) { MyOverlay->ClearTarget(); }
}

TSharedRef<SWidget> UPaxFocusOverlay::RebuildWidget()
{
    MyOverlay = SNew(SPaxFocusOverlay);
    return MyOverlay.ToSharedRef();
}

void UPaxFocusOverlay::ReleaseSlateResources(bool bReleaseChildren)
{
    Super::ReleaseSlateResources(bReleaseChildren);
    MyOverlay.Reset();
}
