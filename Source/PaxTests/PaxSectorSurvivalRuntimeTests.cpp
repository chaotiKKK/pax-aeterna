#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/Player.h"
#include "UObject/StrongObjectPtr.h"
#include "PaxSectorSurvivalGameMode.h"
#include "PaxSectorSurvivalGameState.h"
#include "PaxSectorSurvivalPlayerController.h"
#include "PaxSectorSurvivalWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "HAL/PlatformProcess.h"
#include <limits>

namespace
{
struct FSurvivalWorld
{
    TStrongObjectPtr<UWorld> World;
    TStrongObjectPtr<UGameInstance> Instance;
    APaxSectorSurvivalGameMode* Mode=nullptr;
    FSurvivalWorld()
    {
        // These tests advance the real authority and read its replicated state.
        const UWorld::InitializationValues Init=UWorld::InitializationValues().AllowAudioPlayback(false)
            .InitializeScenes(false).CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
        World.Reset(UWorld::CreateWorld(EWorldType::Game,false,NAME_None,nullptr,false,ERHIFeatureLevel::Num,&Init));
        if(!World.IsValid())return;
        Instance.Reset(NewObject<UGameInstance>());World->SetGameInstance(Instance.Get());
        FURL URL;URL.AddOption(TEXT("game=/Script/PaxGame.PaxSectorSurvivalGameMode"));
        World->SetGameMode(URL);
        World->InitializeActorsForPlay(URL);
        Mode=Cast<APaxSectorSurvivalGameMode>(World->GetAuthGameMode());
    }
    ~FSurvivalWorld(){if(World.IsValid())World->DestroyWorld(false);}
    APaxSectorSurvivalPlayerController* Join()
    {
        auto* PC=World->SpawnActor<APaxSectorSurvivalPlayerController>();
        PC->SetPlayer(NewObject<UPlayer>(Instance.Get()));
        Mode->PostLogin(PC);return PC;
    }
};
}

// Break caught: trusting packet IDs/sequences, accepting NaN/out-of-range movement,
// or applying a remote input to the host rather than its authenticated controller.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSurvivalInputAuthorityTest,"Pax.Survival.Runtime.InputOwnershipAndSequence",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxSurvivalInputAuthorityTest::RunTest(const FString&)
{
    FSurvivalWorld F;
    if(!TestNotNull(TEXT("Independent real Survival GameMode"),F.Mode))return false;
    auto* Host=F.Join();auto* Client=F.Join();
    TestTrue(TEXT("Two controllers receive distinct server-owned player slots"),
        Host->GetLocalSurvivalPlayerId()==1&&Client->GetLocalSurvivalPlayerId()==2);
    TestTrue(TEXT("Host selects a baseline archetype"),F.Mode->RegisterArchetype(Host,1,{1,11,21}));
    TestTrue(TEXT("Guest selects a distinct organic baseline archetype"),F.Mode->RegisterArchetype(Client,11,{1,11,21}));
    F.Mode->StartRun(931,1);
    const auto Before=F.Mode->GetSimulation().GetState().Players;
    FPaxSurvivalInputPacket Input;Input.Sequence=1;Input.MoveX=1.f;
    TestTrue(TEXT("Authenticated guest movement is admitted"),F.Mode->AdmitInput(Client,Input));
    TestFalse(TEXT("Duplicate sequence cannot replay an input"),F.Mode->AdmitInput(Client,Input));
    Input.Sequence=2;Input.MoveX=std::numeric_limits<float>::quiet_NaN();
    TestFalse(TEXT("NaN movement is rejected without entering authority"),F.Mode->AdmitInput(Client,Input));
    Input.MoveX=1.1f;
    TestFalse(TEXT("Movement outside the input envelope is rejected"),F.Mode->AdmitInput(Client,Input));
    auto* Stranger=F.World->SpawnActor<APaxSectorSurvivalPlayerController>();Input.MoveX=-1.f;
    TestFalse(TEXT("An unregistered controller cannot inject movement"),F.Mode->AdmitInput(Stranger,Input));
    F.Mode->Tick(1.f/30.f);
    const auto& After=F.Mode->GetSimulation().GetState().Players;
    TestTrue(TEXT("Only the authenticated guest moved to the right"),After[1].Position.X>Before[1].Position.X);
    TestEqual(TEXT("Guest input cannot move host X"),After[0].Position.X,Before[0].Position.X);
    const auto* Snapshot=F.Mode->GetSurvivalState();
    TestTrue(TEXT("Actual replicated guest view acknowledges accepted input sequence"),
        Snapshot&&Snapshot->FindPlayer(2)&&Snapshot->FindPlayer(2)->InputSequence==1);
    return true;
}

