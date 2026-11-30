#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "PaxDamageDirectionWidget.generated.h"

class APaxCampaignVisualsActor;
class APaxGalaxyPlayerController;

/**
 * Thin screen-space answer for incoming fire. It paints a short arc around the
 * hit player ship and, for a shooter outside the view, one chevron on the
 * inspector-safe viewport edge. Colour alone carries shield vs hull; there is
 * no text and the actor caps the list at three simultaneous markers.
 */
UCLASS()
class PAXGAME_API UPaxDamageDirectionWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	void SetVisuals(APaxCampaignVisualsActor* InVisuals);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	TWeakObjectPtr<APaxCampaignVisualsActor> Visuals;
};
