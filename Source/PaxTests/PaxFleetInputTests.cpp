#include "Misc/AutomationTest.h"
#include "Components/InputComponent.h"
#include "InputCoreTypes.h"
#include "PaxFleetInput.h"
#include "PaxGalaxyPlayerController.h"
#include "Engine/World.h"
#include "GameFramework/InputSettings.h"
#include "GameFramework/PlayerInput.h"
#include "InputKeyEventArgs.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxFleetNativeKeyTest,"Pax.Campaign.Input.FleetHotkeys.Bindings",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxFleetNativeKeyTest::RunTest(const FString&)
{
    UInputComponent* Input=NewObject<UInputComponent>();
    TArray<FIntPoint> Calls;
    const auto Request=FPaxFleetKeyRequest::CreateLambda([&](int32 Number,bool Assign){Calls.Add(FIntPoint(Number,Assign ? 1:0));});
    TestEqual(TEXT("Nine recall and nine assignment keys are actually installed"),PaxFleetInput::Bind(Input,Request),18);
    const TArray<FKey> Keys={EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five,EKeys::Six,EKeys::Seven,EKeys::Eight,EKeys::Nine};
    for(int32 Number=1;Number<=9;++Number)for(int32 Assign=0;Assign<=1;++Assign)
    {
        FInputKeyBinding* Binding=Input->KeyBindings.FindByPredicate([&](const FInputKeyBinding& Value)
        {
            return Value.Chord.Key==Keys[Number-1] && Value.Chord.bCtrl==(Assign!=0)
                && !Value.Chord.bShift && !Value.Chord.bAlt && !Value.Chord.bCmd && Value.KeyEvent==IE_Pressed;
        });
        if(TestNotNull(FString::Printf(TEXT("Actual chord for fleet%d assignment%d"),Number,Assign),Binding))
        {
            const int32 Before=Calls.Num();Binding->KeyDelegate.Execute(Keys[Number-1]);
            if(TestEqual(TEXT("A real bound key invokes exactly one command request"),Calls.Num(),Before+1))
                TestEqual(TEXT("The request preserves number and assignment intent"),Calls.Last(),FIntPoint(Number,Assign));
        }
    }
    TestEqual(TEXT("Missing input is a safe no-op"),PaxFleetInput::Bind(nullptr,Request),0);
    return true;
}

namespace
{
struct FFleetEventQueueFixture
{
    TStrongObjectPtr<UWorld> World;
    APaxGalaxyPlayerController* Controller=nullptr;
    UPlayerInput* PlayerInput=nullptr;
    UInputComponent* Input=nullptr;
    TArray<FIntPoint> Calls;

