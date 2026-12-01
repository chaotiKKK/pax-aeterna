#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "PaxDamageDirectionWidget.generated.h"

class APaxCampaignVisualsActor;
class APaxGalaxyPlayerController;

/** One polyline painted by the incoming-damage overlay. */
struct FPaxDamageDirectionStroke
{
	TArray<FVector2D> Points;
	float Thickness = 2.f;
	float Opacity = 1.f;
	int32 LayerOffset = 1;
	bool bNotched = false;
};

/**
 * Thin screen-space answer for incoming fire. It paints a short arc around the
 * hit player ship and, for a shooter outside the view, a chevron on the
 * inspector-safe viewport edge. Shape, not colour, carries the shield/hull
 * split: a shield is a double arc or double chevron, a hull is one notched arc
 * or chevron. There is no text and the actor caps the list at three markers.
 */
UCLASS()
class PAXGAME_API UPaxDamageDirectionWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	void SetVisuals(APaxCampaignVisualsActor* InVisuals);
	// The exact geometry NativePaint uses. They are public so visual automation
	// can prove the shield/hull split independently of the marker tint.
	static void BuildArcStrokes(const FVector2D& TargetScreen, const FVector2D& Direction,
		bool bShield, TArray<FPaxDamageDirectionStroke>& OutStrokes);
	static void BuildChevronStrokes(const FVector2D& Edge, const FVector2D& Direction,
		bool bShield, TArray<FPaxDamageDirectionStroke>& OutStrokes);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	TWeakObjectPtr<APaxCampaignVisualsActor> Visuals;
};
