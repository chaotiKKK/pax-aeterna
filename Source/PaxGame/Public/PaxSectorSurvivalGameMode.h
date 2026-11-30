#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "FPaxSectorSurvival.h"
#include "PaxSectorSurvivalTypes.h"
#include "PaxSectorSurvivalGameMode.generated.h"
class APaxSectorSurvivalPlayerController;
class APaxSectorSurvivalGameState;

UCLASS()
class PAXGAME_API APaxSectorSurvivalGameMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    APaxSectorSurvivalGameMode();
    virtual void InitGame(const FString& MapName,const FString& Options,FString& ErrorMessage) override;
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void PostLogin(APlayerController* NewPlayer) override;
    virtual void PreLogin(const FString& Options,const FString& Address,const FUniqueNetIdRepl& UniqueId,FString& ErrorMessage) override;
    virtual void Logout(AController* Exiting) override;
    virtual void HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer) override;
    void StartRun(uint64 Seed=42,int32 HostArchetype=1);
    bool RegisterArchetype(APaxSectorSurvivalPlayerController* Source,int32 Archetype,const TArray<int32>& UnlockedIds);
    bool AdmitInput(APaxSectorSurvivalPlayerController* Source,const FPaxSurvivalInputPacket& Input);
    bool AdmitAction(APaxSectorSurvivalPlayerController* Source,uint32 Sequence,EPaxSurvivalAction Action,int32 Value,int32 Slot,int32 ExpectedRevision=-1);
    const FPaxSectorSurvival& GetSimulation() const { return Simulation; }
    APaxSectorSurvivalGameState* GetSurvivalState() const;
private:
    struct FParticipant
    {
        TWeakObjectPtr<APaxSectorSurvivalPlayerController> Controller;
        uint32 InputSequence=0,ActionSequence=0;
        double LastInputSeconds=0.,LastActionSeconds=-1.;
        int32 ArchetypeId=1;
        int32 ShopRevision=0;
        TArray<int32> UnlockedIds;
        bool bRegistered=false,bWaitingToJoin=false;
        bool bResultSent=false;
    };
    TArray<FParticipant> Participants;
    FPaxSectorSurvival Simulation;
    double Accumulator=0.;
    uint64 RunSeed=42;
    uint32 RunGeneration=0;
    int32 HostArchetypeId=1;
    int32 GuestArchetypeId=11;
    bool bLocalCoop=false;
    bool bRunStarted=false,bSoloPaused=false;
    void Publish(bool bImmediate=true);
    void StartMission();
    void ConnectWaitingParticipants();
    int32 ParticipantId(const APaxSectorSurvivalPlayerController* Source) const;
};