// Break caught: an ability bypassing controller ownership, shared cooldowns,
// stale replicated feedback, or an invisible HUD action.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSurvivalFactionAbilityTest,"Pax.Survival.Runtime.FactionAbilitiesArePrivateAndReplicated",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxSurvivalFactionAbilityTest::RunTest(const FString&)
{
    FSurvivalWorld F;if(!TestNotNull(TEXT("Survival authority"),F.Mode))return false;
    auto* Host=F.Join();auto* Guest=F.Join();
    if(!F.Mode->RegisterArchetype(Host,1,{1,11,21})||!F.Mode->RegisterArchetype(Guest,11,{1,11,21}))return false;
    F.Mode->StartRun(8401,1);
    auto* Stranger=F.World->SpawnActor<APaxSectorSurvivalPlayerController>();
    TestFalse(TEXT("Unregistered controller cannot activate a ship ability"),F.Mode->AdmitAction(Stranger,1,EPaxSurvivalAction::Ability,0,0));
    TestTrue(TEXT("Terran pilot can activate its own ability"),F.Mode->AdmitAction(Host,1,EPaxSurvivalAction::Ability,0,0));
    const auto* Snapshot=F.Mode->GetSurvivalState();
    if(!TestNotNull(TEXT("Published ability snapshot"),Snapshot))return false;
    TestEqual(TEXT("Terran cooldown is visible in the replicated player state"),Snapshot->FindPlayer(1)->AbilityCooldownTicks,360);
    TestTrue(TEXT("The activation event reaches replicated presentation"),Snapshot->Events.ContainsByPredicate([](const auto& Event)
        {return Event.Kind==uint8(EPaxSurvivalEventKind::AbilityActivated)&&Event.PlayerId==1&&Event.DefinitionId==1;}));
    TestTrue(TEXT("Co-op guest has an independent organic ability and cooldown"),F.Mode->AdmitAction(Guest,1,EPaxSurvivalAction::Ability,0,0)
        &&Snapshot->FindPlayer(2)->AbilityCooldownTicks==420);
    FPlatformProcess::Sleep(.05f);
    TestFalse(TEXT("Cooldown rejects repeated ability activation on the same ship"),F.Mode->AdmitAction(Host,2,EPaxSurvivalAction::Ability,0,0));
    TestEqual(TEXT("Rejected repeat leaves cooldown unchanged"),Snapshot->FindPlayer(1)->AbilityCooldownTicks,360);

    TStrongObjectPtr<UPaxSectorSurvivalWidget> Hud(CreateWidget<UPaxSectorSurvivalWidget>(F.Instance.Get(),UPaxSectorSurvivalWidget::StaticClass()));
    if(!TestNotNull(TEXT("Survival HUD"),Hud.Get()))return false;
    Hud->InitWithController(Host);TSharedPtr<SWidget> Slate=Hud->TakeWidget();Hud->RefreshView();
    TArray<UWidget*> Widgets;Hud->WidgetTree->GetAllWidgets(Widgets);
    const bool bHasRaceAbility=Widgets.ContainsByPredicate([](const UWidget* Entry)
    {const auto* Label=Cast<UTextBlock>(Entry);return Label&&Label->GetText().ToString().Contains(TEXT("Ägisimpuls"));});
    TestTrue(TEXT("HUD names the chosen race ability and its control"),bHasRaceAbility);
    return true;
}

