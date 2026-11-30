#include "PaxSectorSurvivalGameMode.h"
#include "PaxSectorSurvivalGameState.h"
#include "PaxSectorSurvivalPlayerController.h"
#include "PaxSectorSurvivalPawn.h"
#include "PaxSectorSurvivalVisuals.h"
#include "PaxLanRequestedMode.h"
#include "PaxLocalCoopSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "HAL/PlatformTime.h"

APaxSectorSurvivalGameMode::APaxSectorSurvivalGameMode()
{
    PrimaryActorTick.bCanEverTick=true;
    GameStateClass=APaxSectorSurvivalGameState::StaticClass();
    PlayerControllerClass=APaxSectorSurvivalPlayerController::StaticClass();
    DefaultPawnClass=APaxSectorSurvivalPawn::StaticClass();
    Participants.SetNum(FPaxSectorSurvival::MaxPlayers);
}
void APaxSectorSurvivalGameMode::InitGame(const FString& Map,const FString& Options,FString& Error)
{
    Super::InitGame(Map,Options,Error);
    const FString Seed=UGameplayStatics::ParseOption(Options,TEXT("SurvivalSeed"));
    if(!Seed.IsEmpty())RunSeed=FCString::Strtoui64(*Seed,nullptr,10);
    const int32 Choice=UGameplayStatics::GetIntOption(Options,TEXT("SurvivalCharacter"),1);
    if(FPaxSurvivalCatalog::Archetype(Choice))HostArchetypeId=Choice;
    bLocalCoop=UGameplayStatics::GetIntOption(Options,TEXT("SurvivalCouchPlayers"),1)==2
        &&!UGameplayStatics::HasOption(Options,TEXT("listen"));
    GuestArchetypeId=UGameplayStatics::GetIntOption(Options,TEXT("SurvivalGuestArchetype"),11);
}
APaxSectorSurvivalGameState* APaxSectorSurvivalGameMode::GetSurvivalState() const
{return Cast<APaxSectorSurvivalGameState>(GameState);}
void APaxSectorSurvivalGameMode::BeginPlay()
{
    Super::BeginPlay();
    bLocalCoop=bLocalCoop&&GetNetMode()==NM_Standalone;
    GetWorld()->SpawnActor<APaxSectorSurvivalVisuals>();
    Publish();
    if(bLocalCoop&&GetGameInstance())
        if(auto* Coop=GetGameInstance()->GetSubsystem<UPaxLocalCoopSubsystem>())Coop->EnterArena(GuestArchetypeId);
}
int32 APaxSectorSurvivalGameMode::ParticipantId(const APaxSectorSurvivalPlayerController* Source) const
{
    if(!Source)return 0;
    for(int32 Index=0;Index<Participants.Num();++Index)if(Participants[Index].Controller.Get()==Source)return Index+1;
    return 0;
}
void APaxSectorSurvivalGameMode::PreLogin(const FString& Options,const FString& Address,const FUniqueNetIdRepl& UniqueId,FString& Error)
{
    Super::PreLogin(Options,Address,UniqueId,Error);if(!Error.IsEmpty())return;
    if(UGameplayStatics::ParseOption(Options,PaxLanRequestedMode::Option)==PaxLanRequestedMode::Name(PaxLanRequestedMode::EMode::Campaign))
    {
        Error=TEXT("Dieser Host spielt Sector Survival. Wähle den LAN-Beitritt im Survival-Menü.");
        return;
    }
    bool bAvailable=false;
    for(int32 Index=0;Index<Participants.Num();++Index)
        if(!Participants[Index].Controller.IsValid()&&(!bRunStarted||!Simulation.GetState().Players[Index].bParticipationStarted))bAvailable=true;
    if(!bAvailable)Error=TEXT("Sector Survival: Alle vier Pilotenplätze dieser Mission sind belegt.");
}
void APaxSectorSurvivalGameMode::PostLogin(APlayerController* NewPlayer)
{
    Super::PostLogin(NewPlayer);
    auto* PC=Cast<APaxSectorSurvivalPlayerController>(NewPlayer);if(!PC)return;
    int32 Slot=INDEX_NONE;
    for(int32 Index=0;Index<Participants.Num();++Index)
        if(!Participants[Index].Controller.IsValid()&&(!bRunStarted||!Simulation.GetState().Players[Index].bParticipationStarted)){Slot=Index;break;}
    if(Slot==INDEX_NONE){PC->ClientActionResult(0,false,TEXT("Die Arena ist mit vier Spielern voll."));PC->Destroy();return;}
    auto& P=Participants[Slot];const int32 PreviousRevision=P.ShopRevision;P=FParticipant();P.ShopRevision=PreviousRevision+1;P.Controller=PC;
    P.ArchetypeId=Slot==0?HostArchetypeId:(Slot==1?(bLocalCoop?GuestArchetypeId:11):Slot==2?21:1);
    P.bWaitingToJoin=bRunStarted;P.LastInputSeconds=FPlatformTime::Seconds();
    PC->AssignSurvivalPlayer(Slot+1);
    if(!PC->GetPawn())RestartPlayerAtTransform(PC,FTransform(FRotator::ZeroRotator,FVector::ZeroVector));
    if(auto* Pawn=Cast<APaxSectorSurvivalPawn>(PC->GetPawn()))Pawn->AssignPlayer(Slot+1);
    Publish();
}
void APaxSectorSurvivalGameMode::HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer)
{
    if(NewPlayer&&!NewPlayer->GetPawn())RestartPlayerAtTransform(NewPlayer,FTransform::Identity);
    if(auto* PC=Cast<APaxSectorSurvivalPlayerController>(NewPlayer))
        if(auto* Pawn=Cast<APaxSectorSurvivalPawn>(PC->GetPawn()))Pawn->AssignPlayer(ParticipantId(PC));
}
void APaxSectorSurvivalGameMode::Logout(AController* Exiting)
{
    if(auto* PC=Cast<APaxSectorSurvivalPlayerController>(Exiting))
    {
        const int32 Id=ParticipantId(PC);
        if(Id){if(bRunStarted)Simulation.SetConnected(Id,false);Participants[Id-1].Controller.Reset();}
    }
    Super::Logout(Exiting);Publish();
}
bool APaxSectorSurvivalGameMode::RegisterArchetype(APaxSectorSurvivalPlayerController* Source,int32 Archetype,const TArray<int32>& Unlocked)
{
    const int32 Id=ParticipantId(Source);const auto* Definition=FPaxSurvivalCatalog::Archetype(Archetype);
    if(!Id||!Definition||Unlocked.Num()>30)return false;
    if(bLocalCoop&&(Id>2||!Source->GetLocalPlayer()||(Id==2&&Archetype!=GuestArchetypeId)))return false;
    if(bRunStarted&&!Participants[Id-1].bWaitingToJoin)return false;
    TSet<int32> Unique;
    for(int32 Unlock:Unlocked){if(!FPaxSurvivalCatalog::Archetype(Unlock)||Unique.Contains(Unlock))return false;Unique.Add(Unlock);}
    if(!Definition->bStarter&&!Unique.Contains(Archetype))return false;
    auto& P=Participants[Id-1];P.ArchetypeId=Archetype;P.UnlockedIds=Unlocked;P.bRegistered=true;
    if(bRunStarted)ConnectWaitingParticipants();
    Publish();
    if(!bRunStarted&&!bLocalCoop&&GetNetMode()==NM_Standalone&&Source->GetLocalPlayer())StartMission();
    return true;
}
void APaxSectorSurvivalGameMode::StartMission(){StartRun(RunSeed,HostArchetypeId);}
void APaxSectorSurvivalGameMode::StartRun(uint64 Seed,int32 HostArchetype)
{
    if(!HasAuthority())return;
    if(bLocalCoop&&(!Participants[0].Controller.IsValid()||!Participants[0].bRegistered
        ||!Participants[1].Controller.IsValid()||!Participants[1].bRegistered))return;
    FPaxSurvivalSetup Setup;Setup.Seed=Seed;Setup.PlayerCount=FPaxSectorSurvival::MaxPlayers;
    if(!Participants[0].bRegistered&&FPaxSurvivalCatalog::Archetype(HostArchetype))Participants[0].ArchetypeId=HostArchetype;
    for(int32 Index=0;Index<Participants.Num();++Index)
    {
        Setup.ArchetypeIds[Index]=Participants[Index].ArchetypeId;
        for(int32 Id:Participants[Index].UnlockedIds)Setup.UnlockedIds[Index].push_back(Id);
    }
    if(!Simulation.Start(Setup))return;
    for(int32 Index=0;Index<Participants.Num();++Index)
    {
        Simulation.SetConnected(Index+1,Participants[Index].Controller.IsValid());
        Participants[Index].bWaitingToJoin=false;Participants[Index].LastInputSeconds=FPlatformTime::Seconds();
        Participants[Index].bResultSent=false;
        ++Participants[Index].ShopRevision;
    }
    ++RunGeneration;bRunStarted=true;bSoloPaused=false;Accumulator=0.;Publish();
}
bool APaxSectorSurvivalGameMode::AdmitInput(APaxSectorSurvivalPlayerController* Source,const FPaxSurvivalInputPacket& I)
{
    const int32 Id=ParticipantId(Source);if(!Id||!bRunStarted||Participants[Id-1].bWaitingToJoin)return false;
    auto& P=Participants[Id-1];const int32 Difference=int32(I.Sequence-P.InputSequence);
    if(Difference<=0||Difference>1024)return false;
    for(float Value:{I.MoveX,I.MoveY,I.AimX,I.AimY})if(!FMath::IsFinite(Value)||FMath::Abs(Value)>1.f)return false;
    FVector2D Move(I.MoveX,I.MoveY),Aim(I.AimX,I.AimY);
    if(Move.SizeSquared()>1.)Move.Normalize();if(Aim.SizeSquared()>1.)Aim.Normalize();
    FPaxSurvivalInput Input;Input.MoveX=FMath::RoundToInt(Move.X*1000.);Input.MoveY=FMath::RoundToInt(Move.Y*1000.);
    Input.AimX=FMath::RoundToInt(Aim.X*1000.);Input.AimY=FMath::RoundToInt(Aim.Y*1000.);Input.bManualAim=I.bManualAim;
    if(!Simulation.SetInput(Id,Input))return false;
    P.InputSequence=I.Sequence;P.LastInputSeconds=FPlatformTime::Seconds();return true;
}
bool APaxSectorSurvivalGameMode::AdmitAction(APaxSectorSurvivalPlayerController* Source,uint32 Sequence,EPaxSurvivalAction Action,int32 Value,int32 Slot,int32 ExpectedRevision)
{
    const int32 Id=ParticipantId(Source);if(!Id||(bLocalCoop&&Id!=1&&Action==EPaxSurvivalAction::PauseSolo))return false;
    auto& P=Participants[Id-1];
    if(ExpectedRevision>=0&&ExpectedRevision!=P.ShopRevision)return false;
    if(int32(Sequence-P.ActionSequence)<=0||uint32(Sequence-P.ActionSequence)>1024)return false;
    const double Now=FPlatformTime::Seconds();
    // Local pause/resume is immediate UI state, including two quick Esc presses.
    // Purchases keep their cooldown; all actions still require owner, sequence
    // and the current authoritative revision above.
    const bool bLocalPause=Action==EPaxSurvivalAction::PauseSolo&&GetNetMode()==NM_Standalone&&Source->IsLocalController();
    if(!bLocalPause&&Now-P.LastActionSeconds<.045)return false;
    P.ActionSequence=Sequence;if(!bLocalPause)P.LastActionSeconds=Now;
    if(Action==EPaxSurvivalAction::StartMission)
    {
        if(Id!=1||!Source->IsLocalController()||bRunStarted)return false;
        for(const auto& Member:Participants)if(Member.Controller.IsValid()&&!Member.bRegistered)return false;
        StartMission();return bRunStarted;
    }
    if(Action==EPaxSurvivalAction::RestartMission)
    {
        const auto Phase=Simulation.GetState().Phase;
        if(Id!=1||!Source->IsLocalController()||!bRunStarted||(Phase!=EPaxSurvivalPhase::Victory&&Phase!=EPaxSurvivalPhase::Defeat))return false;
        for(const auto& Member:Participants)if(Member.Controller.IsValid()&&!Member.bRegistered)return false;
        const uint32 PreviousRun=RunGeneration;
        StartMission();return RunGeneration!=PreviousRun;
    }
    if(!bRunStarted||P.bWaitingToJoin)return false;
    ConnectWaitingParticipants();
    if(Action==EPaxSurvivalAction::PauseSolo)
    {if(GetNetMode()!=NM_Standalone)return false;bSoloPaused=Value!=0;++P.ShopRevision;Accumulator=0.;Publish();return true;}
    FPaxSurvivalResult Result;
    const auto PreviousPhase=Simulation.GetState().Phase;
    switch(Action)
    {
    case EPaxSurvivalAction::Buy:Result=Simulation.Buy(Id,Value);break;
    case EPaxSurvivalAction::Reroll:Result=Simulation.Reroll(Id);break;
    case EPaxSurvivalAction::Sell:Result=Simulation.SellWeapon(Id,Slot);break;
    case EPaxSurvivalAction::Ready:Result=Simulation.SetReady(Id,Value!=0);break;
    case EPaxSurvivalAction::Ability:Result=Simulation.ActivateAbility(Id);break;
    default:return false;
    }
    if(Result)
    {
        ++P.ShopRevision;
        if(PreviousPhase!=Simulation.GetState().Phase)for(auto& Member:Participants)++Member.ShopRevision;
        Publish();
    }
    return Result.Ok();
}
void APaxSectorSurvivalGameMode::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if(!bRunStarted||bSoloPaused||!FMath::IsFinite(DeltaSeconds)||DeltaSeconds<=0.f)return;
    const double Now=FPlatformTime::Seconds();
    for(int32 Index=0;Index<Participants.Num();++Index)
    {
        auto& P=Participants[Index];
        if(P.Controller.IsValid()&&Now-P.LastInputSeconds>.25)Simulation.SetInput(Index+1,FPaxSurvivalInput());
    }
    Accumulator+=FMath::Min(double(DeltaSeconds),.25);
    const auto PhaseBefore=Simulation.GetState().Phase;
    constexpr double Step=1./30.;int32 Advanced=0;
    while(Accumulator+1.e-8>=Step&&Advanced<8){Simulation.AdvanceTicks(1);Accumulator-=Step;++Advanced;}
    if(PhaseBefore!=Simulation.GetState().Phase)for(auto& Member:Participants)++Member.ShopRevision;
    ConnectWaitingParticipants();
    if(Advanced)Publish(PhaseBefore!=Simulation.GetState().Phase);
}
void APaxSectorSurvivalGameMode::ConnectWaitingParticipants()
{
    if(!bRunStarted||Simulation.GetState().Phase!=EPaxSurvivalPhase::Shop)return;
    for(int32 Index=0;Index<Participants.Num();++Index)
    {
        auto& P=Participants[Index];
        if(!P.Controller.IsValid()||!P.bWaitingToJoin||!P.bRegistered)continue;
        std::vector<int32_t> Unlocked;for(int32 Unlock:P.UnlockedIds)Unlocked.push_back(Unlock);
        const auto& Player=Simulation.GetState().Players[Index];
        const bool bConfigured=Player.bParticipationStarted||bool(Simulation.SetJoiningArchetype(Index+1,P.ArchetypeId,Unlocked));
        if(bConfigured&&Simulation.SetConnected(Index+1,true))
        {P.bWaitingToJoin=false;P.ArchetypeId=Simulation.GetState().Players[Index].ArchetypeId;++P.ShopRevision;}
    }
}
void APaxSectorSurvivalGameMode::Publish(bool bImmediate)
{
    auto* State=GetSurvivalState();if(!State)return;
    State->bLobby=!bRunStarted;State->bSoloPaused=bSoloPaused;State->RunGeneration=RunGeneration;State->bLocalCoop=bLocalCoop;
    if(bRunStarted)
    {TArray<uint32> Sequences;for(const auto& P:Participants)Sequences.Add(P.InputSequence);State->Publish(Simulation,Sequences);}
    else
    {
        State->SimulationRulesVersion=FPaxSectorSurvival::RulesVersion;
        State->Players.Reset();
        for(int32 Index=0;Index<Participants.Num();++Index)if(Participants[Index].Controller.IsValid())
        {auto& N=State->Players.AddDefaulted_GetRef();N.Id=Index+1;N.ArchetypeId=Participants[Index].ArchetypeId;N.bConnected=true;N.bReady=Participants[Index].bRegistered;}
    }
    for(auto& Player:State->Players)if(Participants.IsValidIndex(Player.Id-1))
    {
        const auto& P=Participants[Player.Id-1];
        Player.bWaitingToJoin=P.Controller.IsValid()&&P.bWaitingToJoin;
        if(Player.bWaitingToJoin)Player.ArchetypeId=P.ArchetypeId;
        Player.ShopRevision=P.ShopRevision;
        if(P.Controller.IsValid())Player.Name=P.Controller->PlayerState?P.Controller->PlayerState->GetPlayerName():FString::Printf(TEXT("Pilot %d"),Player.Id);
    }
    if(bRunStarted&&(State->Phase==EPaxSurvivalNetPhase::Victory||State->Phase==EPaxSurvivalNetPhase::Defeat))
        for(int32 Index=0;Index<Participants.Num();++Index)
        {
            auto& P=Participants[Index];if((bLocalCoop&&Index!=0)||!P.Controller.IsValid()||P.bResultSent||P.bWaitingToJoin
                ||!Simulation.GetState().Players[Index].bParticipationStarted)continue;
            TArray<int32> Earned;for(int32 Unlock:Simulation.GetEarnedUnlockIds(Index+1))Earned.Add(Unlock);
            P.Controller->ClientFinishProfile(Earned,State->CompletedWaves,State->Phase==EPaxSurvivalNetPhase::Victory);P.bResultSent=true;
        }
    State->OnSnapshotChanged.Broadcast();if(bImmediate)State->ForceNetUpdate();
}
