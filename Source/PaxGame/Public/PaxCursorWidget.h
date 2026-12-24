#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GenericPlatform/ICursor.h"
#include "PaxCursorWidget.generated.h"

/**
 * Themed software cursor for the whole Pax viewport. Slate centers the widget
 * on the pointer, so every glyph keeps its hotspot at the widget center (24,24)
 * and the 48x48 root gives the engine a stable layout size.
 */
UCLASS()
class PAXGAME_API UPaxCursorWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    static constexpr float CursorSize = 48.f;
    void SetCursorType(EMouseCursor::Type InType) { CursorType = InType; }
    EMouseCursor::Type GetCursorType() const { return CursorType; }
    /** Cursor types that receive the themed glyph set. */
    static const TArray<EMouseCursor::Type>& ThemedCursorTypes();
protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
        FSlateWindowElementList& Elements, int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const override;
private:
    EMouseCursor::Type CursorType = EMouseCursor::Default;
};