// Break caught: simulation advancing during the listen lobby or arbitrary guests
// starting a mission; inactive reserved slots must not enter enemy targeting.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSurvivalLobbyAuthorityTest,"Pax.Survival.Runtime.LobbyAndFixedClock",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxSurvivalLobbyAuthorityTest::RunTest(const FString&)
{
    FSurvivalWorld F;if(!TestNotNull(TEXT("Survival mode"),F.Mode))return false;
    auto* Host=F.Join();auto* Client=F.Join();
    const auto Before=F.Mode->GetSimulation().GetState().ElapsedTicks;
    F.Mode->Tick(.5f);
    TestEqual(TEXT("Unstarted lobby has no combat ticks"),F.Mode->GetSimulation().GetState().ElapsedTicks,Before);
    const auto* State=F.Mode->GetSurvivalState();
    if(!TestNotNull(TEXT("Authority lobby snapshot"),State))return false;
    TestEqual(TEXT("Lobby publishes the actual rules revision before the mission starts"),State->SimulationRulesVersion,4);
    TestFalse(TEXT("Guest cannot start the host's mission"),F.Mode->AdmitAction(Client,1,EPaxSurvivalAction::StartMission,0,0));
    F.Mode->RegisterArchetype(Host,1,{1,11,21});F.Mode->RegisterArchetype(Client,11,{1,11,21});
    F.Mode->StartRun(932,1);
    const auto AdvanceFrames=[&F](int32 Count){for(int32 Step=0;Step<Count;++Step)F.Mode->Tick(1.f/60.f);};
    AdvanceFrames(2);
    if(!TestTrue(TEXT("At tick one the replicated snapshot warns of two groups before any enemies exist"),
        State->ServerTick==1&&State->SpawnTelegraphs.Num()==6&&State->Enemies.IsEmpty()))return false;
    const FPaxSurvivalNetSpawnTelegraph Warning=State->SpawnTelegraphs[0];
    TestEqual(TEXT("Warnings publish the scheduled enemy arrival tick"),Warning.ArrivalTick,uint64(22));
    AdvanceFrames(40);
    TestTrue(TEXT("Immediately before arrival, the visible warning still has no active enemy"),
        State->ServerTick==21&&State->SpawnTelegraphs.ContainsByPredicate([&Warning](const auto& Entry){return Entry.Id==Warning.Id;})
        &&State->Enemies.IsEmpty());
    AdvanceFrames(2);
    const auto* Arrived=State->Enemies.FindByPredicate([&Warning](const auto& Enemy){return Enemy.Id==Warning.Id;});
    TestTrue(TEXT("The warned enemy arrives at the same tick, position and ID in the replicated snapshot"),
        State->ServerTick==Warning.ArrivalTick&&Arrived&&Arrived->DefinitionId==Warning.DefinitionId
        &&Arrived->Position.Equals(Warning.Position)&&State->SpawnTelegraphs.IsEmpty());
    AdvanceFrames(16);
    TestEqual(TEXT("One second at sixty presentation frames produces exactly thirty authority ticks"),
        F.Mode->GetSimulation().GetState().ElapsedTicks,uint64(30));
    TestTrue(TEXT("Unused capacity remains disconnected and cannot scale combat"),State&&State->Players.Num()==4
        &&State->Players[0].bConnected&&State->Players[1].bConnected&&!State->Players[2].bConnected&&!State->Players[3].bConnected);
    TestTrue(TEXT("An active entity and event snapshot is published from the actual simulation"),State
        &&State->Phase==EPaxSurvivalNetPhase::Wave&&State->Wave==1&&State->ServerTick==30&&!State->Events.IsEmpty());
    auto& MutableSimulation=const_cast<FPaxSectorSurvival&>(F.Mode->GetSimulation());
    auto& MutableState=const_cast<FPaxSurvivalState&>(MutableSimulation.GetState());
    const auto PlayerPosition=MutableState.Players.front().Position;
    MutableState.Enemies.push_back({9001,6,{PlayerPosition.X+3000,PlayerPosition.Y},650,650,0,0,0,0});
    F.Mode->Tick(1.f/30.f);
    const auto* BossTell=State->Enemies.FindByPredicate([](const auto& Enemy){return Enemy.Id==9001;});
    TestTrue(TEXT("The active boss wind-up and frozen aim are present in the replicated enemy snapshot"),
        BossTell&&BossTell->DefinitionId==6&&BossTell->AttackWindupTicks==36&&!FVector(BossTell->AttackDirection).IsNearlyZero());
    return true;
}

