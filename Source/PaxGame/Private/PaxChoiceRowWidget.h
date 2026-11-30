#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "PaxChoiceRowWidget.generated.h"

/** A combo row uses UUserWidget's native SObjectWidget GC ownership bridge. */
UCLASS()
class UPaxChoiceRowWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    void Configure(const FString& InText,bool bResearch);
    virtual TSharedRef<SWidget> RebuildWidget() override;
private:
    FString Text;
    bool bResearchRow=false;
};
