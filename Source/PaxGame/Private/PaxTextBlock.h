#pragma once

#include "CoreMinimal.h"
#include "Components/TextBlock.h"
#include "PaxTextBlock.generated.h"

/** Keeps native Slate text independent of an abandoned UMG leaf's brush data. */
UCLASS()
class UPaxTextBlock : public UTextBlock
{
    GENERATED_BODY()
protected:
    virtual void SynchronizeProperties() override;
    virtual void ReleaseSlateResources(bool bReleaseChildren) override;
private:
    void PreserveSlateBrush();
};
