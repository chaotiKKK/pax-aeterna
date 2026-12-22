#include "PaxCombatReadoutWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "PaxUiTheme.h"
#include "Rendering/DrawElements.h"

TSharedRef<SWidget> UPaxCombatReadoutWidget::RebuildWidget()
{
	if (Label == nullptr && WidgetTree != nullptr)
	{
		Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ReadoutLabel"));
		if (Label != nullptr)
		{
			Label->SetJustification(ETextJustify::Center);
			Label->SetAutoWrapText(false);
			// A hard dark edge survives both the black void and the white core of a
			// detonation; the fill itself stays the authored hit tone.
			Label->SetShadowOffset(FVector2D(2.f, 2.f));
			Label->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, .92f));
			WidgetTree->RootWidget = Label;
		}
	}
	const TSharedRef<SWidget> Result = Super::RebuildWidget();
	Apply();
	return Result;
}

void UPaxCombatReadoutWidget::SetReadout(const FString& InText, const FLinearColor& InColor, int32 InFontSize)
{
	PendingText = InText;
	PendingColor = InColor;
	PendingFontSize = FMath::Clamp(InFontSize, 16, 48);
	Apply();
}

void UPaxCombatReadoutWidget::SetReadoutFontSize(int32 InFontSize)
{
	const int32 Clamped = FMath::Clamp(InFontSize, 12, 48);
	if (PendingFontSize == Clamped) { return; }
	PendingFontSize = Clamped;
	Apply();
}

void UPaxCombatReadoutWidget::SetReadoutOpacity(float InOpacity)
{
	PendingOpacity = FMath::Clamp(InOpacity, 0.f, 1.f);
	if (Label != nullptr) { Label->SetRenderOpacity(PendingOpacity); }
}

void UPaxCombatReadoutWidget::SetReadoutEmphasis(bool bInEmphasis)
{
	if (bPendingEmphasis == bInEmphasis) { return; }
	bPendingEmphasis = bInEmphasis;
	Apply();
}

void UPaxCombatReadoutWidget::SetReadoutMark(EPaxCombatReadoutMark InMark)
{
	if (PendingMark == InMark) { return; }
	PendingMark = InMark;
	Invalidate(EInvalidateWidgetReason::Paint);
}

