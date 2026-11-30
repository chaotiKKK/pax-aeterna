#include "PaxSectorSurvivalPlayerController.h"
#include "PaxSectorSurvivalGameState.h"
#include "PaxSectorSurvivalGameMode.h"
#include "PaxSectorSurvivalWidget.h"
#include "PaxPlayerProfileSubsystem.h"
#include "PaxCampaignSubsystem.h"
#include "PaxLocalCoopSubsystem.h"
#include "PaxSectorSurvivalLanTest.h"
#include "PaxSectorSurvivalCapture.h"
#include "Blueprint/UserWidget.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "InputCoreTypes.h"
#include "Net/UnrealNetwork.h"

APaxSectorSurvivalPlayerController::APaxSectorSurvivalPlayerController()
{bShowMouseCursor=true;bEnableClickEvents=true;bEnableTouchEvents=true;PrimaryActorTick.bCanEverTick=true;}
void APaxSectorSurvivalPlayerController::BeginPlay()
{
    Super::BeginPlay();
    if(GetGameInstance())if(auto* Campaign=GetGameInstance()->GetSubsystem<UPaxCampaignSubsystem>())Campaign->SetAuxiliaryModeActive(true);
    InitializeLocalPresentation();
}
void APaxSectorSurvivalPlayerController::InitializeLocalPresentation()
{
    if(bLocalPresentationInitialized||!IsLocalController()||!GetLocalPlayer())return;
    bLocalPresentationInitialized=true;
    const auto* Coop=GetGameInstance()?GetGameInstance()->GetSubsystem<UPaxLocalCoopSubsystem>():nullptr;
    if(Coop&&Coop->IsGuest(this))return;
    SurvivalWidget=CreateWidget<UPaxSectorSurvivalWidget>(this,UPaxSectorSurvivalWidget::StaticClass());
    if(SurvivalWidget){SurvivalWidget->InitWithController(this);SurvivalWidget->AddToViewport(30);}
    FInputModeGameAndUI InputMode;InputMode.SetHideCursorDuringCapture(false);SetInputMode(InputMode);
    StartPaxSectorSurvivalCapture(this);StartPaxSectorSurvivalLanTest(this);
}
void APaxSectorSurvivalPlayerController::EndPlay(const EEndPlayReason::Type Reason)
{
    if(SurvivalWidget){SurvivalWidget->RemoveFromParent();SurvivalWidget=nullptr;}
    StopPaxSectorSurvivalCapture(this);StopPaxSectorSurvivalLanTest(this);Super::EndPlay(Reason);
}
void APaxSectorSurvivalPlayerController::AssignSurvivalPlayer(int32 Id)
{if(HasAuthority()){SurvivalPlayerId=Id;ForceNetUpdate();}}
const APaxSectorSurvivalGameState* APaxSectorSurvivalPlayerController::GetSurvivalState() const
{return GetWorld()?GetWorld()->GetGameState<APaxSectorSurvivalGameState>():nullptr;}
void APaxSectorSurvivalPlayerController::SetupInputComponent(){Super::SetupInputComponent();}
void APaxSectorSurvivalPlayerController::SetMoveInput(FVector2D Value)
{InjectedMove=Value.GetClampedToMaxSize(1.);MoveInput=InjectedMove;}
void APaxSectorSurvivalPlayerController::SetAimInput(FVector2D Value,bool bManual)
{InjectedAim=Value.GetClampedToMaxSize(1.);bInjectedManualAim=bManual;}
void APaxSectorSurvivalPlayerController::SetControllerDeviceInput(FVector2D Move,FVector2D Aim,bool bWantsManualAim)
{
    bHasControllerDevice=true;DeviceMove=Move.GetClampedToMaxSize(1.);
    DeviceAim=Aim.GetClampedToMaxSize(1.);bDeviceManualAim=bWantsManualAim;
}
void APaxSectorSurvivalPlayerController::ReleaseControllerDeviceInput()
{
    if(!bHasControllerDevice)return;
    bHasControllerDevice=false;bDeviceManualAim=false;
    DeviceMove=DeviceAim=MoveInput=AimInput=FVector2D::ZeroVector;bManualAim=false;
    if(CanSendSurvivalInput())SendInput();
}
void APaxSectorSurvivalPlayerController::HandleControllerMenuButton(bool bBack)
{
    if(!SurvivalWidget)return;
    if(bBack)SurvivalWidget->HandleControllerBack();
    else SurvivalWidget->ToggleMenu();
}
bool APaxSectorSurvivalPlayerController::ActivateFactionAbility()
{return CanSendSurvivalInput()&&SubmitAction(EPaxSurvivalAction::Ability);}
bool APaxSectorSurvivalPlayerController::HandleControllerAbility(int32 Seat)
{
    if(Seat<1||Seat>2)return false;
    APaxSectorSurvivalPlayerController* Routed=this;
    if(const auto* State=GetSurvivalState();State&&State->bLocalCoop)
        if(auto* Instance=GetGameInstance())
            if(auto* Coop=Instance->GetSubsystem<UPaxLocalCoopSubsystem>())
                if(auto* SeatController=Coop->GetSeatController(Seat))Routed=SeatController;
    return Routed&&Routed->IsLocalController()&&Routed->ActivateFactionAbility();
}
bool APaxSectorSurvivalPlayerController::CanSendSurvivalInput() const
{
    const auto* State=GetSurvivalState();const auto* OwnPlayer=State?State->FindPlayer(SurvivalPlayerId):nullptr;
    return !bLocalMenuOpen&&State&&!State->bLobby&&!State->bSoloPaused&&State->Phase==EPaxSurvivalNetPhase::Wave
        &&OwnPlayer&&OwnPlayer->bConnected&&!OwnPlayer->bWaitingToJoin&&!OwnPlayer->bDowned;
}
void APaxSectorSurvivalPlayerController::PlayerTick(float DeltaSeconds)
{
    Super::PlayerTick(DeltaSeconds);if(!IsLocalController())return;
    InitializeLocalPresentation();
    const auto* Coop=GetGameInstance()?GetGameInstance()->GetSubsystem<UPaxLocalCoopSubsystem>():nullptr;
    const bool bGuest=Coop&&Coop->IsGuest(this);
    if(SurvivalPlayerId>0&&!bProfileSubmitted&&GetGameInstance())
    {
        if(const auto* Profile=GetGameInstance()->GetSubsystem<UPaxPlayerProfileSubsystem>())
        {ServerRegisterArchetype(bGuest?Coop->GetGuestArchetype():Profile->GetSelectedArchetype(),Profile->GetUnlockedArchetypes());bProfileSubmitted=true;}
    }
    if(WasInputKeyJustPressed(EKeys::Escape)&&SurvivalWidget)SurvivalWidget->ToggleMenu();
    if(bLocalMenuOpen){MoveInput=FVector2D::ZeroVector;AimInput=FVector2D::ZeroVector;return;}
    if(!bGuest&&WasInputKeyJustPressed(EKeys::Q))ActivateFactionAbility();
    const FVector2D Keyboard=bGuest?FVector2D::ZeroVector:FVector2D(
        (IsInputKeyDown(EKeys::W)||IsInputKeyDown(EKeys::Up)?1.:0.)-(IsInputKeyDown(EKeys::S)||IsInputKeyDown(EKeys::Down)?1.:0.),
        (IsInputKeyDown(EKeys::D)||IsInputKeyDown(EKeys::Right)?1.:0.)-(IsInputKeyDown(EKeys::A)||IsInputKeyDown(EKeys::Left)?1.:0.));
    MoveInput=Keyboard.SizeSquared()>.01?Keyboard.GetClampedToMaxSize(1.):DeviceMove.SizeSquared()>.04?DeviceMove:InjectedMove;
    AimInput=InjectedAim;bManualAim=bInjectedManualAim;
    if(bDeviceManualAim){AimInput=DeviceAim;bManualAim=true;}
    else if(!bGuest&&GetPawn()&&(IsInputKeyDown(EKeys::LeftMouseButton)||IsInputKeyDown(EKeys::RightMouseButton)))
    {
        FVector Ray,Direction;
        if(DeprojectMousePositionToWorld(Ray,Direction)&&FMath::Abs(Direction.Z)>.001)
        {const FVector Point=Ray+Direction*(-Ray.Z/Direction.Z);AimInput=FVector2D(Point-GetPawn()->GetActorLocation()).GetSafeNormal();bManualAim=true;}
    }
    if(CanSendSurvivalInput())
    {
        InputAccumulator+=FMath::Min(double(DeltaSeconds),.1);
        if(InputAccumulator>=1./30.){InputAccumulator=FMath::Fmod(InputAccumulator,1./30.);SendInput();}
    }
}
void APaxSectorSurvivalPlayerController::SetLocalMenuOpen(bool bOpen)
{
    const bool bClearServerMovement=bOpen&&CanSendSurvivalInput();
    SetMoveInput(FVector2D::ZeroVector);SetAimInput(FVector2D::ZeroVector,false);
    MoveInput=FVector2D::ZeroVector;AimInput=FVector2D::ZeroVector;bManualAim=false;InputAccumulator=0.;
    // In LAN, release the last held movement through the normal owned RPC.
    if(bClearServerMovement)SendInput();
    bLocalMenuOpen=bOpen;
}
void APaxSectorSurvivalPlayerController::SendInput()
{
    FPaxSurvivalInputPacket Packet;Packet.Sequence=++InputSequence;Packet.MoveX=MoveInput.X;Packet.MoveY=MoveInput.Y;
    Packet.AimX=AimInput.X;Packet.AimY=AimInput.Y;Packet.bManualAim=bManualAim;
    if(HasAuthority())ServerInput_Implementation(Packet);else ServerInput(Packet);
}
void APaxSectorSurvivalPlayerController::ServerInput_Implementation(FPaxSurvivalInputPacket Input)
{if(auto* Mode=GetWorld()->GetAuthGameMode<APaxSectorSurvivalGameMode>())Mode->AdmitInput(this,Input);}
bool APaxSectorSurvivalPlayerController::SubmitAction(EPaxSurvivalAction Action,int32 Value,int32 Slot)
{
    if(!IsLocalController()||!CanSubmitAction())return false;
    const auto* OwnPlayer=GetSurvivalState()->FindPlayer(SurvivalPlayerId);
    const uint32 Sequence=++ActionSequence;
    PendingActionSequence=Sequence;PendingRevision=OwnPlayer->ShopRevision;bPendingActionAcknowledged=false;
    if(HasAuthority())ServerAction_Implementation(Sequence,Action,Value,Slot,PendingRevision);else ServerAction(Sequence,Action,Value,Slot,PendingRevision);
    return true;
}
bool APaxSectorSurvivalPlayerController::CanSubmitAction() const
{
    const auto* State=GetSurvivalState();const auto* OwnPlayer=State?State->FindPlayer(SurvivalPlayerId):nullptr;
    if(!OwnPlayer)return false;
    return PendingActionSequence==0||(bPendingActionAcknowledged&&OwnPlayer->ShopRevision>PendingRevision);
}
void APaxSectorSurvivalPlayerController::ServerAction_Implementation(uint32 Sequence,EPaxSurvivalAction Action,int32 Value,int32 Slot,int32 ExpectedRevision)
{
    auto* Mode=GetWorld()->GetAuthGameMode<APaxSectorSurvivalGameMode>();
    const bool bAccepted=ExpectedRevision>=0&&Mode&&Mode->AdmitAction(this,Sequence,Action,Value,Slot,ExpectedRevision);
    ClientActionResult(Sequence,bAccepted,bAccepted?FString():TEXT("Aktion im aktuellen Zustand nicht möglich."));
}
void APaxSectorSurvivalPlayerController::ServerRegisterArchetype_Implementation(int32 ArchetypeId,const TArray<int32>& UnlockedIds)
{
    auto* Mode=GetWorld()->GetAuthGameMode<APaxSectorSurvivalGameMode>();
    if(!Mode||!Mode->RegisterArchetype(this,ArchetypeId,UnlockedIds))ClientActionResult(0,false,TEXT("Startoption nicht freigeschaltet oder Mission bereits aktiv."));
}
void APaxSectorSurvivalPlayerController::ClientActionResult_Implementation(uint32 Sequence,bool bAccepted,const FString& Reason)
{
    LastError=bAccepted?FString():Reason;
    if(Sequence==PendingActionSequence)
    {if(bAccepted)bPendingActionAcknowledged=true;else{PendingActionSequence=0;PendingRevision=-1;bPendingActionAcknowledged=false;}}
    if(SurvivalWidget)SurvivalWidget->RefreshView();
}
void APaxSectorSurvivalPlayerController::ClientFinishProfile_Implementation(const TArray<int32>& Earned,int32 Completed,bool bVictory)
{
    const auto* State=GetSurvivalState();
    if(State&&State->bLocalCoop&&SurvivalPlayerId!=1)return;
    if(IsLocalController()&&GetGameInstance())if(auto* Profile=GetGameInstance()->GetSubsystem<UPaxPlayerProfileSubsystem>())
        Profile->RecordSurvivalResult(Earned,Completed,bVictory);
}
void APaxSectorSurvivalPlayerController::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{Super::GetLifetimeReplicatedProps(OutLifetimeProps);DOREPLIFETIME_CONDITION(APaxSectorSurvivalPlayerController,SurvivalPlayerId,COND_OwnerOnly);}
