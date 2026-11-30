#include "PaxUiStyle.h"
#include "PaxUiTheme.h"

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

}

FLinearColor UPaxUiStyleLibrary::Color(EPaxColorRole Role)
{
	switch (Role)
	{
	case EPaxColorRole::Empty: return FPaxUiTheme::Ink();
	case EPaxColorRole::Panel: return FPaxUiTheme::PanelBrush().TintColor.GetSpecifiedColor();
	case EPaxColorRole::Edge: return FPaxUiTheme::Steel();
	case EPaxColorRole::TextPrimary: return FPaxUiTheme::Ivory();
	case EPaxColorRole::TextSecondary: return FPaxUiTheme::Secondary();
	case EPaxColorRole::Concordia: return FPaxUiTheme::Cyan();
	case EPaxColorRole::ConcordiaLight: return Hex(0xEA, 0xF7, 0xFF);
	case EPaxColorRole::Korrath: return FPaxUiTheme::Coral();
	case EPaxColorRole::KorrathLight: return Hex(0xFF, 0xD1, 0x66);
	case EPaxColorRole::Success: return FPaxUiTheme::Ready();
	case EPaxColorRole::Warning: return FPaxUiTheme::Amber();
	case EPaxColorRole::Danger: return FPaxUiTheme::Coral();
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
	return FPaxUiTheme::Font(TypeSize(Role),Role==EPaxTextRole::Header,Role==EPaxTextRole::Title||Role==EPaxTextRole::Header);
}

const FSlateBrush* UPaxUiStyleLibrary::PanelBrush()
{
	return &FPaxUiTheme::PanelBrush();
}

const FSlateBrush* UPaxUiStyleLibrary::HeaderBrush()
{
	return &FPaxUiTheme::SolidBrush();
}

const FSlateBrush* UPaxUiStyleLibrary::EdgeBrush()
{
	static FSlateBrush Brushes[2];
	const int32 Index=static_cast<int32>(FPaxUiTheme::Current());
	Brushes[Index]=MakeRounded(FLinearColor::Transparent,0.f,FPaxUiTheme::Steel(),1.f);
	return &Brushes[Index];
}

const FSlateBrush* UPaxUiStyleLibrary::ButtonBrush(EPaxWidgetState State)
{
	static FButtonStyle Styles[2];
	static bool Initialized[2]={false,false};
	const int32 Index=static_cast<int32>(FPaxUiTheme::Current());
	if(!Initialized[Index]){Styles[Index]=FPaxUiTheme::ButtonStyle(EPaxUiTone::Navigation);Initialized[Index]=true;}
	const FButtonStyle& Style=Styles[Index];

	switch (State)
	{
	case EPaxWidgetState::Hover: return &Style.Hovered;
	case EPaxWidgetState::Pressed: return &Style.Pressed;
	case EPaxWidgetState::Disabled: return &Style.Disabled;
	default: return &Style.Normal;
	}
}

FLinearColor UPaxUiStyleLibrary::ButtonFill(EPaxWidgetState State)
{
	return ButtonBrush(State)->TintColor.GetSpecifiedColor();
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

	FButtonStyle Style=FPaxUiTheme::ButtonStyle(EPaxUiTone::Navigation);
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
	FPaxUiTheme::ApplyPanel(Border);
}
