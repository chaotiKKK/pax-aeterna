#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Engine/Player.h"
#include "Engine/StaticMesh.h"
#include "UObject/StrongObjectPtr.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "PaxSectorSurvivalGameMode.h"
#include "PaxSectorSurvivalGameState.h"
#include "PaxSectorSurvivalPlayerController.h"
#include "PaxSectorSurvivalPawn.h"
#include "PaxSectorSurvivalVisuals.h"

namespace
{
struct FWeaponPathWorld
{
    TStrongObjectPtr<UWorld> World;
    TStrongObjectPtr<UGameInstance> Instance;
    APaxSectorSurvivalGameMode* Mode=nullptr;
    APaxSectorSurvivalPlayerController* Controller=nullptr;
    FWeaponPathWorld(int32 Archetype)
    {
        const auto Init=UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
        World.Reset(UWorld::CreateWorld(EWorldType::Game,false,NAME_None,nullptr,false,ERHIFeatureLevel::Num,&Init));
        Instance.Reset(NewObject<UGameInstance>());World->SetGameInstance(Instance.Get());
        FURL URL;URL.AddOption(TEXT("game=/Script/PaxGame.PaxSectorSurvivalGameMode"));World->SetGameMode(URL);World->InitializeActorsForPlay(URL);
        Mode=Cast<APaxSectorSurvivalGameMode>(World->GetAuthGameMode());
        Controller=World->SpawnActor<APaxSectorSurvivalPlayerController>();Controller->SetPlayer(NewObject<UPlayer>(Instance.Get()));Mode->PostLogin(Controller);
        Mode->StartRun(42,Archetype);
    }
    ~FWeaponPathWorld(){if(World.IsValid())World->DestroyWorld(false);}
    APaxSectorSurvivalVisuals* Present()
    {
        if(auto* Pawn=Cast<APaxSectorSurvivalPawn>(Controller->GetPawn()))
            Pawn->SetActorLocation(FVector(Mode->GetSurvivalState()->FindPlayer(1)->Position));
        auto* Visuals=World->SpawnActor<APaxSectorSurvivalVisuals>();Visuals->DispatchBeginPlay();Visuals->Tick(.001f);return Visuals;
    }
};
UInstancedStaticMeshComponent* PathPool(APaxSectorSurvivalVisuals* Visuals,const TCHAR* Name)
{
    TArray<UInstancedStaticMeshComponent*> Components;Visuals->GetComponents(Components);
    for(auto* Component:Components)if(Component->GetFName()==FName(Name))return Component;
    return nullptr;
}
FBox InstanceBounds(UInstancedStaticMeshComponent* Pool,int32 Index)
{
    FTransform Transform;if(!Pool||!Pool->GetStaticMesh()||!Pool->GetInstanceTransform(Index,Transform,true))return FBox(ForceInit);
    return Pool->GetStaticMesh()->GetBoundingBox().TransformBy(Transform).ExpandBy(1.);
}
}

// Break caught: treating a short muzzle sprite as a full beam, ignoring the
// authoritative endpoint, replaying a journal entry, or leaking its instances.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSurvivalBeamPathTest,"Pax.Survival.Presentation.AuthoritativeBeamBoundsAndLifetime",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxSurvivalBeamPathTest::RunTest(const FString&)
{
    FWeaponPathWorld F(21);
    FPaxSurvivalInputPacket Input;Input.Sequence=1;Input.bManualAim=true;Input.AimY=1.f;
    if(!TestTrue(TEXT("Real manual-aim command is admitted"),F.Mode->AdmitInput(F.Controller,Input)))return false;
    F.Mode->Tick(1.f/30.f);
    const auto* Shot=F.Mode->GetSurvivalState()->Events.FindByPredicate([](const auto& Event){return Event.Kind==uint8(EPaxSurvivalEventKind::Shot)&&Event.DefinitionId==4;});
    if(!TestNotNull(TEXT("The real prismatic weapon generated an authoritative shot"),Shot))return false;
    const auto Event=*Shot;const uint64 Hash=F.Mode->GetSimulation().StateHash();
    auto* Visuals=F.Present();auto* Pool=PathPool(Visuals,TEXT("SurvivalBeamPaths"));
    if(!TestNotNull(TEXT("Persistent beam component"),Pool))return false;
    if(!TestEqual(TEXT("One beam event creates exactly one full-length segment"),Pool->GetInstanceCount(),1))return false;
    FVector Start(Event.Position),End(Event.OtherPosition);Start.Z=End.Z=75.;
    const FBox Bounds=InstanceBounds(Pool,0);
    TestTrue(TEXT("Actual rendered beam mesh bounds reach both real shot endpoints"),Bounds.IsValid&&Bounds.IsInsideOrOn(Start)&&Bounds.IsInsideOrOn(End)&&Bounds.GetSize().GetMax()>1000.);
    Visuals->Tick(.01f);
    TestEqual(TEXT("Reading the same replicated event journal cannot duplicate the beam"),Pool->GetInstanceCount(),1);
    Visuals->Tick(.2f);
    TestEqual(TEXT("The beam's short local lifetime clears its pooled instance"),Pool->GetInstanceCount(),0);
    TestEqual(TEXT("Beam presentation and expiry cannot change authority"),F.Mode->GetSimulation().StateHash(),Hash);
    return true;
}

