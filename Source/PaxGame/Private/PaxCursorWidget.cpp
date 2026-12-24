#include "PaxCursorWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/SizeBox.h"
#include "Rendering/DrawElements.h"
#include "Rendering/RenderingCommon.h"
#include "Styling/CoreStyle.h"

namespace
{
    const FLinearColor CursorInk(0.015f, 0.03f, 0.06f, 0.82f);
    const FLinearColor CursorCyan(0.30f, 0.85f, 1.0f, 1.0f);
    const FLinearColor CursorAmber(1.0f, 0.72f, 0.28f, 1.0f);
    const FLinearColor CursorCoral(1.0f, 0.38f, 0.46f, 1.0f);
    const FLinearColor CursorIvory(0.94f, 0.97f, 1.0f, 1.0f);

    TArray<FVector2D> Closed(const TArray<FVector2D>& Points)
    {
        TArray<FVector2D> Result = Points;
        if (Result.Num() > 0) { Result.Add(Result[0]); }
        return Result;
    }

    TArray<FVector2D> Offset(const TArray<FVector2D>& Points, float X, float Y)
    {
        TArray<FVector2D> Result;
        Result.Reserve(Points.Num());
        for (const FVector2D& Point : Points) { Result.Add(FVector2D(Point.X + X, Point.Y + Y)); }
        return Result;
    }

    TArray<FVector2D> Ellipse(double CenterX, double CenterY, double RadiusX, double RadiusY, int32 Segments)
    {
        TArray<FVector2D> Result;
        Result.Reserve(Segments + 1);
        for (int32 Index = 0; Index <= Segments; ++Index)
        {
            const double Angle = 2.0 * 3.14159265358979323846 * double(Index) / double(Segments);
            Result.Add(FVector2D(CenterX + FMath::Cos(Angle) * RadiusX, CenterY + FMath::Sin(Angle) * RadiusY));
        }
        return Result;
    }
}

const TArray<EMouseCursor::Type>& UPaxCursorWidget::ThemedCursorTypes()
{
    static const TArray<EMouseCursor::Type> Types = {
        EMouseCursor::Default, EMouseCursor::Hand, EMouseCursor::TextEditBeam, EMouseCursor::Crosshairs,
        EMouseCursor::GrabHand, EMouseCursor::GrabHandClosed, EMouseCursor::SlashedCircle, EMouseCursor::CardinalCross,
        EMouseCursor::ResizeLeftRight, EMouseCursor::ResizeUpDown, EMouseCursor::ResizeSouthEast, EMouseCursor::ResizeSouthWest
    };
    return Types;
}

TSharedRef<SWidget> UPaxCursorWidget::RebuildWidget()
{
    if (WidgetTree && !WidgetTree->RootWidget)
    {
        USizeBox* Root = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("PaxCursorRoot"));
        Root->SetWidthOverride(CursorSize);
        Root->SetHeightOverride(CursorSize);
        Root->SetVisibility(ESlateVisibility::HitTestInvisible);
        WidgetTree->RootWidget = Root;
    }
    return Super::RebuildWidget();
}

