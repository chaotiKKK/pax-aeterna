#include "PaxCombatReadoutWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "PaxUiTheme.h"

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
