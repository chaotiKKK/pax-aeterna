#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Styling/SlateBrush.h"

#include "PaxUiStyle.generated.h"

class UBorder;
class UButton;
class UTextBlock;

/** Farbrollen der Art Direction (Spec §3.1). */
UENUM(BlueprintType)
enum class EPaxColorRole : uint8
{
	Empty,
	Panel,
	Edge,
	TextPrimary,
	TextSecondary,
	Concordia,
	ConcordiaLight,
	Korrath,
	KorrathLight,
	Success,
	Warning,
	Danger
};

/** Typo-Hierarchie 28/22/16/13 (Spec §3.3). */
UENUM(BlueprintType)
enum class EPaxTextRole : uint8
{
	Title,
	Header,
	Body,
	Caption
};

/** Widget-Zustaende (Spec §3.3: Hover/Pressed/Disabled). */
UENUM(BlueprintType)
enum class EPaxWidgetState : uint8
{
	Normal,
	Hover,
	Pressed,
	Disabled
};

/**
 * Task 5 (M7): zentrale UI-Art-Direction.
 *
 * Palette, Typo-Skala, Laufzeit-Brushes (Rounded-Box, keine Texturen noetig) und
 * Zustandsfarben an einer Stelle. Panels/Buttons/HUD beziehen alle Werte hier,
 * damit Labor und Spiel identisch aussehen. Zusaetzlich: WCAG-Kontrastpruefung.
 */
UCLASS()
class PAXGAME_API UPaxUiStyleLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Palette (sRGB-Werte aus Spec §3.1, als lineare Farbe). */
	static FLinearColor Color(EPaxColorRole Role);

	/** Fraktionsfarbe: 0 = Concordia (Cyan), sonst Korrath (Orange). */
	static FLinearColor FactionColor(int32 FactionId);

	/** Akzentfarbe je Fraktion (hellere Variante fuer Text/Auswahl). */
	static FLinearColor FactionAccent(int32 FactionId);

	/** Schriftgroesse der Rolle (28/22/16/13). */
	static int32 TypeSize(EPaxTextRole Role);

	/** Schriftinfo (Roboto, tabellarische Zahlen). */
	static FSlateFontInfo Font(EPaxTextRole Role);

	/** Panel-Hintergrund (9-Slice-Ersatz: Rounded Box, 72 % Deckkraft). */
	static const FSlateBrush* PanelBrush();

	/** Kopfzeilen-Brush (oben abgerundet, etwas heller). */
	static const FSlateBrush* HeaderBrush();

	/** Trennlinie (1 px, Kante). */
	static const FSlateBrush* EdgeBrush();

	/** Button-Brush je Zustand (Hover +8 %, Pressed dicke Akzentkante, Disabled 35 %). */
	static const FSlateBrush* ButtonBrush(EPaxWidgetState State);

	/** Button-Fuellfarbe je Zustand (fuer Tests/Kontrast und Textfarben). */
	static FLinearColor ButtonFill(EPaxWidgetState State);

	/** Textfarbe je Zustand. */
	static FLinearColor StateTint(EPaxWidgetState State);

	/** Uebergangsdauer fuer Zustandswechsel (Sekunden, Ease-out). */
	static float MotionSeconds() { return 0.12f; }

	/** Ease-out-Kurve (0..1). */
	static float EaseOut(float Alpha);

	/** Relative Luminanz nach WCAG 2.x. */
	static float RelativeLuminance(const FLinearColor& InColor);

	/** Kontrastverhaeltnis zweier Farben (1..21). */
	static float ContrastRatio(const FLinearColor& A, const FLinearColor& B);

	/** Kontrast-Gate (Default 4,5:1 fuer Text). */
	static bool PassesContrast(const FLinearColor& Foreground, const FLinearColor& Background, float Minimum = 4.5f);

	/** Textblock einheitlich stylen (Rolle + Farbe). */
	static void ApplyText(UTextBlock* Block, EPaxTextRole Role, EPaxColorRole ColorRole);

	/** Button-Style (alle Zustaende) setzen. */
	static void ApplyButton(UButton* Button);

	/** Panel-Rahmen (Brush + Innenabstand) setzen. */
	static void ApplyPanel(UBorder* Border);
};