int32 UPaxCombatReadoutWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
	int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	// The mark is additional shape language, not an extra layout row. It is drawn
	// before the text and entirely inside the already measured glyph box, so it can
	// never widen the readout, move its anchor or leak past the safe-area clamp.
	if (PendingMark != EPaxCombatReadoutMark::None && PendingOpacity > KINDA_SMALL_NUMBER
		&& Label != nullptr)
	{
		const FVector2D Size = AllottedGeometry.GetLocalSize();
		if (Size.X >= 10.f && Size.Y >= 10.f)
		{
			const FLinearColor Ink = PendingColor.CopyWithNewOpacity(PendingOpacity * .58f);
			constexpr float Inset = 1.5f;
			const FPaintGeometry PaintGeometry = AllottedGeometry.ToPaintGeometry();
			if (PendingMark == EPaxCombatReadoutMark::ShieldRing)
			{
				// Closed diamond: the barrier's silhouette stays distinct from a hull
				// hit even when both copies share the same fill tone.
				TArray<FVector2D> Ring;
				Ring.Reserve(5);
				Ring.Add(FVector2D(Size.X * .5f, Inset));
				Ring.Add(FVector2D(Size.X - Inset, Size.Y * .5f));
				Ring.Add(FVector2D(Size.X * .5f, Size.Y - Inset));
				Ring.Add(FVector2D(Inset, Size.Y * .5f));
				// Close the loop with a fresh point: UE 5.8 asserts when Add reads from
				// the same array that is being modified.
				Ring.Add(FVector2D(Size.X * .5f, Inset));
				FSlateDrawElement::MakeLines(OutDrawElements, LayerId, PaintGeometry, Ring,
					ESlateDrawEffect::None, Ink, true, 1.7f);
			}
			else if (PendingMark == EPaxCombatReadoutMark::ShieldBreak)
			{
				// The shield diamond, opened at both poles: two chevrons instead of one
				// sealed ring. The gap reads as a failed barrier, not as a hull hit.
				const float Gap = FMath::Clamp(Size.Y * .16f, 2.f, 7.f);
				TArray<FVector2D> Left;
				Left.Reserve(3);
				Left.Add(FVector2D(Size.X * .5f, Inset + Gap));
				Left.Add(FVector2D(Inset, Size.Y * .5f));
				Left.Add(FVector2D(Size.X * .5f, Size.Y - Inset - Gap));
				TArray<FVector2D> Right;
				Right.Reserve(3);
				Right.Add(FVector2D(Size.X * .5f, Size.Y - Inset - Gap));
				Right.Add(FVector2D(Size.X - Inset, Size.Y * .5f));
				Right.Add(FVector2D(Size.X * .5f, Inset + Gap));
				FSlateDrawElement::MakeLines(OutDrawElements, LayerId, PaintGeometry, Left,
					ESlateDrawEffect::None, Ink, true, 1.9f);
				FSlateDrawElement::MakeLines(OutDrawElements, LayerId, PaintGeometry, Right,
					ESlateDrawEffect::None, Ink, true, 1.9f);
			}
			else
			{
				// Open corner brackets: the hull reads as a frame with missing sides,
				// not as the shield's sealed ring.
				const float Arm = FMath::Clamp(Size.Y * .18f, 3.f, 8.f);
				TArray<FVector2D> Left;
				Left.Reserve(4);
				Left.Add(FVector2D(Inset + Arm, Inset));
				Left.Add(FVector2D(Inset, Inset));
				Left.Add(FVector2D(Inset, Size.Y - Inset));
				Left.Add(FVector2D(Inset + Arm, Size.Y - Inset));
				TArray<FVector2D> Right;
				Right.Reserve(4);
				Right.Add(FVector2D(Size.X - Inset - Arm, Inset));
				Right.Add(FVector2D(Size.X - Inset, Inset));
				Right.Add(FVector2D(Size.X - Inset, Size.Y - Inset));
				Right.Add(FVector2D(Size.X - Inset - Arm, Size.Y - Inset));
				FSlateDrawElement::MakeLines(OutDrawElements, LayerId, PaintGeometry, Left,
					ESlateDrawEffect::None, Ink, true, 1.7f);
				FSlateDrawElement::MakeLines(OutDrawElements, LayerId, PaintGeometry, Right,
					ESlateDrawEffect::None, Ink, true, 1.7f);
			}
		}
	}
	const int32 ContentLayer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect,
		OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	return FMath::Max(ContentLayer, LayerId);
}

void UPaxCombatReadoutWidget::Apply()
{
	if (Label == nullptr) { return; }
	Label->SetText(FText::FromString(PendingText));
	FSlateFontInfo Font = FPaxUiTheme::Font(PendingFontSize, true, false);
	Font.OutlineSettings.OutlineSize = bPendingEmphasis ? 3 : 2;
	Font.OutlineSettings.OutlineColor = FLinearColor::Black;
	Label->SetFont(Font);
	Label->SetColorAndOpacity(FSlateColor(PendingColor));
	// A result/critical gets a coloured bloom behind the same bold glyph. It is
	// still legible over a white detonation because the black outline remains.
	Label->SetShadowOffset(bPendingEmphasis ? FVector2D(3.f, 3.f) : FVector2D(2.f, 2.f));
	Label->SetShadowColorAndOpacity(bPendingEmphasis
		? FLinearColor(PendingColor.R * .38f, PendingColor.G * .38f, PendingColor.B * .38f, .78f)
		: FLinearColor(0.f, 0.f, 0.f, .92f));
	Label->SetRenderOpacity(PendingOpacity);
}
