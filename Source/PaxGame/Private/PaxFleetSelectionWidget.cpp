#include "PaxFleetSelectionWidget.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

TSharedRef<SWidget> UPaxFleetSelectionWidget::RebuildWidget()
{
    SetVisibility(ESlateVisibility::HitTestInvisible);
    if (WidgetTree && !WidgetTree->RootWidget)
    {
        WidgetTree->RootWidget = WidgetTree->ConstructWidget<UCanvasPanel>();
        WidgetTree->RootWidget->SetVisibility(ESlateVisibility::HitTestInvisible);
    }
    return Super::RebuildWidget();
}

void UPaxFleetSelectionWidget::SetSelectionDisplay(int32 Count, const FString& Feedback)
{
    // Retained for native caller compatibility. Count and feedback are shown
    // once in the app shell, so this overlay only paints the selection frame.
    (void)Count;(void)Feedback;
}

void UPaxFleetSelectionWidget::SetMarquee(bool bVisible, FVector2D StartPixels, FVector2D EndPixels)
{
    if (bShowMarquee == bVisible && (!bVisible || (MarqueeStart == StartPixels && MarqueeEnd == EndPixels))) { return; }
    bShowMarquee = bVisible;
    MarqueeStart = StartPixels;
    MarqueeEnd = EndPixels;
    InvalidateLayoutAndVolatility();
}

void UPaxFleetSelectionWidget::SetGamepadCursor(bool bVisible, FVector2D Pixels, bool bOverUi)
{
    if (bShowGamepadCursor==bVisible && (!bVisible || (GamepadCursor==Pixels && bOverUi==bCursorOverUi))) { return; }
    bShowGamepadCursor=bVisible;
    GamepadCursor=Pixels;
    bCursorOverUi=bOverUi;
    InvalidateLayoutAndVolatility();
}

int32 UPaxFleetSelectionWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry,
    const FSlateRect& CullingRect, FSlateWindowElementList& Elements, int32 LayerId,
    const FWidgetStyle& Style, bool bParentEnabled) const
{
    const int32 Base = Super::NativePaint(Args, Geometry, CullingRect, Elements, LayerId, Style, bParentEnabled);
    const float Scale = FMath::Max(.01f, UWidgetLayoutLibrary::GetViewportScale(this));
    const FLinearColor Accent(.21f, .78f, 1.f, 1.f);
    const FSlateBrush* White = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
    if (bShowMarquee)
    {
        const FVector2D A(FMath::Min(MarqueeStart.X, MarqueeEnd.X) / Scale, FMath::Min(MarqueeStart.Y, MarqueeEnd.Y) / Scale);
        const FVector2D B(FMath::Max(MarqueeStart.X, MarqueeEnd.X) / Scale, FMath::Max(MarqueeStart.Y, MarqueeEnd.Y) / Scale);
        FSlateDrawElement::MakeBox(Elements, Base + 1, Geometry.ToPaintGeometry(B - A, FSlateLayoutTransform(A)), White,
            ESlateDrawEffect::None, FLinearColor(.1f, .5f, .8f, .12f));
        const TArray<FVector2D> Outline = {A, FVector2D(B.X, A.Y), B, FVector2D(A.X, B.Y), A};
        FSlateDrawElement::MakeLines(Elements, Base + 2, Geometry.ToPaintGeometry(), Outline, ESlateDrawEffect::None, Accent, true, 1.5f);
    }
    if (bShowGamepadCursor)
    {
        const FVector2D P=GamepadCursor/Scale;
        const FLinearColor Tone=bCursorOverUi ? FLinearColor(.74f,.77f,.82f,.85f) : Accent;
        const auto GeometryForCursor=Geometry.ToPaintGeometry();
        const TArray<FVector2D> Outline={P+FVector2D(-8,0),P+FVector2D(0,-8),P+FVector2D(8,0),P+FVector2D(0,8),P+FVector2D(-8,0)};
        FSlateDrawElement::MakeLines(Elements,Base+3,GeometryForCursor,Outline,ESlateDrawEffect::None,FLinearColor::Black,true,3.f);
        FSlateDrawElement::MakeLines(Elements,Base+4,GeometryForCursor,Outline,ESlateDrawEffect::None,Tone,true,1.5f);
        return Base+4;
    }
    return bShowMarquee ? Base + 2 : Base;
}
