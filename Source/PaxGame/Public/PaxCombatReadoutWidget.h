#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "PaxCombatReadoutWidget.generated.h"

class UTextBlock;

// Colour-independent identity of a damage readout. The mark is ink geometry, not
// a tint: shield hits own a closed diamond, hull hits open corner brackets, and a
// shield failure draws the same diamond with its top and bottom vertices broken out.
enum class EPaxCombatReadoutMark : uint8 { None, ShieldRing, HullBrackets, ShieldBreak };

inline FString PaxCombatReadoutMarkName(const EPaxCombatReadoutMark Mark)
{
	switch (Mark)
	{
	case EPaxCombatReadoutMark::ShieldRing: return TEXT("ShieldRing");
	case EPaxCombatReadoutMark::HullBrackets: return TEXT("HullBrackets");
	case EPaxCombatReadoutMark::ShieldBreak: return TEXT("ShieldBreak");
	default: return TEXT("None");
	}
}

/** One screen-space damage number or kill confirmation. Slate keeps it bright and
 *  depth-free, while the world anchor still comes from the campaign visuals actor. */
UCLASS()
class PAXGAME_API UPaxCombatReadoutWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	void SetReadout(const FString& InText, const FLinearColor& InColor, int32 InFontSize);
	void SetReadoutFontSize(int32 InFontSize);
	void SetReadoutOpacity(float InOpacity);
	// Kills and criticals carry a hotter, wider shadow/outline than ordinary
	// damage numbers; the fill tone still comes from the hit's own colour.
	void SetReadoutEmphasis(bool bInEmphasis);
	// Adds the shield/hull silhouette without changing the text box. The mark is
	// painted inside the measured glyph box, so the safe-area contract is untouched.
	void SetReadoutMark(EPaxCombatReadoutMark InMark);
	FString GetReadoutMarkNameForTesting() const { return PaxCombatReadoutMarkName(PendingMark); }

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	void Apply();

	UPROPERTY() TObjectPtr<UTextBlock> Label;
	FString PendingText;
	FLinearColor PendingColor = FLinearColor::White;
	int32 PendingFontSize = 28;
	float PendingOpacity = 1.f;
	bool bPendingEmphasis = false;
	EPaxCombatReadoutMark PendingMark = EPaxCombatReadoutMark::None;
};