// Break caught: showing a shop before the real wave ends, spending another
// player's offer, advancing while a connected player is unready, or activating
// a late joiner midway through a live wave.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSurvivalRuntimeLoopTest,"Pax.Survival.Runtime.WaveShopLateJoinAndNextWave",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxSurvivalRuntimeLoopTest::RunTest(const FString&)
{
    FSurvivalWorld F;if(!TestNotNull(TEXT("Real Survival mode"),F.Mode))return false;
    auto* Host=F.Join();auto* Client=F.Join();
    F.Mode->RegisterArchetype(Host,1,{1,11,21});F.Mode->RegisterArchetype(Client,11,{1,11,21});
    F.Mode->StartRun(42,1);APaxSectorSurvivalPlayerController* Late=nullptr;
    TStrongObjectPtr<UPaxSectorSurvivalWidget> LateHud;
    TSharedPtr<SWidget> LateSlate;
    const auto HudShowsWaiting=[](const UPaxSectorSurvivalWidget* Widget){
        if(!Widget||!Widget->WidgetTree)return false;
        TArray<UWidget*> Widgets;
        Widget->WidgetTree->GetAllWidgets(Widgets);
        for(const UWidget* Entry:Widgets)
            if(const auto* Label=Cast<UTextBlock>(Entry);Label&&Label->IsVisible()
                &&Label->GetText().ToString().Contains(TEXT("Einstieg in der nächsten Werftpause")))return true;
        return false;
    };
    for(int32 Tick=0;Tick<600;++Tick)
    {
        const auto& State=F.Mode->GetSimulation().GetState();
        for(int32 Id:{1,2})
        {
            const auto& Player=State.Players[Id-1];
            const FPaxSurvivalPoint Ring[]={{7400,5400},{-7400,5400},{-7400,-5400},{7400,-5400}};
            auto Target=Ring[(State.ElapsedTicks/26+Id-1)%4];int64 Closest=1100LL*1100;
            for(const auto& Enemy:State.Enemies)
            {
                const int64 X=Player.Position.X-Enemy.Position.X,Y=Player.Position.Y-Enemy.Position.Y;
                if(X*X+Y*Y<Closest){Closest=X*X+Y*Y;Target={FMath::Clamp(Player.Position.X+int32(X)*4,-7600,7600),FMath::Clamp(Player.Position.Y+int32(Y)*4,-5650,5650)};}
            }
            FPaxSurvivalInputPacket Input;Input.Sequence=Tick+1;
            Input.MoveX=FMath::Clamp((Target.X-Player.Position.X)/1000.f,-1.f,1.f);
            Input.MoveY=FMath::Clamp((Target.Y-Player.Position.Y)/1000.f,-1.f,1.f);
            if(!F.Mode->AdmitInput(Id==1?Host:Client,Input)){AddError(TEXT("Real steering input was rejected"));return false;}
        }
        if(Tick==500)
        {
            Late=F.Join();TestEqual(TEXT("Late player gets a previously unused slot"),Late->GetLocalSurvivalPlayerId(),3);
            TestTrue(TEXT("Late player may select its own organic archetype while waiting"),F.Mode->RegisterArchetype(Late,11,{1,11,21}));
            TestFalse(TEXT("Late join cannot alter the ongoing wave's participants"),F.Mode->GetSimulation().GetState().Players[2].bConnected);
            TestFalse(TEXT("Waiting for a long wave cannot consume input sequence numbers before admission"),Late->CanSendSurvivalInput());
            const auto* Waiting=F.Mode->GetSurvivalState()->FindPlayer(3);
            TestTrue(TEXT("Waiting snapshot identifies the chosen pilot without joining combat"),
                Waiting&&Waiting->bWaitingToJoin&&!Waiting->bConnected&&Waiting->ArchetypeId==11);
            LateHud.Reset(CreateWidget<UPaxSectorSurvivalWidget>(F.Instance.Get(),UPaxSectorSurvivalWidget::StaticClass()));
            if(!TestNotNull(TEXT("Actual late join HUD"),LateHud.Get()))return false;
            LateHud->InitWithController(Late);
            LateSlate=LateHud->TakeWidget();
            LateHud->RefreshView();
            TestTrue(TEXT("Waiting player sees the next shop join reason in their HUD"),HudShowsWaiting(LateHud.Get()));
        }
        F.Mode->Tick(1.f/30.f);
    }
    auto* View=F.Mode->GetSurvivalState();
    if(!TestTrue(TEXT("Two real pilots survive their complete timed first wave into shop"),View&&View->Phase==EPaxSurvivalNetPhase::Shop&&View->ServerTick==600))return false;
    F.Mode->Tick(1.f/30.f);
    TestTrue(TEXT("Pending third pilot joins at the shop boundary with its own offers"),View->FindPlayer(3)&&View->FindPlayer(3)->bConnected&&!View->FindPlayer(3)->bWaitingToJoin
        &&View->Shop.ContainsByPredicate([](const auto& Offer){return Offer.PlayerId==3;}));
    LateHud->RefreshView();
    TestFalse(TEXT("Shop admission clears spectator status in the retained HUD"),HudShowsWaiting(LateHud.Get()));
    int32 HostOffer=0,OtherOffer=0,Price=0;
    const int32 HostCurrency=View->FindPlayer(1)->Currency,ClientCurrency=View->FindPlayer(2)->Currency;
    for(const auto& Offer:View->Shop)
    {
        if(Offer.PlayerId==2&&!OtherOffer)OtherOffer=Offer.Id;
        if(Offer.PlayerId==1&&!HostOffer&&Offer.Kind!=2&&Offer.Price<=HostCurrency){HostOffer=Offer.Id;Price=Offer.Price;}
    }
    TestTrue(TEXT("The shop exposes independently affordable host and guest offers"),HostOffer>0&&OtherOffer>0);
    TestFalse(TEXT("Guest cannot purchase the host's private shop offer"),F.Mode->AdmitAction(Client,1,EPaxSurvivalAction::Buy,HostOffer,0));
    TestTrue(TEXT("Host can buy its own authority-priced offer"),F.Mode->AdmitAction(Host,1,EPaxSurvivalAction::Buy,HostOffer,0));
    TestEqual(TEXT("The price is charged to host only"),View->FindPlayer(1)->Currency,HostCurrency-Price);
    TestEqual(TEXT("Guest currency is unchanged by another pilot's purchase"),View->FindPlayer(2)->Currency,ClientCurrency);
    FPlatformProcess::Sleep(.05f);
    TestTrue(TEXT("Host becomes ready through the validated action boundary"),F.Mode->AdmitAction(Host,2,EPaxSurvivalAction::Ready,1,0));
    TestTrue(TEXT("Guest becomes ready through its own controller"),F.Mode->AdmitAction(Client,2,EPaxSurvivalAction::Ready,1,0));
    TestTrue(TEXT("The shop waits for the connected late joiner"),View->Phase==EPaxSurvivalNetPhase::Shop&&View->Wave==1);
    TestTrue(TEXT("The final pilot's readiness starts the next wave"),F.Mode->AdmitAction(Late,1,EPaxSurvivalAction::Ready,1,0));
    TestTrue(TEXT("All clients receive one next-wave state and its synchronized event"),View->Phase==EPaxSurvivalNetPhase::Wave&&View->Wave==2&&View->PhaseTicksRemaining==690
        &&View->Events.ContainsByPredicate([](const auto& E){return E.Kind==uint8(EPaxSurvivalEventKind::WaveStarted)&&E.DefinitionId==2;}));
    TestTrue(TEXT("The admitted late pilot can begin its input stream on the next wave"),Late->CanSendSurvivalInput());
    return true;
}

