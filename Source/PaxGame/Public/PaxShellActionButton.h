#pragma once

#include "CoreMinimal.h"
#include "Components/Button.h"
#include "Input/Reply.h"
#include "GenericPlatform/ICursor.h"
#include "PaxShellActionButton.generated.h"

/**
 * Caption inset of the shell's row buttons and the matching nine-slice trim of the
 * Meshy button face (single source for `UPaxAppShellWidget::Button()` and the
 * button paint). The face art carries its rim, internal line and corner sparks in
 * the outer half of its 34 px art border, so a trim inside the caption inset keeps
 * every ornament at the button edge and clear of labels at every button width.
 */
inline constexpr float PaxShellButtonCaptionInsetX = 7.f;
inline constexpr float PaxShellButtonCaptionInsetY = 4.f;
inline constexpr float PaxShellButtonFaceTrimX = PaxShellButtonCaptionInsetX;
inline constexpr float PaxShellButtonFaceTrimY = PaxShellButtonCaptionInsetY;
static_assert(PaxShellButtonFaceTrimX > 0.f && PaxShellButtonFaceTrimX <= PaxShellButtonCaptionInsetX
    && PaxShellButtonFaceTrimY > 0.f && PaxShellButtonFaceTrimY <= PaxShellButtonCaptionInsetY,
    "The button face trim must stay inside the caption inset.");

class UPaxShellActionButton;
DECLARE_DELEGATE_OneParam(FPaxShellButtonAction, UPaxShellActionButton*);

/** A native catalog-row button with a stable command payload. */
UCLASS()
class PAXGAME_API UPaxShellActionButton : public UButton
{
    GENERATED_BODY()
public:
    void InitializeAction(FName InAction, int32 InId = 0, int32 InAux = 0);
    FName Action;
    int32 Id = 0;
    int32 Aux = 0;
    FPaxShellButtonAction Activated;
    /** Focus tick for the non-pointer input path; hover keeps its own cue. */
    void NotifyFocus();
    /** One paint-only flash after a real value change; never touches layout. */
    void PulseValue();
    bool IsValuePulseActive() const;
    void UseMeshyFace(bool bValue) { bUseMeshyFace=bValue; }
    bool UsesMeshyFace() const { return bUseMeshyFace; }
    void SetSelectionMarked(bool bValue) { bSelectionMarked=bValue; }
    bool IsSelectionMarked() const { return bSelectionMarked; }
    /** Themed pointer shown while hovered; unset uses Hand/SlashedCircle from the enabled state. */
    void SetCursorOverride(EMouseCursor::Type InCursor) { CursorOverride=InCursor; }
    void ClearCursorOverride() { CursorOverride.Reset(); }
    TOptional<EMouseCursor::Type> GetCursorOverride() const { return CursorOverride; }
    /** Runs the click multicast once for a press the shell held through a lock. */
    void BroadcastUserAction();
private:
    /** The real user path: asks the shell first, then broadcasts exactly once. */
    FReply SlateHandleUserClicked();
    bool bSelectionMarked=false;
    bool bUseMeshyFace=true;
    TOptional<EMouseCursor::Type> CursorOverride;
    UFUNCTION() void DispatchAction();
    UFUNCTION() void DispatchHover();
    UFUNCTION() void DispatchPressDown();
    UFUNCTION() void DispatchPressUp();
protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
};
