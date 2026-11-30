#pragma once

#include "CoreMinimal.h"
#include "PaxUiMotion.h"
#include "PaxNativeCueBinder.generated.h"

class UWidget;
class UPaxAppShellWidget;

/**
 * One transient binder per native control. Binding on the control itself is what
 * makes a programmatic refresh (SetSelectedOption, SetIsChecked) silent while the
 * player is focused on a different row: the emitter, not "some focused control",
 * decides whether the change was interactive.
 */
UCLASS()
class PAXGAME_API UPaxNativeCueBinder : public UObject
{
    GENERATED_BODY()
public:
    void Bind(UWidget* InControl, UPaxAppShellWidget* InShell);
    bool IsInteracting() const;
private:
    UFUNCTION() void HandleCheck(bool bChecked);
    UFUNCTION() void HandleChoice(FString Selected, ESelectInfo::Type SelectionType);
    UFUNCTION() void HandleSlide(float Value);
    UFUNCTION() void HandleText(const FText& Text, ETextCommit::Type CommitMethod);

    UPROPERTY() TObjectPtr<UWidget> Control;
    UPROPERTY() TObjectPtr<UPaxAppShellWidget> Shell;
    PaxUiMotion::FPaxCueThrottle Throttle;
};
