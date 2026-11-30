#pragma once

#include "CoreMinimal.h"
#include "PaxBattleSequence.h"
#include "PaxBattleLifecycleObserver.generated.h"

/** Test-only observer for real dynamic-delegate callbacks and reentrant playback. */
UCLASS()
class UPaxBattleLifecycleObserver : public UObject
{
	GENERATED_BODY()

public:
	UPROPERTY()
	TObjectPtr<APaxBattleSequenceActor> Sequence;

	TArray<int32> Rounds;
	int32 FinishedCount = 0;
	int32 DestroyedCount = 0;
	bool bSkipOnFirstRound = false;
	bool bRestartOnFirstRound = false;
	bool bReplayOnFirstFinish = false;

	UFUNCTION()
	void HandleRound(int32 Round)
	{
		Rounds.Add(Round);
		if (bSkipOnFirstRound)
		{
			bSkipOnFirstRound = false;
			Sequence->SkipToEnd();
		}
		if (bRestartOnFirstRound)
		{
			bRestartOnFirstRound = false;
			const TArray<int32> Replacement = {400, 300, 200, 100};
			Sequence->BuildFromRounds(Replacement, Replacement, {}, {}, {});
			Sequence->Play();
		}
	}

	UFUNCTION()
	void HandleFinished()
	{
		++FinishedCount;
		if (bReplayOnFirstFinish)
		{
			bReplayOnFirstFinish = false;
			Sequence->Play();
		}
	}

	UFUNCTION()
	void HandleDestroyed(bool bDefender) { ++DestroyedCount; }
};

/** Test utilities stay outside the production actor. */
UCLASS()
class APaxBattleLifecycleHarness : public APaxBattleSequenceActor
{
	GENERATED_BODY()

public:
	void EmitEffect(const FVector& Position, float Lifetime)
	{
		AddEffect(FTransform(FRotator::ZeroRotator, Position), Lifetime);
	}
	void AgeTestEffects(float Seconds) { AgeEffects(Seconds); }
	UInstancedStaticMeshComponent* GetTestEffectPool() const { return EffectPool; }
};
