#pragma once

#include "CoreMinimal.h"
#include "EnhancedPlayerInput.h"
#include "PaxPlayerInput.generated.h"

/** Captures fleet-key intent before legacy chord matching collapses a frame. */
UCLASS(Transient)
class UPaxPlayerInput : public UEnhancedPlayerInput
{
    GENERATED_BODY()

public:
    virtual bool InputKey(const FInputKeyEventArgs& Params) override;
    virtual void ProcessInputStack(const TArray<UInputComponent*>& InputComponentStack,float DeltaTime,bool bGamePaused) override;
    virtual void FlushPressedKeys() override;

    /** Only an actual queued digit press may dispatch a fleet request. */
    bool ConsumeFleetIntent(int32 Number,bool& bOutAssign);

private:
    void DiscardFleetIntents();
    bool bLeftControlHeld=false;
    bool bRightControlHeld=false;
    bool bFleetQueueOverflow=false;
    int32 QueuedFleetPresses=0;
    TArray<uint8> FleetIntents[9];
    int32 NextFleetIntent[9]={};
};
