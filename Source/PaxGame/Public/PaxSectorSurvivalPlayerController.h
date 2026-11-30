#pragma once
#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "PaxSectorSurvivalTypes.h"
#include "PaxSectorSurvivalPlayerController.generated.h"
class APaxSectorSurvivalGameState;
class UPaxSectorSurvivalWidget;

UCLASS()
class PAXGAME_API APaxSectorSurvivalPlayerController : public APlayerController
{
    GENERATED_BODY()
public:
    APaxSectorSurvivalPlayerController();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void PlayerTick(float DeltaSeconds) override;
    virtual void SetupInputComponent() override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    const APaxSectorSurvivalGameState* GetSurvivalState() const;
    int32 GetLocalSurvivalPlayerId() const { return SurvivalPlayerId; }
    void AssignSurvivalPlayer(int32 Id);
    bool SubmitAction(EPaxSurvivalAction Action,int32 Value=0,int32 Slot=0);
    bool ActivateFactionAbility();
    bool HandleControllerAbility(int32 Seat);
    bool CanSubmitAction() const;
    void SetMoveInput(FVector2D Value);
    void SetAimInput(FVector2D Value,bool bManual);
    void SetControllerDeviceInput(FVector2D Move,FVector2D Aim,bool bWantsManualAim);
    void ReleaseControllerDeviceInput();
    void HandleControllerMenuButton(bool bBack);
    FVector2D GetMoveInput() const { return MoveInput; }
    bool CanSendSurvivalInput() const;
    void SetLocalMenuOpen(bool bOpen);
    const FString& GetLastSurvivalError() const { return LastError; }
    UFUNCTION(Server,Unreliable) void ServerInput(FPaxSurvivalInputPacket Input);
    UFUNCTION(Server,Reliable) void ServerAction(uint32 Sequence,EPaxSurvivalAction Action,int32 Value,int32 Slot,int32 ExpectedRevision);
    UFUNCTION(Server,Reliable) void ServerRegisterArchetype(int32 ArchetypeId,const TArray<int32>& UnlockedIds);
    UFUNCTION(Client,Reliable) void ClientActionResult(uint32 Sequence,bool bAccepted,const FString& Reason);
    UFUNCTION(Client,Reliable) void ClientFinishProfile(const TArray<int32>& EarnedArchetypeIds,int32 CompletedWaves,bool bVictory);
private:
    UPROPERTY(Replicated) int32 SurvivalPlayerId=0;
    UPROPERTY() TObjectPtr<UPaxSectorSurvivalWidget> SurvivalWidget;
    FVector2D MoveInput=FVector2D::ZeroVector,AimInput=FVector2D(1,0);
    double InputAccumulator=0.;
    uint32 InputSequence=0,ActionSequence=0;
    uint32 PendingActionSequence=0;
    int32 PendingRevision=-1;
    bool bPendingActionAcknowledged=false;
    bool bManualAim=false;
    bool bProfileSubmitted=false;
    bool bLocalMenuOpen=false;
    bool bLocalPresentationInitialized=false;
    FVector2D InjectedMove=FVector2D::ZeroVector,InjectedAim=FVector2D::ZeroVector;
    bool bInjectedManualAim=false;
    FVector2D DeviceMove=FVector2D::ZeroVector,DeviceAim=FVector2D::ZeroVector;
    bool bHasControllerDevice=false,bDeviceManualAim=false;
    FString LastError;
    void SendInput();
    void InitializeLocalPresentation();
};
