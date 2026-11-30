#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "PaxPlayerProfileSubsystem.generated.h"

class UPaxCampaignSubsystem;

/** Shared campaign/arena sidegrade profile. Run equipment is never persisted. */
UCLASS()
class PAXGAME_API UPaxPlayerProfileSubsystem : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    int32 GetSelectedArchetype() const { return SelectedArchetype; }
    bool SetSelectedArchetype(int32 Id);
    TArray<int32> GetUnlockedArchetypes() const { return UnlockedArchetypes; }
    int32 GetBestCompletedWave() const { return BestCompletedWave; }
    int32 GetCompletedRuns() const { return CompletedRuns; }
    const FString& GetProfileError() const { return LastError; }
    void RecordSurvivalResult(const TArray<int32>& EarnedArchetypeIds,int32 CompletedWaves,bool bVictory);
    bool SaveProfile();
    bool LoadProfile();
    void SetProfilePathForTesting(const FString& Path);
    TArray<uint8> EncodeProfile() const;
    bool DecodeProfile(const TArray<uint8>& Bytes);
private:
    UPROPERTY() TObjectPtr<UPaxCampaignSubsystem> Campaign;
    int32 SelectedArchetype=1,BestCompletedWave=0,CompletedRuns=0,Victories=0;
    TArray<int32> UnlockedArchetypes{1,11,21};
    TArray<int32> KnownTechIds;
    FString ProfilePath,LastError;
    bool bWriteBlocked=false;
    FDelegateHandle ChangedHandle,ReplacedHandle;
    void ObserveCampaign();
};
