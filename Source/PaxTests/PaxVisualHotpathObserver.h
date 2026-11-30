#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "PaxVisualHotpathObserver.generated.h"

class UPrimitiveComponent;

/** Observes the public engine event; no production counters or test-only caches. */
UCLASS()
class UPaxVisualHotpathObserver : public UObject
{
    GENERATED_BODY()
public:
    int32 Changes = 0;
    UFUNCTION() void OnCollisionSettingsChanged(UPrimitiveComponent* ChangedComponent) { ++Changes; }
};