// Break caught: no arc connection despite confirmed damage, confusing Kill with
// a second link, connecting directly to the last chain target, or stale-run FX.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSurvivalArcPathTest,"Pax.Survival.Presentation.ConfirmedArcBoundsAndRunClear",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxSurvivalArcPathTest::RunTest(const FString&)
{
    FWeaponPathWorld F(11);
    for(int32 Step=0;Step<500;++Step)
    {
        F.Mode->Tick(1.f/30.f);
        if(F.Mode->GetSurvivalState()->Events.ContainsByPredicate([](const auto& Event){return Event.Kind==uint8(EPaxSurvivalEventKind::Hit)&&Event.DefinitionId==5;}))break;
    }
    TArray<FPaxSurvivalNetEvent> Hits;
    for(const auto& Event:F.Mode->GetSurvivalState()->Events)
        if(Event.Kind==uint8(EPaxSurvivalEventKind::Hit)&&Event.DefinitionId==5)Hits.Add(Event);
    if(!TestTrue(TEXT("Real automatic arc targeting damaged a real spawned enemy"),!Hits.IsEmpty()))return false;
    const uint64 Hash=F.Mode->GetSimulation().StateHash();auto* Visuals=F.Present();auto* Pool=PathPool(Visuals,TEXT("SurvivalArcPaths"));
    if(!TestNotNull(TEXT("Persistent arc component"),Pool))return false;
    TestEqual(TEXT("Each confirmed chain hit creates three readable zigzag segments"),Pool->GetInstanceCount(),Hits.Num()*3);
    if(Pool->GetInstanceCount()==Hits.Num()*3)
    {
        for(int32 Index=0;Index<Hits.Num();++Index)
        {
            FVector Start=Index>0&&Hits[Index-1].ServerTick==Hits[Index].ServerTick?FVector(Hits[Index-1].Position):FVector(Hits[Index].OtherPosition);
            FVector End(Hits[Index].Position);Start.Z=End.Z=75.;
            TestTrue(TEXT("Each link starts at the ship or the previous confirmed chain contact"),InstanceBounds(Pool,Index*3).IsInsideOrOn(Start));
            TestTrue(TEXT("Each link reaches its own confirmed target"),InstanceBounds(Pool,Index*3+2).IsInsideOrOn(End));
        }
    }
    Visuals->Tick(.01f);TestEqual(TEXT("Confirmed hits and kill records do not double-draw the arc"),Pool->GetInstanceCount(),Hits.Num()*3);
    TestEqual(TEXT("Arc presentation cannot change the actual combat state"),F.Mode->GetSimulation().StateHash(),Hash);
    F.Mode->StartRun(43,11);const uint64 RestartHash=F.Mode->GetSimulation().StateHash();Visuals->Tick(.001f);
    TestEqual(TEXT("Restarting clears old arc links before the new run has fired"),Pool->GetInstanceCount(),0);
    TestEqual(TEXT("Run-clear presentation does not advance the new simulation"),F.Mode->GetSimulation().StateHash(),RestartHash);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSurvivalBossTellPresentationTest,"Pax.Survival.Presentation.CrystalBossTelegraphTracksLockedSalvo",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxSurvivalBossTellPresentationTest::RunTest(const FString&)
{
    FWeaponPathWorld F(11);
    auto& MutableSimulation=const_cast<FPaxSectorSurvival&>(F.Mode->GetSimulation());
    auto& MutableState=const_cast<FPaxSurvivalState&>(MutableSimulation.GetState());
    const auto PilotPosition=MutableState.Players.front().Position;
    MutableState.Enemies.push_back({9001,6,{PilotPosition.X+3000,PilotPosition.Y},650,650,0,0,0,0});
    F.Mode->Tick(1.f/30.f);
    auto* Visuals=F.Present();
    auto* Pool=PathPool(Visuals,TEXT("SurvivalBossAttackWarnings"));
    if(!TestNotNull(TEXT("Persistent boss telegraph instance pool"),Pool))return false;
    TestEqual(TEXT("The charging crystal boss projects the center ray and both spread rays"),Pool->GetInstanceCount(),3);
    if(Pool->GetInstanceCount()==3)
    {
        const auto* Boss=F.Mode->GetSurvivalState()->Enemies.FindByPredicate([](const auto& Enemy){return Enemy.Id==9001;});
        if(!TestNotNull(TEXT("Boss state contains the locked aim"),Boss))return false;
        TestEqual(TEXT("The lock persists for the full dodge window"),Boss->AttackWindupTicks,36);
        TestTrue(TEXT("The warning points along the frozen target direction"),FVector(Boss->AttackDirection).X<0.f);
        const FBox CenterRay=InstanceBounds(Pool,1);
        TestTrue(TEXT("The center tell reaches far enough for the player to dodge"),CenterRay.GetSize().X>3000.);
    }
    for(int32 Tick=0;Tick<36;++Tick)F.Mode->Tick(1.f/30.f);
    Visuals->Tick(.001f);
    TestEqual(TEXT("The warning clears on the release tick, when the salvo becomes live"),Pool->GetInstanceCount(),0);
    const int32 BossShots=F.Mode->GetSurvivalState()->Events.FilterByPredicate([](const auto& Event){
        return Event.Kind==uint8(EPaxSurvivalEventKind::Shot)&&Event.EntityId==9001;
    }).Num();
    TestEqual(TEXT("The warning releases one three-beam attack, not repeated shots"),BossShots,3);
    return true;
}
