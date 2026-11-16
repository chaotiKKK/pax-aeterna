#include "PaxUiStyle.h"

#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"

namespace
{
	/** sRGB-Hex -> lineare Farbe (FColor konvertiert bereits korrekt). */
	FLinearColor Hex(int32 R, int32 G, int32 B, float Alpha = 1.0f)
	{
		FLinearColor Result = FLinearColor(FColor(static_cast<uint8>(R), static_cast<uint8>(G), static_cast<uint8>(B)));
		Result.A = Alpha;
		return Result;
	}

	FSlateBrush MakeRounded(const FLinearColor& Fill, const FVector4& Radii,
		const FLinearColor& Outline, float OutlineWidth)
	{
		FSlateBrush Brush;
		Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
		Brush.TintColor = FSlateColor(Fill);
		Brush.OutlineSettings.CornerRadii = Radii;
		Brush.OutlineSettings.Color = FSlateColor(Outline);
		Brush.OutlineSettings.Width = OutlineWidth;
		Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		return Brush;
	}

	FSlateBrush MakeRounded(const FLinearColor& Fill, float Radius,
		const FLinearColor& Outline, float OutlineWidth)
	{
		return MakeRounded(Fill, FVector4(Radius, Radius, Radius, Radius), Outline, OutlineWidth);
	}

	/** Helligkeit anheben/absenken (Hover +8 %, Pressed -10 %). */
	FLinearColor Shift(const FLinearColor& In, float Amount)
	{
		FLinearColor Out = In;
		Out.R = FMath::Clamp(In.R + Amount, 0.0f, 1.0f);
		Out.G = FMath::Clamp(In.G + Amount, 0.0f, 1.0f);
		Out.B = FMath::Clamp(In.B + Amount, 0.0f, 1.0f);
		Out.A = In.A;
		return Out;
	}

	const FLinearColor PanelFill = Hex(0x0B, 0x0F, 0x16, 0.72f);
	const FLinearColor PanelSolid = Hex(0x0B, 0x0F, 0x16, 1.0f);
	const FLinearColor EdgeColor = Hex(0x2A, 0x36, 0x48);
	const FLinearColor AccentConcordia = Hex(0x35, 0xC8, 0xFF);
	const FLinearColor AccentKorrath = Hex(0xFF, 0x6A, 0x2A);
}

FLinearColor UPaxUiStyleLibrary::Color(EPaxColorRole Role)
{
	switch (Role)
	{
	case EPaxColorRole::Empty: return Hex(0x05, 0x07, 0x0E);
	case EPaxColorRole::Panel: return PanelFill;
	case EPaxColorRole::Edge: return EdgeColor;
	case EPaxColorRole::TextPrimary: return Hex(0xE6, 0xED, 0xF7);
	case EPaxColorRole::TextSecondary: return Hex(0x8F, 0xA3, 0xBF);
	case EPaxColorRole::Concordia: return AccentConcordia;
	case EPaxColorRole::ConcordiaLight: return Hex(0xEA, 0xF7, 0xFF);
	case EPaxColorRole::Korrath: return AccentKorrath;
	case EPaxColorRole::KorrathLight: return Hex(0xFF, 0xD1, 0x66);
	case EPaxColorRole::Success: return Hex(0x56, 0xE3, 0x9F);
	case EPaxColorRole::Warning: return Hex(0xFF, 0xC2, 0x4B);
	case EPaxColorRole::Danger: return Hex(0xFF, 0x4D, 0x5E);
	default: return FLinearColor::White;
	}
}

FLinearColor UPaxUiStyleLibrary::FactionColor(int32 FactionId)
{
	return (FactionId == 0) ? Color(EPaxColorRole::Concordia) : Color(EPaxColorRole::Korrath);
}

FLinearColor UPaxUiStyleLibrary::FactionAccent(int32 FactionId)
{
	return (FactionId == 0) ? Color(EPaxColorRole::ConcordiaLight) : Color(EPaxColorRole::KorrathLight);
}

int32 UPaxUiStyleLibrary::TypeSize(EPaxTextRole Role)
{
	switch (Role)
	{
	case EPaxTextRole::Title: return 28;
	case EPaxTextRole::Header: return 22;
	case EPaxTextRole::Body: return 16;
	case EPaxTextRole::Caption: return 13;
	default: return 16;
	}
}

FSlateFontInfo UPaxUiStyleLibrary::Font(EPaxTextRole Role)
{
	// Roboto mit tabellarischen Zahlen: Slate nutzt die Engine-Default-Familie.
	return FCoreStyle::GetDefaultFontStyle(TEXT("Roboto"), static_cast<float>(TypeSize(Role)));
}

const FSlateBrush* UPaxUiStyleLibrary::PanelBrush()
{
	static const FSlateBrush Brush = MakeRounded(PanelFill, 6.0f, EdgeColor, 1.0f);
	return &Brush;
}

const FSlateBrush* UPaxUiStyleLibrary::HeaderBrush()
{
	static const FSlateBrush Brush = MakeRounded(Shift(PanelSolid, 0.02f), FVector4(6.0f, 6.0f, 0.0f, 0.0f), EdgeColor, 1.0f);
	return &Brush;
}

