#include "Misc/AutomationTest.h"
#include "PaxControllerInputTestAdapters.h"
#include "PaxGamepadSubsystem.h"
#include "PaxLocalCoopSubsystem.h"
#include "PaxPlayerProfileSubsystem.h"
#include "PaxSectorSurvivalGameMode.h"
#include "PaxSectorSurvivalGameState.h"
#include "PaxSectorSurvivalPlayerController.h"
#include "PaxSectorSurvivalWidget.h"
#include "PaxShellActionButton.h"
#include "Blueprint/WidgetTree.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/NetworkDelegates.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Input/Events.h"
#include "InputCoreTypes.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/Package.h"
#include "UObject/UObjectIterator.h"
#include "Widgets/SVirtualWindow.h"

namespace
{
struct FCouchFixture
{
    TStrongObjectPtr<UGameInstance> Instance;
    TStrongObjectPtr<UPaxControllerTestViewportClient> Viewport;
    TSharedPtr<SVirtualWindow> Window;
    TSharedPtr<SWidget> PriorFocus;
    UWorld* World=nullptr;
    UWorld* PriorWorld=GWorld;
    UGameViewportClient* PriorViewport=GEngine?GEngine->GameViewport:nullptr;
    FNetDelegates::FReceivedNetworkEncryptionToken PriorToken=FNetDelegates::OnReceivedNetworkEncryptionToken;
    FNetDelegates::FReceivedNetworkEncryptionAck PriorAck=FNetDelegates::OnReceivedNetworkEncryptionAck;
    FNetDelegates::FReceivedNetworkEncryptionFailure PriorFailure=FNetDelegates::OnReceivedNetworkEncryptionFailure;
    APaxSectorSurvivalGameMode* Mode=nullptr;
    FString ProfileFile;
    bool Initialize()
    {
        if(!GEngine||!FSlateApplication::IsInitialized())return false;
        PriorFocus=FSlateApplication::Get().GetKeyboardFocusedWidget();
        Instance.Reset(NewObject<UGameInstance>(GEngine));
        Instance->InitializeStandalone(MakeUniqueObjectName(GetTransientPackage(),UWorld::StaticClass(),TEXT("PaxCouchFixture")));
        World=Instance->GetWorld();if(!World)return false;
        auto* Profile=Instance->GetSubsystem<UPaxPlayerProfileSubsystem>();
        if(!Profile)return false;
        ProfileFile=FPaths::ProjectSavedDir()/TEXT("Automation/CouchCoop")/(FGuid::NewGuid().ToString(EGuidFormats::Digits)+TEXT(".profile"));
        Profile->SetProfilePathForTesting(ProfileFile);
        auto* Baseline=NewObject<UPaxPlayerProfileSubsystem>(Instance.Get());
        if(!Profile->DecodeProfile(Baseline->EncodeProfile()))return false;
        Viewport.Reset(NewObject<UPaxControllerTestViewportClient>(GEngine));Viewport->Configure(World,Instance.Get());
        Instance->GetWorldContext()->GameViewport=Viewport.Get();GEngine->GameViewport=Viewport.Get();
        Window=SNew(SVirtualWindow).Size(FVector2D(1920,1080));Window->SetContent(Viewport->GetTestLayer());
        FSlateApplication::Get().RegisterVirtualWindow(Window.ToSharedRef());
        FURL Url;Url.AddOption(TEXT("game=/Script/PaxGame.PaxSectorSurvivalGameMode"));
        Url.AddOption(TEXT("SurvivalCouchPlayers=2"));Url.AddOption(TEXT("SurvivalGuestArchetype=11"));
        World->SetGameMode(Url);World->InitializeActorsForPlay(Url);
        Mode=Cast<APaxSectorSurvivalGameMode>(World->GetAuthGameMode());
        FString Error;
        if(!Mode||!Instance->CreateLocalPlayer(FPlatformUserId::CreateFromInternalId(0),Error,true))return false;
        World->BeginPlay();
        return true;
    }
    ~FCouchFixture()
    {
        if(World)World->EndPlay(EEndPlayReason::Quit);
        if(Instance)
        {
            if(auto* Coop=Instance->GetSubsystem<UPaxLocalCoopSubsystem>())Coop->EndSession();
            for(auto* Player:Instance->GetLocalPlayers())if(Player&&Player->PlayerController)Player->PlayerController->Destroy();
        }
        if(Viewport)Viewport->ClearTestLayer();
        if(Window&&FSlateApplication::IsInitialized())FSlateApplication::Get().UnregisterVirtualWindow(Window.ToSharedRef());
        if(Instance)Instance->Shutdown();
        if(World&&GEngine){World->DestroyWorld(false);GEngine->DestroyWorldContext(World);}
        if(Viewport)Viewport->Configure(nullptr,nullptr);
        if(GEngine)GEngine->GameViewport=PriorViewport;
        GWorld=PriorWorld;
        FNetDelegates::OnReceivedNetworkEncryptionToken=PriorToken;
        FNetDelegates::OnReceivedNetworkEncryptionAck=PriorAck;
        FNetDelegates::OnReceivedNetworkEncryptionFailure=PriorFailure;
        if(FSlateApplication::IsInitialized())
        {
            FSlateApplication::Get().ClearKeyboardFocus();
            if(PriorFocus)FSlateApplication::Get().SetKeyboardFocus(PriorFocus);
        }
        if(!ProfileFile.IsEmpty())IFileManager::Get().Delete(*ProfileFile,false,true);
    }
};

FVector2D SteerToShop(const APaxSectorSurvivalGameState& State,const FPaxSurvivalNetPlayer& Player)
{
    const FVector2D Corners[]={{7400,5400},{-7400,5400},{-7400,-5400},{7400,-5400}};
    const FVector2D Position(Player.Position.X,Player.Position.Y);
    FVector2D Target=Corners[(State.ServerTick/26+Player.Id-1)%4];double Closest=1100.*1100.;
    for(const auto& Enemy:State.Enemies)
    {
        const FVector2D Away=Position-FVector2D(Enemy.Position.X,Enemy.Position.Y);
        if(Away.SizeSquared()>=Closest)continue;
        Closest=Away.SizeSquared();Target=Position+Away*4.;
        Target.X=FMath::Clamp(Target.X,-7600.,7600.);Target.Y=FMath::Clamp(Target.Y,-5650.,5650.);
    }
    const FVector2D Offset=(Target-Position)/1000.;
    return FVector2D(FMath::Clamp(Offset.X,-1.,1.),FMath::Clamp(Offset.Y,-1.,1.));
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxLocalCoopSurvivalTest,"Pax.Survival.Couch.IndependentDevicesShopAndProfile",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxLocalCoopSurvivalTest::RunTest(const FString&)
{
    FCouchFixture F;
    if(!TestTrue(TEXT("Loaded the local two-pilot arena fixture"),F.Initialize()))return false;
    auto* Coop=F.Instance->GetSubsystem<UPaxLocalCoopSubsystem>();
    auto* Pad=F.Instance->GetSubsystem<UPaxGamepadSubsystem>();
    if(!TestNotNull(TEXT("Device routing subsystem"),Pad)||!TestNotNull(TEXT("Couch session subsystem"),Coop))return false;
    auto* Host=Coop->GetSeatController(1);auto* Guest=Coop->GetSeatController(2);
    const auto* State=F.Mode->GetSurvivalState();
    if(!TestTrue(TEXT("Two registered engine local players own unique authority slots and share one viewport"),
        Host&&Guest&&Host!=Guest&&Host->GetLocalPlayer()&&Guest->GetLocalPlayer()&&F.Instance->GetNumLocalPlayers()==2
        &&Host->GetLocalPlayer()->GetPlatformUserId()!=Guest->GetLocalPlayer()->GetPlatformUserId()
        &&State&&State->bLocalCoop&&State->bLobby&&F.Viewport->IsSplitscreenForceDisabled()))return false;
    Host->PlayerTick(1.f/30.f);
    Host->SubmitAction(EPaxSurvivalAction::StartMission);
    TestTrue(TEXT("One registered pilot cannot start the couch mission"),State->bLobby&&!Host->GetLastSurvivalError().IsEmpty());
    Guest->PlayerTick(1.f/30.f);
    TestTrue(TEXT("Both players have independently registered selected archetypes before host start"),
        State->bLobby&&State->FindPlayer(1)&&State->FindPlayer(2)&&State->FindPlayer(1)->ArchetypeId==1
        &&State->FindPlayer(2)->ArchetypeId==11&&State->FindPlayer(1)->bReady&&State->FindPlayer(2)->bReady);
    UPaxSectorSurvivalWidget* Hud=nullptr;int32 HudCount=0;
    for(TObjectIterator<UPaxSectorSurvivalWidget> It;It;++It)
        if(It->IsInViewport()&&(It->GetOwningPlayer()==Host||It->GetOwningPlayer()==Guest))
        {Hud=*It;++HudCount;}
    if(!TestTrue(TEXT("One actual shared HUD owned by primary"),HudCount==1&&Hud&&Hud->GetOwningPlayer()==Host))return false;
    FPlatformProcess::Sleep(.06f);
    if(!TestTrue(TEXT("Host action starts two-player wave"),Host->SubmitAction(EPaxSurvivalAction::StartMission)&&!State->bLobby))return false;
    const FVector Before1=State->FindPlayer(1)->Position,Before2=State->FindPlayer(2)->Position;
    const auto Device1=FInputDeviceId::CreateFromInternalId(209),Device2=FInputDeviceId::CreateFromInternalId(210);
    TestEqual(TEXT("First real Slate device event maps to seat one"),
        Pad->RouteAnalogEvent(FAnalogInputEvent(EKeys::Gamepad_LeftY,FModifierKeysState(),Device1,false,0,0,1.f,TOptional<int32>(0))),1);
    TestEqual(TEXT("Other Slate device event maps independently to seat two"),
        Pad->RouteAnalogEvent(FAnalogInputEvent(EKeys::Gamepad_LeftY,FModifierKeysState(),Device2,false,0,0,-1.f,TOptional<int32>(0))),2);
    Pad->PublishSurvivalInput();Host->PlayerTick(1.f/30.f);Guest->PlayerTick(1.f/30.f);F.Mode->Tick(1.f/30.f);
    const auto* One=State->FindPlayer(1);const auto* Two=State->FindPlayer(2);
    if(!TestTrue(TEXT("Different device events move the actual two ships in opposite directions with owned ACKs"),
        One&&Two&&One->Position.X>Before1.X&&Two->Position.X<Before2.X&&One->InputSequence>0&&Two->InputSequence>0))return false;
    FPlatformProcess::Sleep(.06f);
    const FKeyEvent AbilityPress(EKeys::Gamepad_LeftShoulder,FModifierKeysState(),Device2,false,0,0,TOptional<int32>(0));
    FSlateApplication::Get().ProcessKeyDownEvent(AbilityPress);
    FSlateApplication::Get().ProcessKeyUpEvent(AbilityPress);
    TestTrue(TEXT("A real left-bumper Slate event from device two activates only the organic ship"),
        State->FindPlayer(1)->AbilityCooldownTicks==0&&State->FindPlayer(2)->AbilityCooldownTicks==420
        &&State->Events.ContainsByPredicate([](const auto& Event){return Event.Kind==uint8(EPaxSurvivalEventKind::AbilityActivated)
            &&Event.PlayerId==2&&Event.DefinitionId==2;}));
    Coop->SetActiveMenuSeat(1);Hud->RefreshView();
    UPaxShellActionButton* AbilityButton=nullptr;
    Hud->WidgetTree->ForEachWidget([&](UWidget* Widget)
    {if(auto* Button=Cast<UPaxShellActionButton>(Widget);Button&&Button->Action==TEXT("Ability"))AbilityButton=Button;});
    if(!TestTrue(TEXT("The shared HUD exposes an enabled race ability for the active first pilot"),AbilityButton&&AbilityButton->GetIsEnabled()))return false;
    AbilityButton->OnClicked.Broadcast();
    TestTrue(TEXT("Clicking the shared HUD activates only the terran ship"),
        State->FindPlayer(1)->AbilityCooldownTicks==360&&State->FindPlayer(2)->AbilityCooldownTicks==420
        &&State->Events.ContainsByPredicate([](const auto& Event){return Event.Kind==uint8(EPaxSurvivalEventKind::AbilityActivated)
            &&Event.PlayerId==1&&Event.DefinitionId==1;}));
    FPaxSurvivalInputPacket Replay;Replay.Sequence=Two->InputSequence;Replay.MoveX=1.f;
    TestFalse(TEXT("Guest cannot replay a previously accepted sequence"),F.Mode->AdmitInput(Guest,Replay));
    Pad->HandleDeviceConnection(EInputDeviceConnectionState::Disconnected,Host->GetLocalPlayer()->GetPlatformUserId(),Device1);
    Pad->HandleDeviceConnection(EInputDeviceConnectionState::Disconnected,Guest->GetLocalPlayer()->GetPlatformUserId(),Device2);
    Pad->PublishSurvivalInput();
    TestTrue(TEXT("Device unplug neutralises each held movement without replacing either local ship"),
        Host->GetMoveInput().IsNearlyZero()&&Guest->GetMoveInput().IsNearlyZero()&&State->FindPlayer(1)->bConnected&&State->FindPlayer(2)->bConnected);
    Host->HandleControllerMenuButton(false);
    TestTrue(TEXT("The shared pause menu gates both local ships"),State->bSoloPaused&&!Host->CanSendSurvivalInput()&&!Guest->CanSendSurvivalInput());
    Coop->SetActiveMenuSeat(2);Host->HandleControllerMenuButton(true);
    TestTrue(TEXT("Resume with the other ready seat returns input to both ships"),
        !State->bSoloPaused&&Host->CanSendSurvivalInput()&&Guest->CanSendSurvivalInput());
    for(int32 Tick=1;Tick<600&&State->Phase==EPaxSurvivalNetPhase::Wave;++Tick)
    {
        Host->SetMoveInput(SteerToShop(*State,*State->FindPlayer(1)));
        Guest->SetMoveInput(SteerToShop(*State,*State->FindPlayer(2)));
        Host->PlayerTick(1.f/30.f);Guest->PlayerTick(1.f/30.f);F.Mode->Tick(1.f/30.f);
    }
    if(!TestTrue(TEXT("Two pilots reach their actual shop at tick 600"),State->Phase==EPaxSurvivalNetPhase::Shop&&State->ServerTick==600))return false;
    const auto* Offer=State->Shop.FindByPredicate([&](const auto& Candidate){
        return Candidate.PlayerId==2&&Candidate.Kind==uint8(EPaxSurvivalOfferKind::Item)&&!Candidate.bSold
            &&Candidate.Price<=State->FindPlayer(2)->Currency;});
    if(!TestNotNull(TEXT("Guest owns an affordable item"),Offer))return false;
    const int32 OfferId=Offer->Id,ItemId=Offer->DefinitionId,Cost=Offer->Price;
    const int32 BeforeCash1=State->FindPlayer(1)->Currency,BeforeCash2=State->FindPlayer(2)->Currency;
    FPlatformProcess::Sleep(.06f);
    Host->SubmitAction(EPaxSurvivalAction::Buy,OfferId);
    TestTrue(TEXT("Host cannot take guest offer"),!Host->GetLastSurvivalError().IsEmpty()
        &&State->FindPlayer(1)->Currency==BeforeCash1&&State->FindPlayer(2)->Currency==BeforeCash2);
    Coop->SetActiveMenuSeat(2);Hud->RefreshView();
    UPaxShellActionButton* Buy=nullptr;
    Hud->WidgetTree->ForEachWidget([&](UWidget* Widget){
        if(auto* Button=Cast<UPaxShellActionButton>(Widget);Button&&Button->Action==TEXT("Buy")&&Button->Id==OfferId)Buy=Button;
    });
    if(!TestTrue(TEXT("Shared shop presents the active second pilot's actual offer"),Buy&&Buy->GetIsEnabled()))return false;
    Buy->OnClicked.Broadcast();
    TestTrue(TEXT("Shop button charges and equips only player two"),State->FindPlayer(1)->Currency==BeforeCash1
        &&State->FindPlayer(2)->Currency==BeforeCash2-Cost&&State->FindPlayer(2)->Items.Contains(ItemId));
    FPlatformProcess::Sleep(.06f);
    Guest->SubmitAction(EPaxSurvivalAction::Ready,1);
    TestTrue(TEXT("One ready cannot start the next wave"),State->Phase==EPaxSurvivalNetPhase::Shop);
    Host->SubmitAction(EPaxSurvivalAction::Ready,1);
    TestTrue(TEXT("Two own ready actions start the next real wave"),State->Wave==2&&State->Phase==EPaxSurvivalNetPhase::Wave);
    auto* Profile=F.Instance->GetSubsystem<UPaxPlayerProfileSubsystem>();const int32 Runs=Profile->GetCompletedRuns();
    Guest->ClientFinishProfile({2},1,false);Host->ClientFinishProfile({},1,false);
    TestEqual(TEXT("Couch result is booked once to the original primary profile"),Profile->GetCompletedRuns(),Runs+1);
    TestFalse(TEXT("Guest callback cannot unlock a primary archetype"),Profile->GetUnlockedArchetypes().Contains(2));
    Coop->EndSession();
    TestTrue(TEXT("Returning to one viewport player restores the prior splitscreen policy"),
        F.Instance->GetNumLocalPlayers()==1&&!F.Viewport->IsSplitscreenForceDisabled());
    return true;
}