int32 UPaxCursorWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
    FSlateWindowElementList& Elements, int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const
{
    const int32 Base = Super::NativePaint(Args, Geometry, CullingRect, Elements, LayerId, Style, bParentEnabled);
    if (CursorType == EMouseCursor::None) { return Base; }
    const FPaintGeometry PaintGeometry = Geometry.ToPaintGeometry();
    const FSlateRenderTransform& CursorRenderTransform = Geometry.GetAccumulatedRenderTransform();
    const FSlateBrush* White = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
    int32 Layer = Base + 1;

    auto Stroke = [&](const TArray<FVector2D>& Points, const FLinearColor& Color, float Width)
    {
        FSlateDrawElement::MakeLines(Elements, Layer++, PaintGeometry, Points, ESlateDrawEffect::None, CursorInk, true, Width + 3.2f);
        FSlateDrawElement::MakeLines(Elements, Layer++, PaintGeometry, Points, ESlateDrawEffect::None, Color, true, Width);
    };
    auto FillPolygon = [&](const TArray<FVector2D>& Points, const FLinearColor& Color)
    {
        if (!White || Points.Num() < 3) { return; }
        const FSlateResourceHandle& Handle = White->GetRenderingResource();
        if (!Handle.IsValid()) { return; }
        TArray<FSlateVertex> Vertices;
        TArray<SlateIndex> Indices;
        Vertices.Reserve(Points.Num());
        Indices.Reserve((Points.Num() - 2) * 3);
        const FColor Tint = Color.GetClamped(0.f, 1.f).ToFColor(true);
        for (const FVector2D& Point : Points)
        {
            Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(CursorRenderTransform,
                FVector2f(static_cast<float>(Point.X), static_cast<float>(Point.Y)), FVector2f(0.f, 0.f), Tint));
        }
        for (int32 Index = 1; Index < Points.Num() - 1; ++Index)
        {
            Indices.Add(0); Indices.Add(static_cast<SlateIndex>(Index)); Indices.Add(static_cast<SlateIndex>(Index + 1));
        }
        FSlateDrawElement::MakeCustomVerts(Elements, Layer++, Handle, Vertices, Indices, nullptr, 0, 0, ESlateDrawEffect::None);
    };
    // Arrow silhouette with hotspot at widget center (24,24); reused for the
    // default pointer and the amber interactive variant.
    const TArray<FVector2D> Arrow = {
        FVector2D(24.0, 24.0), FVector2D(24.0, 45.0), FVector2D(28.8, 40.1), FVector2D(32.4, 47.0),
        FVector2D(35.8, 45.4), FVector2D(32.1, 38.9), FVector2D(38.6, 38.9)
    };
    const auto PaintArrow = [&](const FLinearColor& Fill, const FLinearColor& Edge)
    {
        FillPolygon(Offset(Arrow, 1.3f, 1.3f), FLinearColor(0.f, 0.f, 0.f, 0.38f));
        TArray<FVector2D> DarkBorder = Closed(Arrow);
        FSlateDrawElement::MakeLines(Elements, Layer++, PaintGeometry, DarkBorder, ESlateDrawEffect::None, CursorInk, true, 4.6f);
        FillPolygon(Arrow, Fill);
        TArray<FVector2D> Outline = Closed(Arrow);
        FSlateDrawElement::MakeLines(Elements, Layer++, PaintGeometry, Outline, ESlateDrawEffect::None, Edge, true, 1.5f);
    };

    switch (CursorType)
    {
    case EMouseCursor::Default: PaintArrow(CursorIvory, CursorCyan); break;
    case EMouseCursor::Hand: PaintArrow(CursorAmber, CursorAmber); break;
    case EMouseCursor::TextEditBeam:
        Stroke({FVector2D(24.0, 11.0), FVector2D(24.0, 37.0)}, CursorIvory, 2.0f);
        Stroke({FVector2D(19.0, 11.0), FVector2D(29.0, 11.0)}, CursorIvory, 2.0f);
        Stroke({FVector2D(19.0, 37.0), FVector2D(29.0, 37.0)}, CursorIvory, 2.0f);
        break;
    case EMouseCursor::Crosshairs:
    {
        Stroke(Ellipse(24.0, 24.0, 10.5, 10.5, 28), CursorCoral, 1.8f);
        for (int32 Axis = 0; Axis < 4; ++Axis)
        {
            const double Angle = Axis * 1.57079632679489661923;
            const FVector2D Direction(FMath::Cos(Angle), FMath::Sin(Angle));
            Stroke({FVector2D(24.0, 24.0) + Direction * 6.0, FVector2D(24.0, 24.0) + Direction * 16.5}, CursorCoral, 1.8f);
        }
        FillPolygon({FVector2D(24.0, 21.6), FVector2D(26.4, 24.0), FVector2D(24.0, 26.4), FVector2D(21.6, 24.0)}, CursorIvory);
        break;
    }
    case EMouseCursor::GrabHand:
    case EMouseCursor::GrabHandClosed:
    {
        const bool bClosed = CursorType == EMouseCursor::GrabHandClosed;
        const double Span = bClosed ? 9.5 : 12.0;
        const double Arm = bClosed ? 5.5 : 7.0;
        const FLinearColor Tone = bClosed ? CursorAmber : CursorCyan;
        Stroke({FVector2D(24.0 - Span, 24.0 - Span + Arm), FVector2D(24.0 - Span, 24.0 - Span), FVector2D(24.0 - Span + Arm, 24.0 - Span)}, Tone, 2.0f);
        Stroke({FVector2D(24.0 + Span - Arm, 24.0 - Span), FVector2D(24.0 + Span, 24.0 - Span), FVector2D(24.0 + Span, 24.0 - Span + Arm)}, Tone, 2.0f);
        Stroke({FVector2D(24.0 + Span, 24.0 + Span - Arm), FVector2D(24.0 + Span, 24.0 + Span), FVector2D(24.0 + Span - Arm, 24.0 + Span)}, Tone, 2.0f);
        Stroke({FVector2D(24.0 - Span + Arm, 24.0 + Span), FVector2D(24.0 - Span, 24.0 + Span), FVector2D(24.0 - Span, 24.0 + Span - Arm)}, Tone, 2.0f);
        const TArray<FVector2D> Diamond = {FVector2D(24.0, 19.4), FVector2D(28.6, 24.0), FVector2D(24.0, 28.6), FVector2D(19.4, 24.0)};
        if (bClosed) { FillPolygon(Diamond, Tone); }
        Stroke(Closed(Diamond), bClosed ? CursorIvory : Tone, 1.8f);
        break;
    }
    case EMouseCursor::SlashedCircle:
        Stroke(Ellipse(24.0, 24.0, 11.0, 11.0, 28), CursorCoral, 2.0f);
        Stroke({FVector2D(16.4, 31.6), FVector2D(31.6, 16.4)}, CursorCoral, 2.2f);
        break;
    case EMouseCursor::CardinalCross:
        Stroke({FVector2D(24.0, 24.0), FVector2D(24.0, 10.5)}, CursorIvory, 1.8f);
        Stroke({FVector2D(24.0, 24.0), FVector2D(24.0, 37.5)}, CursorIvory, 1.8f);
        Stroke({FVector2D(24.0, 24.0), FVector2D(10.5, 24.0)}, CursorIvory, 1.8f);
        Stroke({FVector2D(24.0, 24.0), FVector2D(37.5, 24.0)}, CursorIvory, 1.8f);
        Stroke({FVector2D(20.4, 14.2), FVector2D(24.0, 10.2), FVector2D(27.6, 14.2)}, CursorCyan, 1.8f);
        Stroke({FVector2D(20.4, 33.8), FVector2D(24.0, 37.8), FVector2D(27.6, 33.8)}, CursorCyan, 1.8f);
        Stroke({FVector2D(14.2, 20.4), FVector2D(10.2, 24.0), FVector2D(14.2, 27.6)}, CursorCyan, 1.8f);
        Stroke({FVector2D(33.8, 20.4), FVector2D(37.8, 24.0), FVector2D(33.8, 27.6)}, CursorCyan, 1.8f);
        break;
    case EMouseCursor::ResizeLeftRight:
        Stroke({FVector2D(9.0, 24.0), FVector2D(39.0, 24.0)}, CursorIvory, 2.0f);
        Stroke({FVector2D(14.0, 19.6), FVector2D(9.2, 24.0), FVector2D(14.0, 28.4)}, CursorCyan, 2.0f);
        Stroke({FVector2D(34.0, 19.6), FVector2D(38.8, 24.0), FVector2D(34.0, 28.4)}, CursorCyan, 2.0f);
        break;
    case EMouseCursor::ResizeUpDown:
        Stroke({FVector2D(24.0, 9.0), FVector2D(24.0, 39.0)}, CursorIvory, 2.0f);
        Stroke({FVector2D(19.6, 14.0), FVector2D(24.0, 9.2), FVector2D(28.4, 14.0)}, CursorCyan, 2.0f);
        Stroke({FVector2D(19.6, 34.0), FVector2D(24.0, 38.8), FVector2D(28.4, 34.0)}, CursorCyan, 2.0f);
        break;
    case EMouseCursor::ResizeSouthEast:
        Stroke({FVector2D(11.0, 11.0), FVector2D(37.0, 37.0)}, CursorIvory, 2.0f);
        Stroke({FVector2D(11.0, 20.0), FVector2D(11.0, 11.0), FVector2D(20.0, 11.0)}, CursorCyan, 2.0f);
        Stroke({FVector2D(28.0, 37.0), FVector2D(37.0, 37.0), FVector2D(37.0, 28.0)}, CursorCyan, 2.0f);
        break;
    case EMouseCursor::ResizeSouthWest:
        Stroke({FVector2D(37.0, 11.0), FVector2D(11.0, 37.0)}, CursorIvory, 2.0f);
        Stroke({FVector2D(28.0, 11.0), FVector2D(37.0, 11.0), FVector2D(37.0, 20.0)}, CursorCyan, 2.0f);
        Stroke({FVector2D(20.0, 37.0), FVector2D(11.0, 37.0), FVector2D(11.0, 28.0)}, CursorCyan, 2.0f);
        break;
    default: PaintArrow(CursorIvory, CursorCyan); break;
    }
    return Layer;
}
