#pragma once
#include "CoreMinimal.h"
#include "Components/Border.h"
#include "PaxHullPanel.generated.h"

/** Native faceted hull panel using the same retained UBorder interaction and slots. */
UCLASS()
class PAXGAME_API UPaxHullPanel : public UBorder
{
    GENERATED_BODY()
public:
    /** Paint-only pointer feedback for menu cards; it never changes layout or hit bounds. */
    void SetHoverReactive(bool bValue) { bHoverReactive = bValue; }
    bool IsHoverReactive() const { return bHoverReactive; }
    /**
     * Paint-only context light: a card holding the focused row glows at a lower
     * strength than hover, so gamepad players see the group as well as the row.
     */
    void SetFocusContext(bool bValue);
    bool IsFocusContext() const { return bFocusContext; }
    /** One paint-only flash after a native control's value changed. */
    void PulseValue();
    bool IsValuePulseActive() const;
protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
private:
    bool bHoverReactive = false;
    bool bFocusContext = false;
};

/** Trim strip thickness for the meshy panel frame, derived from the content padding. Zero means the procedural plate fallback. */
PAXGAME_API FVector2f PaxPanelFrameTrim(const FMargin& Padding);
