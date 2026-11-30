#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/NetworkDelegates.h"
#include "Engine/World.h"
#include "PaxPlayerProfileSubsystem.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "PaxGamepadSubsystem.h"
#include "Blueprint/WidgetTree.h"
#include "Components/EditableTextBox.h"
#include "Engine/GameInstance.h"
#include "FPaxResearchCatalog.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/Events.h"
#include "InputCoreTypes.h"
#include "Misc/ScopeExit.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxResearchGraphWidget.h"
#include "PaxShellActionButton.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SVirtualWindow.h"
#if PLATFORM_WINDOWS
#include "GameInputBaseModule.h"
#include "GameInputDeveloperSettings.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "Misc/ScopeLock.h"
#include "Modules/ModuleManager.h"
#endif

#if WITH_DEV_AUTOMATION_TESTS
namespace
{
FKeyEvent Button(FKey Key,FInputDeviceId Device,bool bRepeat=false)
{
    return FKeyEvent(Key,FModifierKeysState(),Device,bRepeat,0,0,TOptional<int32>(0));
}
FAnalogInputEvent Axis(FKey Key,FInputDeviceId Device,float Value)
{
    return FAnalogInputEvent(Key,FModifierKeysState(),Device,false,0,0,Value,TOptional<int32>(0));
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSameUserGamepadRoutingTest,"Pax.Input.Gamepad.DistinctDevicesSharePlatformUser",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxSameUserGamepadRoutingTest::RunTest(const FString&)
{
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxGamepadSubsystem> Input(NewObject<UPaxGamepadSubsystem>(Instance.Get()));
    const auto First=FInputDeviceId::CreateFromInternalId(701),Second=FInputDeviceId::CreateFromInternalId(702);
    TestEqual(TEXT("Axis noise never reserves a local seat"),Input->RouteAnalogEvent(Axis(EKeys::Gamepad_LeftX,First,.06f)),0);
    TestEqual(TEXT("A release without an owner never reserves a local seat"),Input->RouteButtonEvent(Button(EKeys::Gamepad_FaceButton_Bottom,First),false),0);
    const auto JoinFirst=Button(EKeys::Gamepad_FaceButton_Bottom,First);
    const auto JoinSecond=Button(EKeys::Gamepad_FaceButton_Bottom,Second);
    TestEqual(TEXT("Both real Slate events bear the same Windows-user index"),JoinFirst.GetUserIndex(),JoinSecond.GetUserIndex());
    TestEqual(TEXT("First controller claims seat one"),Input->RouteButtonEvent(JoinFirst,true),1);
    TestEqual(TEXT("Second controller independently claims seat two"),Input->RouteButtonEvent(JoinSecond,true),2);
    TestEqual(TEXT("Both connected controllers are present at once"),Input->GetConnectedSeatCount(),2);
    TestEqual(TEXT("The latest purposeful menu press owns the common menu"),Input->GetActiveMenuSeat(),2);

    TestEqual(TEXT("First movement event reaches its own seat"),Input->RouteAnalogEvent(Axis(EKeys::Gamepad_LeftX,First,.8f)),1);
    TestEqual(TEXT("Second movement event reaches its own seat"),Input->RouteAnalogEvent(Axis(EKeys::Gamepad_LeftX,Second,-.8f)),2);
    Input->RouteAnalogEvent(Axis(EKeys::Gamepad_RightY,First,.75f));
    Input->RouteAnalogEvent(Axis(EKeys::Gamepad_LeftY,First,.8f));
    const FPaxGamepadInput A=Input->GetSeatInput(1),B=Input->GetSeatInput(2);
    TestTrue(TEXT("First and second pads can move in opposite directions concurrently"),A.Move.X>0.&&B.Move.X<0.);
    TestTrue(TEXT("Diagonal movement is bounded"),A.Move.SizeSquared()<=1.0001);
    TestTrue(TEXT("Manual aim remains per device"),A.bManualAim&&A.Aim.Y>0.&&!B.bManualAim);
    TestEqual(TEXT("Movement and aim do not steal the shared menu"),Input->GetActiveMenuSeat(),2);
    Input->RouteAnalogEvent(Axis(EKeys::Gamepad_RightY,First,.04f));
    TestFalse(TEXT("Centered aim returns this player to automatic fire"),Input->GetSeatInput(1).bManualAim);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxGamepadDisconnectFocusTest,"Pax.Input.Gamepad.ReleaseDisconnectAndFocusIsolation",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxGamepadDisconnectFocusTest::RunTest(const FString&)
{
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxGamepadSubsystem> Input(NewObject<UPaxGamepadSubsystem>(Instance.Get()));
    const auto First=FInputDeviceId::CreateFromInternalId(701),Second=FInputDeviceId::CreateFromInternalId(702);
    const auto PlatformUser=FPlatformUserId::CreateFromInternalId(0);
    Input->RouteButtonEvent(Button(EKeys::Gamepad_FaceButton_Bottom,First),true);
    Input->RouteButtonEvent(Button(EKeys::Gamepad_FaceButton_Bottom,Second),true);
    Input->RouteAnalogEvent(Axis(EKeys::Gamepad_LeftX,First,.9f));
    Input->RouteAnalogEvent(Axis(EKeys::Gamepad_LeftX,Second,-.6f));

    Input->RouteButtonEvent(Button(EKeys::Gamepad_FaceButton_Bottom,First),false);
    TestFalse(TEXT("Releasing a first-controller button clears its own held state"),Input->IsHeld(1,EKeys::Gamepad_FaceButton_Bottom));
    TestTrue(TEXT("The same button remains held for the second controller"),Input->IsHeld(2,EKeys::Gamepad_FaceButton_Bottom));
    Input->HandleDeviceConnection(EInputDeviceConnectionState::Disconnected,PlatformUser,First);
    TestTrue(TEXT("Disconnect neutralizes only the device that was removed"),
        !Input->GetSeatInput(1).bConnected&&Input->GetSeatInput(1).Move.IsNearlyZero()&&Input->GetSeatInput(2).Move.X<0.);
    TestEqual(TEXT("A disconnected ID cannot resume input by a delayed axis packet"),
        Input->RouteAnalogEvent(Axis(EKeys::Gamepad_LeftX,First,1.f)),0);
    Input->HandleDeviceConnection(EInputDeviceConnectionState::Connected,PlatformUser,First);
    TestEqual(TEXT("Reconnecting the same device keeps its original seat"),
        Input->RouteAnalogEvent(Axis(EKeys::Gamepad_LeftX,First,.7f)),1);
    TestEqual(TEXT("Both controllers are still distinctly addressable"),Input->GetConnectedSeatCount(),2);
    Input->HandleApplicationActivationChanged(false);
    TestTrue(TEXT("Losing app focus clears both stick and held-button states"),
        Input->GetSeatInput(1).Move.IsNearlyZero()&&Input->GetSeatInput(2).Move.IsNearlyZero()&&!Input->IsHeld(2,EKeys::Gamepad_FaceButton_Bottom));
    TestEqual(TEXT("Background input cannot repopulate movement"),Input->RouteAnalogEvent(Axis(EKeys::Gamepad_LeftX,Second,1.f)),0);
    Input->HandleApplicationActivationChanged(true);
    TestEqual(TEXT("A release from before focus loss cannot confirm a Slate action"),
        Input->RouteButtonEvent(Button(EKeys::Gamepad_FaceButton_Bottom,Second),false),0);
    TestEqual(TEXT("A new deliberate press still works on the same device"),
        Input->RouteButtonEvent(Button(EKeys::Gamepad_FaceButton_Bottom,Second),true),2);
    TestEqual(TEXT("Fresh input resumes exactly the same seat when the app returns"),Input->RouteAnalogEvent(Axis(EKeys::Gamepad_LeftX,Second,-.8f)),2);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxGamepadShellAndTextTest,"Pax.Input.Gamepad.ShellAcceptBackAndText",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxGamepadShellAndTextTest::RunTest(const FString&)
{
    if (!FSlateApplication::IsInitialized()) { return false; }
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Campaign(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(),UPaxAppShellWidget::StaticClass()));
    if (!TestNotNull(TEXT("Real campaign shell"),Shell.Get())) { return false; }
    Shell->BindCampaign(Campaign.Get());Shell->SkipStudioIntro();
    const auto Root=Shell->TakeWidget();
    const auto Window=SNew(SVirtualWindow).Size(FVector2D(1280,720));
    Window->SetIsFocusable(true);Window->SetContent(Root);
    auto& Slate=FSlateApplication::Get();
    const auto Previous=Slate.GetKeyboardFocusedWidget();
    Slate.RegisterVirtualWindow(Window);
    ON_SCOPE_EXIT
    {
        Slate.ClearKeyboardFocus();
        Slate.UnregisterVirtualWindow(Window);
        if (Previous) { Slate.SetKeyboardFocus(Previous); }
    };
    Window->SlatePrepass(1.f);
    if (!TestTrue(TEXT("The real Slate shell is focusable"),Slate.SetKeyboardFocus(Root))) { return false; }

    const auto InputA=FInputDeviceId::CreateFromInternalId(701),InputB=FInputDeviceId::CreateFromInternalId(702);
    const auto Activate=[&](FInputDeviceId Device)
    {
        const auto Accept=Button(EKeys::Gamepad_FaceButton_Bottom,Device);
        Slate.ProcessKeyDownEvent(Accept);
        Slate.ProcessKeyUpEvent(Accept);
    };
    Shell->SetGamepadPresentation(true,false);Shell->FocusGamepadControls(true);
    Activate(InputA);
    if (!TestEqual(TEXT("Device one activates the actual Neues Spiel title button"),Shell->GetScreen(),EPaxAppScreen::NewGame)) { return false; }
    auto* Seed=Cast<UEditableTextBox>(Shell->WidgetTree->FindWidget(TEXT("SetupSeed")));
    if (!TestNotNull(TEXT("The actual seed field is still editable"),Seed)) { return false; }
    Seed->SetText(FText::FromString(TEXT("42")));Window->SlatePrepass(1.f);
    if (!TestTrue(TEXT("The real seed field takes focus"),Slate.SetKeyboardFocus(Seed->TakeWidget()))) { return false; }
    if (!TestTrue(TEXT("The focused field opens the controller text entry"),Shell->OpenGamepadTextEntry())) { return false; }
    Window->SlatePrepass(1.f);
    Activate(InputB); // the real '1' key has initial focus
    UPaxShellActionButton* Apply=nullptr;
    TArray<UWidget*> Widgets;Shell->WidgetTree->GetAllWidgets(Widgets);
    for (auto* Widget:Widgets)
    {
        auto* Action=Cast<UPaxShellActionButton>(Widget);
        if (Action&&Action->Action==TEXT("PadTextApply")) { Apply=Action; break; }
    }
    if (!TestNotNull(TEXT("Keyboard has its actual Apply action"),Apply)) { return false; }
    if (!TestTrue(TEXT("Apply is reachable through the same Slate focus"),Slate.SetKeyboardFocus(Apply->TakeWidget()))) { return false; }
    Activate(InputB);
    TestEqual(TEXT("A second device filled and confirmed the real field using the same focus user"),Seed->GetText().ToString(),FString(TEXT("421")));
    TestTrue(TEXT("Controller back returns from setup"),Shell->HandleGamepadBack());
    TestEqual(TEXT("Back routes to title"),Shell->GetScreen(),EPaxAppScreen::Title);
    TestFalse(TEXT("Controller menu traversal never starts an unrequested campaign"),Campaign->HasActiveGame());

    // Exercise the registered production Slate preprocessor, not Route* calls.
    // A digital stick-direction key must never satisfy the independent A proof.
    if(!GEngine)return false;
    UWorld* PriorWorld=GWorld;UGameViewportClient* PriorViewport=GEngine->GameViewport.Get();
    const auto PriorToken=FNetDelegates::OnReceivedNetworkEncryptionToken;
    const auto PriorAck=FNetDelegates::OnReceivedNetworkEncryptionAck;
    const auto PriorFailure=FNetDelegates::OnReceivedNetworkEncryptionFailure;
    TStrongObjectPtr<UGameInstance> ObservedInstance(NewObject<UGameInstance>(GEngine));
    ObservedInstance->InitializeStandalone(MakeUniqueObjectName(GetTransientPackage(),UWorld::StaticClass(),TEXT("PaxHardwareButtonFixture")));
    UWorld* ObservedWorld=ObservedInstance->GetWorld();
    const FString ProfileFile=FPaths::ProjectSavedDir()/TEXT("Automation/HardwareButton")/(FGuid::NewGuid().ToString(EGuidFormats::Digits)+TEXT(".profile"));
    ON_SCOPE_EXIT
    {
        if(ObservedWorld)ObservedWorld->EndPlay(EEndPlayReason::Quit);
        ObservedInstance->Shutdown();
        if(ObservedWorld){ObservedWorld->DestroyWorld(false);GEngine->DestroyWorldContext(ObservedWorld);}
        GEngine->GameViewport=PriorViewport;GWorld=PriorWorld;
        FNetDelegates::OnReceivedNetworkEncryptionToken=PriorToken;
        FNetDelegates::OnReceivedNetworkEncryptionAck=PriorAck;
        FNetDelegates::OnReceivedNetworkEncryptionFailure=PriorFailure;
        IFileManager::Get().Delete(*ProfileFile,false,true);
    };
    if(auto* Profile=ObservedInstance->GetSubsystem<UPaxPlayerProfileSubsystem>())Profile->SetProfilePathForTesting(ProfileFile);
    TStrongObjectPtr<UGameViewportClient> ObservedViewport(NewObject<UGameViewportClient>(GEngine));
    ObservedInstance->GetWorldContext()->GameViewport=ObservedViewport.Get();GEngine->GameViewport=ObservedViewport.Get();
    auto* Observer=ObservedInstance->GetSubsystem<UPaxGamepadSubsystem>();
    if(!TestNotNull(TEXT("Real game-instance input preprocessor"),Observer))return false;
    Observer->HandleApplicationActivationChanged(true);
    const auto Before=Observer->GetHardwareObservation(1);
    const auto Direction=Button(EKeys::Gamepad_LeftStick_Left,InputA);
    Slate.ProcessKeyDownEvent(Direction);
    TestTrue(TEXT("Digital stick direction retains its ordinary held routing"),Observer->IsHeld(1,EKeys::Gamepad_LeftStick_Left));
    TestEqual(TEXT("Digital stick direction cannot increment independent hardware A proof"),Observer->GetHardwareObservation(1).ButtonDownEvents,Before.ButtonDownEvents);
    TestEqual(TEXT("Digital stick direction cannot become the observed physical proof button"),Observer->GetHardwareObservation(1).LastButton,Before.LastButton);
    Slate.ProcessKeyUpEvent(Direction);
    TestFalse(TEXT("Digital stick release retains its ordinary routing"),Observer->IsHeld(1,EKeys::Gamepad_LeftStick_Left));
    const auto Accept=Button(EKeys::Gamepad_FaceButton_Bottom,InputA);
    Slate.ProcessKeyDownEvent(Accept);
    TestEqual(TEXT("A real Slate FaceButtonBottom press increments hardware A proof exactly once"),Observer->GetHardwareObservation(1).ButtonDownEvents,Before.ButtonDownEvents+uint64(1));
    TestEqual(TEXT("The proof records the required independent A key"),Observer->GetHardwareObservation(1).LastButton,EKeys::Gamepad_FaceButton_Bottom.GetFName());
    Slate.ProcessKeyUpEvent(Accept);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxGamepadResearchNodeTest,"Pax.Input.Gamepad.ResearchNodeSelection",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxGamepadResearchNodeTest::RunTest(const FString&)
{
    TStrongObjectPtr<UPaxResearchGraphWidget> Graph(NewObject<UPaxResearchGraphWidget>(GetTransientPackage()));
    const auto& Catalog=FPaxResearchCatalog::Technologies();
    if (Catalog.empty()) { return false; }
    const int32 StartingId=Catalog.front().Id;
    Graph->UpdateProjects({}, {}, StartingId);
    int32 Selected=0;
    Graph->OnProjectSelected.BindLambda([&Selected](int32 Id){ Selected=Id; });
    const auto Scene=Graph->TakeWidget();
    const auto Geometry=FGeometry::MakeRoot(FVector2D(1280,640),FSlateLayoutTransform());
    const auto Device=FInputDeviceId::CreateFromInternalId(702);
    const FKey Directions[]={EKeys::Gamepad_DPad_Right,EKeys::Gamepad_DPad_Down,EKeys::Gamepad_DPad_Left,EKeys::Gamepad_DPad_Up};
    for (FKey Direction:Directions)
    {
        TestTrue(TEXT("Graph consumes directional navigation"),Scene->OnKeyDown(Geometry,Button(Direction,Device)).IsEventHandled());
        TestTrue(TEXT("Graph consumes accept through the native node path"),Scene->OnKeyDown(Geometry,Button(EKeys::Gamepad_FaceButton_Bottom,Device)).IsEventHandled());
        if (Selected&&Selected!=StartingId) { break; }
    }
    TestTrue(TEXT("Accept confirms a different actual catalog research node"),Selected!=StartingId&&FPaxResearchCatalog::Tech(Selected)!=nullptr);
    return true;
}

#if PLATFORM_WINDOWS && GAME_INPUT_SUPPORT
namespace
{
struct FPaxGameInputDeviceObservation
{
    int32 Vendor=0,Product=0,Family=0;
    bool bVirtual=false;
};
struct FPaxGameInputEnumeration
{
    FCriticalSection Lock;
    TMap<UPTRINT,FPaxGameInputDeviceObservation> Devices;
};
void RecordGameInputHardware(FAutomationTestBase& Test,IGameInput& Input)
{
    auto Enumeration=MakeUnique<FPaxGameInputEnumeration>();
    const auto Callback=[](GameInputCallbackToken,void* Context,IGameInputDevice* Device,uint64,
        GameInputDeviceStatus Current,GameInputDeviceStatus)
    {
        if(!Device)return;
        auto& Result=*static_cast<FPaxGameInputEnumeration*>(Context);FScopeLock Lock(&Result.Lock);
        const UPTRINT Key=reinterpret_cast<UPTRINT>(Device);
        if((Current&GameInputDeviceConnected)==0){Result.Devices.Remove(Key);return;}
        const GameInputDeviceInfo* Info=nullptr;
        if(FAILED(Device->GetDeviceInfo(&Info))||!Info||(Info->supportedInput&GameInputKindGamepad)==0)return;
        Result.Devices.Add(Key,{Info->vendorId,Info->productId,int32(Info->deviceFamily),Info->deviceFamily==GameInputFamilyVirtual});
    };
    GameInputCallbackToken Token=0;
    const auto Status=Input.RegisterDeviceCallback(nullptr,GameInputKindGamepad,GameInputDeviceConnected,
        GameInputBlockingEnumeration,Enumeration.Get(),Callback,&Token);
    if(!Test.TestTrue(TEXT("Actual Windows GameInput enumerates connected gamepads"),SUCCEEDED(Status)))return;
    // Unregister waits for any concurrent callback before its stack context is
    // released. No app-local device identifier or serial is persisted.
    if(!Test.TestTrue(TEXT("Temporary hardware callback is unregistered safely"),Input.UnregisterCallback(Token)))
    {
        // On an unexpected API failure retain the context until process exit;
        // a callback must never observe freed stack or heap resources.
        (void)Enumeration.Release();return;
    }
    int32 NonVirtual=0;FString Devices;
    for(const auto& Pair:Enumeration->Devices)
    {
        const auto& Device=Pair.Value;if(!Device.bVirtual)++NonVirtual;
        if(!Devices.IsEmpty())Devices+=TEXT(",");
        Devices+=FString::Printf(TEXT("{\"vendorId\":%d,\"productId\":%d,\"family\":%d,\"virtual\":%s}"),Device.Vendor,Device.Product,Device.Family,Device.bVirtual?TEXT("true"):TEXT("false"));
    }
    Test.AddInfo(FString::Printf(TEXT("Actual GameInput connectedGamepads=%d nonVirtualGamepads=%d devices=[%s]"),Enumeration->Devices.Num(),NonVirtual,*Devices));
    if(FParse::Param(FCommandLine::Get(),TEXT("PaxRequirePhysicalGamepad")))
        Test.TestTrue(TEXT("The explicitly requested physical-gamepad probe observes a connected non-virtual GameInput gamepad"),NonVirtual>0);
    FString ReportDirectory;
    if(FParse::Value(FCommandLine::Get(),TEXT("ReportExportPath="),ReportDirectory)&&!ReportDirectory.IsEmpty())
    {
        if(!Test.TestFalse(TEXT("Hardware receipt report directory is absolute"),FPaths::IsRelative(ReportDirectory)))return;
        const FString Receipt=FPaths::Combine(ReportDirectory,TEXT("gameinput-hardware.json"));
        if(!Test.TestFalse(TEXT("Fresh hardware receipt does not overwrite earlier evidence"),IFileManager::Get().FileExists(*Receipt)))return;
        const auto* Settings=UGameInputPlatformSettings::Get();
        const FString Json=FString::Printf(TEXT("{\"schema\":1,\"kind\":\"PaxWindowsGameInputHardware\",\"gameInputApiVersion\":%d,\"interfaceAvailable\":true,\"unattendedInputOptIn\":%s,\"processGamepad\":%s,\"connectedGamepads\":%d,\"nonVirtualGamepads\":%d,\"devices\":[%s]}\n"),
            GAMEINPUT_API_VERSION,FApp::AllowUnattendedInput()?TEXT("true"):TEXT("false"),Settings&&Settings->bProcessGamepad?TEXT("true"):TEXT("false"),Enumeration->Devices.Num(),NonVirtual,*Devices);
        Test.TestTrue(TEXT("Actual connected-gamepad receipt is written into this fresh native report"),IFileManager::Get().MakeDirectory(*ReportDirectory,true)&&FFileHelper::SaveStringToFile(Json,*Receipt,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
    }
}

// GameInputCreate is asynchronous in UE 5.8. A readiness probe must allow the
// normal creation task to finish instead of racing its first engine frame.
class FPaxWaitForGameInput final : public IAutomationLatentCommand
{
public:
    explicit FPaxWaitForGameInput(FAutomationTestBase* InTest):Test(InTest),Started(FPlatformTime::Seconds()){}
    virtual bool Update() override
    {
        if(auto* Input=FGameInputBaseModule::GetGameInput())
        {Test->AddInfo(TEXT("The installed Windows GameInput runtime created a live interface."));RecordGameInputHardware(*Test,*Input);return true;}
        if(FPlatformTime::Seconds()-Started<10.)return false;
        Test->AddError(TEXT("Windows GameInput did not create a live interface within 10 seconds; inspect LogGameInput and installed runtime version."));
        return true;
    }
private:
    FAutomationTestBase* Test;
    double Started;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxWindowsGameInputConfigurationTest,"Pax.Input.Gamepad.WindowsRuntimeConfiguration",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxWindowsGameInputConfigurationTest::RunTest(const FString&)
{
    const auto* Settings=UGameInputPlatformSettings::Get();
    if(!TestNotNull(TEXT("Real active Windows platform settings instance"),Settings))return false;
    const FString Section=Settings->GetName()+TEXT(" ")+Settings->GetClass()->GetPathName();
    bool bConfigured=false;
    TestTrue(TEXT("The exact per-object runtime section explicitly enables gamepad processing"),GConfig&&GConfig->GetBool(*Section,TEXT("bProcessGamepad"),bConfigured,GInputIni)&&bConfigured);
    TestTrue(TEXT("Active runtime settings enable the gamepad capability after platform defaults"),Settings->bProcessGamepad);
    TestTrue(TEXT("Special controller capabilities require an explicit mapping"),Settings->bSpecialDevicesRequireExplicitDeviceConfiguration);
    AddInfo(FString::Printf(TEXT("Actual platform=%s object=%s section=[%s] bProcessGamepad=%d bProcessController=%d"),*Settings->GetPlatformIniName().ToString(),*Settings->GetName(),*Section,Settings->bProcessGamepad?1:0,Settings->bProcessController?1:0));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxWindowsGameInputBackendTest,"Pax.Input.Gamepad.WindowsGameInputBackend",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxWindowsGameInputBackendTest::RunTest(const FString&)
{
    const FModuleManager& Modules=FModuleManager::Get();
    TestTrue(TEXT("Engine registered the Windows GameInput module"),
        Modules.IsModuleLoaded(TEXT("GameInputWindows")));
    TestFalse(TEXT("XInput cannot emit duplicate buttons through a second module"),
        Modules.IsModuleLoaded(TEXT("XInputDevice")));
    const bool bInputSuppressedAtStartup=FParse::Param(FCommandLine::Get(),TEXT("unattended"))&&!FApp::AllowUnattendedInput();
    if(bInputSuppressedAtStartup&&!FGameInputBaseModule::GetGameInput())
    {
        AddError(TEXT("This backend probe was launched with -unattended but without -UnattendedInput. UE intentionally disables GameInput; rerun the narrow backend probe with both flags and -BENCHMARK."));
        return false;
    }
    AddCommand(new FPaxWaitForGameInput(this));
    const auto* Settings=UGameInputPlatformSettings::Get();
    TestTrue(TEXT("GameInput gamepad processing is actually enabled for Win64"),Settings&&Settings->bProcessGamepad);
    bool bDropSameUser=true;
    const bool Found=GConfig&&GConfig->GetBool(TEXT("/Script/GameInputBase.GameInputDeveloperSettings"),
        TEXT("bDoNotProcessDuplicateCapabilitiesForSingleUser"),bDropSameUser,GInputIni);
    TestTrue(TEXT("Two devices sharing the Windows user stay eligible in the same frame"),Found&&!bDropSameUser);
    return true;
}
#endif
#endif