const FSlateBrush* UPaxUiStyleLibrary::EdgeBrush()
{
	static const FSlateBrush Brush = MakeRounded(FLinearColor(0.0f, 0.0f, 0.0f, 0.0f), 0.0f, EdgeColor, 1.0f);
	return &Brush;
}

const FSlateBrush* UPaxUiStyleLibrary::ButtonBrush(EPaxWidgetState State)
{
	static const FSlateBrush Normal = MakeRounded(ButtonFill(EPaxWidgetState::Normal), 4.0f, EdgeColor, 1.0f);
	static const FSlateBrush Hover = MakeRounded(ButtonFill(EPaxWidgetState::Hover), 4.0f, AccentConcordia, 1.0f);
	static const FSlateBrush Pressed = MakeRounded(ButtonFill(EPaxWidgetState::Pressed), 4.0f, AccentConcordia, 2.0f);
	static const FSlateBrush Disabled = MakeRounded(ButtonFill(EPaxWidgetState::Disabled), 4.0f,
		FLinearColor(EdgeColor.R, EdgeColor.G, EdgeColor.B, 0.35f), 1.0f);

	switch (State)
	{
	case EPaxWidgetState::Hover: return &Hover;
	case EPaxWidgetState::Pressed: return &Pressed;
	case EPaxWidgetState::Disabled: return &Disabled;
	default: return &Normal;
	}
}

FLinearColor UPaxUiStyleLibrary::ButtonFill(EPaxWidgetState State)
{
	switch (State)
	{
	case EPaxWidgetState::Hover: return Shift(PanelSolid, 0.09f);
	case EPaxWidgetState::Pressed: return Shift(PanelSolid, 0.01f);
	case EPaxWidgetState::Disabled: return FLinearColor(PanelSolid.R, PanelSolid.G, PanelSolid.B, 0.35f);
	default: return Shift(PanelSolid, 0.03f);
	}
}

FLinearColor UPaxUiStyleLibrary::StateTint(EPaxWidgetState State)
{
	switch (State)
	{
	case EPaxWidgetState::Hover: return Color(EPaxColorRole::TextPrimary);
	case EPaxWidgetState::Pressed: return Color(EPaxColorRole::ConcordiaLight);
	case EPaxWidgetState::Disabled: return FLinearColor(0.56f, 0.64f, 0.75f, 0.35f);
	default: return Color(EPaxColorRole::TextPrimary);
	}
}

float UPaxUiStyleLibrary::EaseOut(float Alpha)
{
	const float Clamped = FMath::Clamp(Alpha, 0.0f, 1.0f);
	const float Inverse = 1.0f - Clamped;
	return 1.0f - Inverse * Inverse * Inverse;
}

float UPaxUiStyleLibrary::RelativeLuminance(const FLinearColor& InColor)
{
	// FLinearColor ist bereits linear -> WCAG-Gewichte direkt anwenden.
	return 0.2126f * InColor.R + 0.7152f * InColor.G + 0.0722f * InColor.B;
}

float UPaxUiStyleLibrary::ContrastRatio(const FLinearColor& A, const FLinearColor& B)
{
	const float L1 = RelativeLuminance(A);
	const float L2 = RelativeLuminance(B);
	const float Lighter = FMath::Max(L1, L2);
	const float Darker = FMath::Min(L1, L2);
	return (Lighter + 0.05f) / (Darker + 0.05f);
}

bool UPaxUiStyleLibrary::PassesContrast(const FLinearColor& Foreground, const FLinearColor& Background, float Minimum)
{
	return ContrastRatio(Foreground, Background) >= Minimum;
}

void UPaxUiStyleLibrary::ApplyText(UTextBlock* Block, EPaxTextRole Role, EPaxColorRole ColorRole)
{
	if (Block == nullptr)
	{
		return;
	}
	Block->SetFont(Font(Role));
	Block->SetColorAndOpacity(FSlateColor(Color(ColorRole)));
}

void UPaxUiStyleLibrary::ApplyButton(UButton* Button)
{
	if (Button == nullptr)
	{
		return;
	}

	FButtonStyle Style;
	Style.SetNormal(*ButtonBrush(EPaxWidgetState::Normal));
	Style.SetHovered(*ButtonBrush(EPaxWidgetState::Hover));
	Style.SetPressed(*ButtonBrush(EPaxWidgetState::Pressed));
	Style.SetDisabled(*ButtonBrush(EPaxWidgetState::Disabled));
	Style.SetNormalPadding(FMargin(12.0f, 7.0f));
	Style.SetPressedPadding(FMargin(12.0f, 8.0f, 12.0f, 6.0f));
	Button->SetStyle(Style);
}

void UPaxUiStyleLibrary::ApplyPanel(UBorder* Border)
{
	if (Border == nullptr)
	{
		return;
	}
	Border->SetBrush(*PanelBrush());
	Border->SetPadding(FMargin(16.0f, 14.0f));
}