    bool Initialize()
    {
        // The real input stack runs without a renderer scene.
        const UWorld::InitializationValues Settings=UWorld::InitializationValues()
            .InitializeScenes(false).AllowAudioPlayback(false)
            .CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
        World.Reset(UWorld::CreateWorld(EWorldType::Game,false,NAME_None,nullptr,false,ERHIFeatureLevel::Num,&Settings));
        if (!World) {return false;}
        Controller=World->SpawnActor<APaxGalaxyPlayerController>();
        if (!Controller) {return false;}
        // Match the production controller's override, or the configured class
        // (currently EnhancedPlayerInput). No direct EnhancedInput dependency.
        UClass* InputClass=Controller->GetOverridePlayerInputClass().Get();
        if (!InputClass) {InputClass=UInputSettings::GetDefaultPlayerInputClass();}
        Controller->PlayerInput=NewObject<UPlayerInput>(Controller,InputClass);
        PlayerInput=Controller->PlayerInput;
        Input=NewObject<UInputComponent>(Controller,UInputSettings::GetDefaultInputComponentClass());
        Controller->InputComponent=Input;
        if (!PlayerInput||!Input) {return false;}
        return PaxFleetInput::Bind(Input,FPaxFleetKeyRequest::CreateLambda([this](int32 Number,bool Assign)
            {Calls.Add(FIntPoint(Number,Assign?1:0));}))==18;
    }
    void Key(const FKey& Key,EInputEvent Event)
    {
        // InputKey's bool reports action-map handling, not whether a legacy
        // KeyBinding was queued, so assertions inspect the dispatched request.
        PlayerInput->InputKey(FInputKeyEventArgs::CreateSimulated(Key,Event,Event==IE_Released?0.f:1.f));
    }
    void Frame(bool bWithBindings=true)
    {
        TArray<UInputComponent*> Stack;if (bWithBindings) {Stack.Add(Input);}
        PlayerInput->ProcessInputStack(Stack,1.f/60.f,false);
    }
    ~FFleetEventQueueFixture()
    {
        if (World) {World->DestroyWorld(false);World.Reset();}
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxFleetEventQueueTest,"Pax.Campaign.Input.FleetHotkeys.EventQueue",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxFleetEventQueueTest::RunTest(const FString&)
{
    const FKey Digits[]={EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five,EKeys::Six,EKeys::Seven,EKeys::Eight,EKeys::Nine};
    auto Check=[this](FFleetEventQueueFixture& Fixture,int32 Number,bool Assign,const FString& Label)
    {
        if (TestEqual(Label+TEXT(" dispatches exactly once"),Fixture.Calls.Num(),1))
            TestEqual(Label+TEXT(" preserves intent at the number-press event"),Fixture.Calls[0],FIntPoint(Number,Assign?1:0));
        const int32 Before=Fixture.Calls.Num();Fixture.Frame();
        TestEqual(Label+TEXT(" cannot dispatch again in an idle frame"),Fixture.Calls.Num(),Before);
    };
    for (const FKey Control:{EKeys::LeftControl,EKeys::RightControl})
    {
        for (int32 Index=0;Index<UE_ARRAY_COUNT(Digits);++Index)
        {
            FFleetEventQueueFixture Fixture;
            if (!TestTrue(TEXT("Fresh real configured PlayerInput and production fleet bindings"),Fixture.Initialize())) {return false;}
            Fixture.Key(Control,IE_Pressed);Fixture.Key(Digits[Index],IE_Pressed);
            Fixture.Key(Digits[Index],IE_Released);Fixture.Key(Control,IE_Released);
            Fixture.Frame();
            Check(Fixture,Index+1,true,FString::Printf(TEXT("%s + fleet%d all within one frame"),*Control.ToString(),Index+1));
        }
        {
            FFleetEventQueueFixture Fixture;if (!Fixture.Initialize()) {return false;}
            Fixture.Key(Control,IE_Pressed);Fixture.Frame();
            TestEqual(TEXT("Holding Ctrl alone has no fleet action"),Fixture.Calls.Num(),0);
            Fixture.Key(EKeys::One,IE_Pressed);Fixture.Key(EKeys::One,IE_Released);Fixture.Frame();
            Check(Fixture,1,true,TEXT("Ctrl held over a complete processing frame"));
        }
        {
            FFleetEventQueueFixture Fixture;if (!Fixture.Initialize()) {return false;}
            Fixture.Key(Control,IE_Pressed);Fixture.Frame();
            Fixture.Key(EKeys::One,IE_Pressed);Fixture.Key(EKeys::One,IE_Released);Fixture.Key(Control,IE_Released);Fixture.Frame();
            Check(Fixture,1,true,TEXT("Previously held Ctrl released after digit before processing"));
        }
        {
            FFleetEventQueueFixture Fixture;if (!Fixture.Initialize()) {return false;}
            Fixture.Key(EKeys::One,IE_Pressed);Fixture.Key(Control,IE_Pressed);Fixture.Key(EKeys::One,IE_Released);Fixture.Frame();
            Check(Fixture,1,false,TEXT("Ctrl pressed after digit cannot retroactively turn recall into assignment"));
        }
        {
            FFleetEventQueueFixture Fixture;if (!Fixture.Initialize()) {return false;}
            Fixture.Key(Control,IE_Pressed);Fixture.Key(Control,IE_Released);
            Fixture.Key(EKeys::One,IE_Pressed);Fixture.Key(EKeys::One,IE_Released);Fixture.Frame();
            Check(Fixture,1,false,TEXT("Ctrl released before digit is ordinary recall"));
        }
    }
    {
        FFleetEventQueueFixture Fixture;if (!Fixture.Initialize()) {return false;}
        Fixture.Key(EKeys::One,IE_Pressed);Fixture.Key(EKeys::One,IE_Released);Fixture.Frame();
        Check(Fixture,1,false,TEXT("Plain digit recall through the real input stack"));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxFleetEventLifecycleTest,"Pax.Campaign.Input.FleetHotkeys.Lifecycle",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxFleetEventLifecycleTest::RunTest(const FString&)
{
    {
        FFleetEventQueueFixture Fixture;if (!Fixture.Initialize()) {return false;}
        Fixture.Key(EKeys::LeftControl,IE_Pressed);Fixture.Frame();
        Fixture.PlayerInput->FlushPressedKeys();Fixture.Frame();
        Fixture.Key(EKeys::One,IE_Pressed);Fixture.Key(EKeys::One,IE_Released);Fixture.Frame();
        if (TestEqual(TEXT("Focus-loss flush permits exactly one fresh digit"),Fixture.Calls.Num(),1))
            TestEqual(TEXT("A flushed Ctrl cannot convert a fresh plain digit into assignment"),Fixture.Calls[0],FIntPoint(1,0));
    }
    {
        FFleetEventQueueFixture Fixture;if (!Fixture.Initialize()) {return false;}
        Fixture.Key(EKeys::LeftControl,IE_Pressed);Fixture.Key(EKeys::One,IE_Pressed);
        Fixture.PlayerInput->FlushPressedKeys();
        Fixture.Key(EKeys::One,IE_Released);Fixture.Key(EKeys::LeftControl,IE_Released);Fixture.Frame();
        TestEqual(TEXT("Focus-loss flush cancels a press which has not reached the input stack"),Fixture.Calls.Num(),0);
    }
    {
        FFleetEventQueueFixture Fixture;if (!Fixture.Initialize()) {return false;}
        Fixture.Key(EKeys::LeftControl,IE_Pressed);Fixture.Key(EKeys::One,IE_Pressed);
        Fixture.Key(EKeys::One,IE_Repeat);Fixture.Key(EKeys::One,IE_Repeat);Fixture.Frame();
        if (TestEqual(TEXT("A held digit with repeated OS events assigns once"),Fixture.Calls.Num(),1))
            TestEqual(TEXT("The initial digit press retains its assignment intent"),Fixture.Calls[0],FIntPoint(1,1));
        Fixture.Key(EKeys::One,IE_Repeat);Fixture.Frame();
        TestEqual(TEXT("A repeat-only frame cannot create another fleet request"),Fixture.Calls.Num(),1);
    }
    {
        FFleetEventQueueFixture Fixture;if (!Fixture.Initialize()) {return false;}
        Fixture.Key(EKeys::LeftControl,IE_Pressed);Fixture.Key(EKeys::One,IE_Pressed);Fixture.Key(EKeys::One,IE_Released);
        Fixture.Key(EKeys::LeftControl,IE_Released);Fixture.Key(EKeys::One,IE_Pressed);Fixture.Key(EKeys::One,IE_Released);Fixture.Frame();
        if (TestEqual(TEXT("Two distinct taps of the same digit in a batch dispatch twice"),Fixture.Calls.Num(),2))
        {
            TestEqual(TEXT("The first tap is assignment even after Ctrl is released"),Fixture.Calls[0],FIntPoint(1,1));
            TestEqual(TEXT("The second tap is recall in the same batch"),Fixture.Calls[1],FIntPoint(1,0));
        }
        Fixture.Frame();TestEqual(TEXT("An idle frame cannot replay either tap"),Fixture.Calls.Num(),2);
    }
    {
        FFleetEventQueueFixture Fixture;if (!Fixture.Initialize()) {return false;}
        Fixture.Key(EKeys::LeftControl,IE_Pressed);Fixture.Key(EKeys::RightControl,IE_Pressed);
        Fixture.Key(EKeys::LeftControl,IE_Released);Fixture.Key(EKeys::One,IE_Pressed);Fixture.Key(EKeys::One,IE_Released);
        Fixture.Key(EKeys::RightControl,IE_Released);Fixture.Frame();
        if (TestEqual(TEXT("Releasing one Ctrl while the other is held dispatches once"),Fixture.Calls.Num(),1))
            TestEqual(TEXT("Either physical Ctrl can preserve the digit's assignment intent"),Fixture.Calls[0],FIntPoint(1,1));
    }
    {
        FFleetEventQueueFixture Fixture;if (!Fixture.Initialize()) {return false;}
        Fixture.Key(EKeys::LeftControl,IE_Pressed);Fixture.Key(EKeys::One,IE_Pressed);Fixture.Key(EKeys::One,IE_Released);
        Fixture.Key(EKeys::LeftControl,IE_Released);Fixture.Frame(false);
        TestEqual(TEXT("A frame without the fleet input component executes no request"),Fixture.Calls.Num(),0);
        Fixture.Key(EKeys::One,IE_Pressed);Fixture.Key(EKeys::One,IE_Released);Fixture.Frame();
        if (TestEqual(TEXT("A later frame gets only its fresh press"),Fixture.Calls.Num(),1))
            TestEqual(TEXT("Unconsumed previous-frame intent cannot leak into fresh recall"),Fixture.Calls[0],FIntPoint(1,0));
    }
    return true;
}