// Break caught: allowing a sale from an old personal-shop view to mutate the
// current inventory. With two weapons, this first stale sale WOULD be legal in
// the domain; the adapter's expected revision must be the rejecting boundary.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSurvivalStaleSellTest,"Pax.Survival.Runtime.StaleShopRevisionCannotSellAnotherWeapon",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxSurvivalStaleSellTest::RunTest(const FString&)
{
    FSurvivalWorld F;if(!TestNotNull(TEXT("Real Survival mode"),F.Mode))return false;
    auto* Host=F.Join();auto* Client=F.Join();
    // An actually unlocked trade archetype gives a legitimate shop discount.
    if(!F.Mode->RegisterArchetype(Host,6,{1,6,11,21})||!F.Mode->RegisterArchetype(Client,11,{1,11,21}))return false;
    F.Mode->StartRun(42,6);
    for(int32 Tick=0;Tick<600;++Tick)
    {
        const auto& State=F.Mode->GetSimulation().GetState();
        for(int32 Id:{1,2})
        {
            const auto& Pilot=State.Players[Id-1];
            const FPaxSurvivalPoint Ring[]={{7400,5400},{-7400,5400},{-7400,-5400},{7400,-5400}};
            auto Target=Ring[(State.ElapsedTicks/26+Id-1)%4];int64 Closest=1100LL*1100;
            for(const auto& Enemy:State.Enemies)
            {
                const int64 X=Pilot.Position.X-Enemy.Position.X,Y=Pilot.Position.Y-Enemy.Position.Y;
                if(X*X+Y*Y<Closest){Closest=X*X+Y*Y;Target={FMath::Clamp(Pilot.Position.X+int32(X)*4,-7600,7600),FMath::Clamp(Pilot.Position.Y+int32(Y)*4,-5650,5650)};}
            }
            FPaxSurvivalInputPacket Input;Input.Sequence=Tick+1;
            Input.MoveX=FMath::Clamp((Target.X-Pilot.Position.X)/1000.f,-1.f,1.f);Input.MoveY=FMath::Clamp((Target.Y-Pilot.Position.Y)/1000.f,-1.f,1.f);
            if(!F.Mode->AdmitInput(Id==1?Host:Client,Input))return false;
        }
        F.Mode->Tick(1.f/30.f);
    }
    auto* State=F.Mode->GetSurvivalState();
    if(!TestTrue(TEXT("The real fixture reaches its first shop"),State&&State->Phase==EPaxSurvivalNetPhase::Shop))return false;
    const auto* Pilot=State->FindPlayer(1);int32 OfferId=0;
    for(const auto& Offer:State->Shop)if(Offer.PlayerId==1&&Offer.Kind==0&&Offer.DefinitionId!=Pilot->Weapons[0].WeaponId&&Offer.Price<=Pilot->Currency){OfferId=Offer.Id;break;}
    if(!TestTrue(TEXT("The real shop offers an affordable distinct second weapon"),OfferId>0))return false;
    if(!TestTrue(TEXT("A real priced purchase equips the second weapon"),F.Mode->AdmitAction(Host,1,EPaxSurvivalAction::Buy,OfferId,0,Pilot->ShopRevision)))return false;
    Pilot=State->FindPlayer(1);
    if(!TestEqual(TEXT("Sale fixture owns two real weapons"),Pilot->Weapons.Num(),2))return false;
    const int32 OldRevision=Pilot->ShopRevision,RemainingWeapon=Pilot->Weapons[1].WeaponId;
    FPlatformProcess::Sleep(.05f);
    TestTrue(TEXT("Host can ready while guest still shops"),F.Mode->AdmitAction(Host,2,EPaxSurvivalAction::Ready,1,0,Pilot->ShopRevision));
    FPlatformProcess::Sleep(.05f);Pilot=State->FindPlayer(1);
    TestTrue(TEXT("Host returns to editing its personal loadout"),F.Mode->AdmitAction(Host,3,EPaxSurvivalAction::Ready,0,0,Pilot->ShopRevision));
    FPlatformProcess::Sleep(.05f);Pilot=State->FindPlayer(1);
    TestTrue(TEXT("The authoritative domain would permit selling this slot now"),F.Mode->GetSimulation().GetWeaponSellPrice(1,0)>=0);
    TestFalse(TEXT("A stale shop revision cannot sell a weapon from the current inventory"),F.Mode->AdmitAction(Host,4,EPaxSurvivalAction::Sell,0,0,OldRevision));
    TestEqual(TEXT("Rejected stale sale preserves both weapons"),State->FindPlayer(1)->Weapons.Num(),2);
    TestTrue(TEXT("The same sale with the current revision is accepted"),F.Mode->AdmitAction(Host,4,EPaxSurvivalAction::Sell,0,0,State->FindPlayer(1)->ShopRevision));
    TestTrue(TEXT("Only the deliberately sold weapon leaves the inventory"),State->FindPlayer(1)->Weapons.Num()==1&&State->FindPlayer(1)->Weapons[0].WeaponId==RemainingWeapon);
    return true;
}
