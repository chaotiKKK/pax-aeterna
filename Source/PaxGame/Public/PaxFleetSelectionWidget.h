#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "PaxFleetSelectionWidget.generated.h"

/** Non-interactive overlay. It cannot capture the pointer or block a world command. */
UCLASS()
class PAXGAME_API UPaxFleetSelectionWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    void SetSelectionDisplay(int32 Count, const FString& Feedback);
    void SetMarquee(bool bVisible, FVector2D StartPixels, FVector2D EndPixels);
    void SetGamepadCursor(bool bVisible, FVector2D Pixels, bool bOverUi);
protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
        FSlateWindowElementList& Elements, int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const override;
private:
    bool bShowMarquee = false;
    bool bShowGamepadCursor = false;
    bool bCursorOverUi = false;
    FVector2D GamepadCursor = FVector2D::ZeroVector;
    FVector2D MarqueeStart = FVector2D::ZeroVector;
    FVector2D MarqueeEnd = FVector2D::ZeroVector;
};
