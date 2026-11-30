#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "PaxTooltipWidget.generated.h"

/** A game-owned tooltip body; the source remains the public UMG text owner. */
UCLASS(Transient)
class PAXGAME_API UPaxTooltipWidget : public UWidget
{
    GENERATED_BODY()

public:
    void SetSource(UWidget* InSource);
    UWidget* GetSource() const { return Source.Get(); }

protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;

private:
    UPROPERTY(Transient)
    TWeakObjectPtr<UWidget> Source;
};
