#include "PaxFleetInput.h"
#include "Components/InputComponent.h"
#include "InputCoreTypes.h"
#include "GameFramework/PlayerController.h"
#include "PaxPlayerInput.h"

int32 PaxFleetInput::Bind(UInputComponent* Input,const FPaxFleetKeyRequest& Request)
{
    if(!Input || !Request.IsBound())return 0;
    const FKey Keys[]={EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five,EKeys::Six,EKeys::Seven,EKeys::Eight,EKeys::Nine};
    for(int32 Index=0;Index<9;++Index)for(int32 Assign=0;Assign<2;++Assign)
    {
        FInputKeyBinding Binding(FInputChord(Keys[Index],false,Assign!=0,false,false),IE_Pressed);
        const int32 Number=Index+1;
        Binding.KeyDelegate.GetDelegateForManualSet().BindLambda([Request,Number,Assign,WeakInput=TWeakObjectPtr<UInputComponent>(Input)]()
        {
            if (!WeakInput.IsValid()) {return;}
            const auto* Controller=Cast<APlayerController>(WeakInput->GetOwner());
            if (auto* PlayerInput=Controller?Cast<UPaxPlayerInput>(Controller->PlayerInput):nullptr)
            {
                bool bAssign=false;
                if (PlayerInput->ConsumeFleetIntent(Number,bAssign)) {Request.ExecuteIfBound(Number,bAssign);}
                return; // Never substitute the frame-end chord for a missing event.
            }
            Request.ExecuteIfBound(Number,Assign!=0);
        });
        Input->KeyBindings.Add(MoveTemp(Binding));
    }
    return 18;
}
