#pragma once

#include "CoreMinimal.h"
#include "Components/Button.h"
#include "Input/Reply.h"
#include "PaxShellActionButton.generated.h"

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
    void SetSelectionMarked(bool bValue) { bSelectionMarked=bValue; }
    bool IsSelectionMarked() const { return bSelectionMarked; }
    /** Runs the click multicast once for a press the shell held through a lock. */
    void BroadcastUserAction();
private:
    /** The real user path: asks the shell first, then broadcasts exactly once. */
    FReply SlateHandleUserClicked();
    bool bSelectionMarked=false;
    UFUNCTION() void DispatchAction();
    UFUNCTION() void DispatchHover();
    UFUNCTION() void DispatchPressDown();
    UFUNCTION() void DispatchPressUp();
protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
};
