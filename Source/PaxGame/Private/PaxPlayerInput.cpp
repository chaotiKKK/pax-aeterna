#include "PaxPlayerInput.h"

#include "InputCoreTypes.h"
#include "InputKeyEventArgs.h"
#include "Misc/ScopeExit.h"

bool UPaxPlayerInput::InputKey(const FInputKeyEventArgs& Params)
{
    const bool bPress=Params.Event==IE_Pressed||Params.Event==IE_DoubleClick;
    const bool bDown=bPress||Params.Event==IE_Repeat;
    if (bDown||Params.Event==IE_Released)
    {
        if (Params.Key==EKeys::LeftControl) {bLeftControlHeld=bDown;}
        else if (Params.Key==EKeys::RightControl) {bRightControlHeld=bDown;}
    }
    if (bPress&&!bFleetQueueOverflow)
    {
        const FKey Digits[]={EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five,EKeys::Six,EKeys::Seven,EKeys::Eight,EKeys::Nine};
        for (int32 Index=0;Index<UE_ARRAY_COUNT(Digits);++Index)
        {
            if (Params.Key!=Digits[Index]) {continue;}
            // A malformed input flood fails closed for this batch. Normal input
            // keeps its exact per-key press order, including repeated taps.
            if (QueuedFleetPresses>=128) {DiscardFleetIntents();bFleetQueueOverflow=true;}
            else {FleetIntents[Index].Add(bLeftControlHeld||bRightControlHeld?1:0);++QueuedFleetPresses;}
            break;
        }
    }
    // Preserve Enhanced Input and every normal key/axis accumulator. No campaign
    // action is executed until the existing input binding consumes its snapshot.
    return Super::InputKey(Params);
}

bool UPaxPlayerInput::ConsumeFleetIntent(int32 Number,bool& bOutAssign)
{
    bOutAssign=false;
    if (Number<1||Number>9||bFleetQueueOverflow) {return false;}
    const int32 Index=Number-1;
    if (!FleetIntents[Index].IsValidIndex(NextFleetIntent[Index])) {return false;}
    bOutAssign=FleetIntents[Index][NextFleetIntent[Index]++]!=0;
    return true;
}

void UPaxPlayerInput::DiscardFleetIntents()
{
    for (int32 Index=0;Index<UE_ARRAY_COUNT(FleetIntents);++Index)
    {FleetIntents[Index].Reset();NextFleetIntent[Index]=0;}
    QueuedFleetPresses=0;bFleetQueueOverflow=false;
}

void UPaxPlayerInput::ProcessInputStack(const TArray<UInputComponent*>& InputComponentStack,float DeltaTime,bool bGamePaused)
{
    // Keys consumed by a higher-priority component must not leak into a later
    // frame, and repeat/reconciliation events have no fresh press snapshot.
    ON_SCOPE_EXIT {DiscardFleetIntents();};
    Super::ProcessInputStack(InputComponentStack,DeltaTime,bGamePaused);
}

void UPaxPlayerInput::FlushPressedKeys()
{
    bLeftControlHeld=bRightControlHeld=false;DiscardFleetIntents();
    Super::FlushPressedKeys();
    bLeftControlHeld=bRightControlHeld=false;DiscardFleetIntents();
}
