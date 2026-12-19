#pragma once

#include "CoreMinimal.h"
#include "Misc/Attribute.h"
#include "Styling/SlateTypes.h"

class UWidget;
class SWidget;
class UBorder;
class UButton;
class UTextBlock;
class UEditableTextBox;
class UComboBoxString;
class UProgressBar;

enum class EPaxUiTone : uint8 { Navigation, Action, Danger, Quiet };
enum class EPaxUiTheme : uint8 { FleetConsole, ImperialAtlas };
enum class EPaxUiMetric : uint8
{
    Energy, Alloys, Influence, Research, Population, Climate, Defense, Unrest,
    Food, Water, Ecology, Work, RockyWorld, OceanWorld, GasGiant, Health, Shield, Experience
};

/** Shared instrument language for campaign, arena and the shipped demo. */
struct PAXGAME_API FPaxUiTheme
{
    static EPaxUiTheme Current();
    static FLinearColor Ink();
    static FLinearColor Steel();
    static FLinearColor Ivory();
    static FLinearColor Cyan();
    static FLinearColor Amber();
    static FLinearColor Coral();
    static FLinearColor Secondary();
    static FLinearColor Ready();
    static FLinearColor Violet();
    static bool MotionEnabled();
    static FLinearColor ActionColor(FName Action);
    static FSlateFontInfo NumberFont(int32 Size);
    static FLinearColor MetricColor(EPaxUiMetric Metric);
    static bool IsMetricColor(const FLinearColor& Color);
    static EPaxUiMetric PlanetMetric(int32 TypeId);
    static FSlateFontInfo Font(int32 Size, bool bBold = false, bool bDisplay = false);
    /** Android touch targets are at least 48 dp high; desktop rows keep their compact size. */
    static constexpr float AndroidTouchTarget = 48.f;
    /** Half effect pool on Android; Windows keeps the full 200 instances. */
    static constexpr int32 ResolveEffectCapacity(bool bAndroid, int32 DesktopCapacity = 200) { return bAndroid ? DesktopCapacity / 2 : DesktopCapacity; }
    /** Borderless, padding-free button face for the clickable research banner. */
    static FButtonStyle TransparentButtonStyle();
    static const FSlateBrush& PanelBrush();
    static const FSlateBrush& SolidBrush();
    /** Opaque lower card tone for the compact row-stop; it must blend into the hull. */
    static FLinearColor MenuRowMaskColor();
    static EPaxUiTone ToneForAction(FName Action);
    static FButtonStyle ButtonStyle(EPaxUiTone Tone, bool bSelected = false);
    static void ApplyPanel(UBorder* Border, bool bSolid = false);
    static void ApplyButton(UButton* Button, EPaxUiTone Tone = EPaxUiTone::Navigation, bool bSelected = false);
    static void ApplyText(UTextBlock* Text, int32 Size, bool bSecondary = false, bool bBold = false);
    /** Preserve UMG text while using one game-owned, live themed tooltip. */
    static void SetToolTipText(UWidget* Widget, const FText& Text);
    /** Native Slate controls use the same body without changing editor defaults. */
    static void SetToolTipText(SWidget& Widget, const FText& Text);
    static TSharedRef<SWidget> MakeToolTipContent(const TAttribute<FText>& Text);
    static void ApplyMetric(UTextBlock* Text, EPaxUiMetric Metric, int32 Size, bool bBold = true);
    static void ApplyInput(UEditableTextBox* Input);
    static void ApplyChoice(UComboBoxString* Choice);
    static void ApplyProgress(UProgressBar* Progress, EPaxUiMetric Metric);
    static bool TryArt(const TCHAR* AssetName,FSlateBrush& Out,int32 Index=-1,int32 Grid=1);
    /** Cached Meshy UI atlas brush from /Game/Pax/UI/Meshy. Empty result when absent. */
    static bool MeshyArt(const TCHAR* AssetName,FSlateBrush& Out,int32 Index=-1,int32 Grid=1);
    /** Optional Meshy menu background; returns false if the texture is not cooked. */
    static bool MeshyMenuBackground(FSlateBrush& Out);
};

/** Small runtime translation layer for the core UI. Exact match; unknown text passes through. */
struct PAXGAME_API FPaxLocalization
{
    static int32 CurrentLanguage();
    static const TCHAR* LanguageLabel(int32 Language);
    static FString Translate(const FString& Text, int32 Language = -1);
    static FText Translate(const FText& Text, int32 Language = -1);
    static FString FormatArgs(const TCHAR* Format, ...);
    template <typename... ArgTypes>
    static FString Format(const TCHAR* GermanFormat, ArgTypes... Args)
    {
        const FString Localized = Translate(FString(GermanFormat));
        return FormatArgs(*Localized, Args...);
    }
};
