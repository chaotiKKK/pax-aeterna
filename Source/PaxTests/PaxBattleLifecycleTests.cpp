#include "PaxBattleLifecycleObserver.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Tests/AutomationEditorCommon.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	UPaxBattleLifecycleObserver* Observe(APaxBattleSequenceActor* Sequence)
	{
		UPaxBattleLifecycleObserver* Observer = NewObject<UPaxBattleLifecycleObserver>(Sequence);
		Observer->Sequence = Sequence;
		Sequence->OnRoundPlayed.AddDynamic(Observer, &UPaxBattleLifecycleObserver::HandleRound);
		Sequence->OnSequenceFinished.AddDynamic(Observer, &UPaxBattleLifecycleObserver::HandleFinished);
		Sequence->OnFleetDestroyed.AddDynamic(Observer, &UPaxBattleLifecycleObserver::HandleDestroyed);
		return Observer;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxBattleSkipIdempotentTest, "Pax.Battle.Lifecycle.SkipIdempotent",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxBattleSkipIdempotentTest::RunTest(const FString& Parameters)
{
	UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
	if (!World) { AddError(TEXT("Test world missing")); return false; }
	APaxBattleSequenceActor* Sequence = World->SpawnActor<APaxBattleSequenceActor>();
	TStrongObjectPtr<UPaxBattleLifecycleObserver> Observer(Observe(Sequence));
	Sequence->BuildFromRounds({100, 80, 60}, {100, 50, 0}, {}, {}, {});
	Sequence->Play();
	Sequence->SkipToEnd();
	Sequence->SkipToEnd();
	TestEqual(TEXT("Each round is reported once"), Observer->Rounds.Num(), 3);
	TestEqual(TEXT("Repeated Skip reports destruction once"), Observer->DestroyedCount, 1);
	TestEqual(TEXT("Repeated Skip reports completion once"), Observer->FinishedCount, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxBattleSkipReentryTest, "Pax.Battle.Lifecycle.SkipReentry",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxBattleSkipReentryTest::RunTest(const FString& Parameters)
{
	UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
	if (!World) { AddError(TEXT("Test world missing")); return false; }
	APaxBattleSequenceActor* Sequence = World->SpawnActor<APaxBattleSequenceActor>();
	TStrongObjectPtr<UPaxBattleLifecycleObserver> Observer(Observe(Sequence));
	Observer->bSkipOnFirstRound = true;
	Sequence->BuildFromRounds({100, 80, 60}, {100, 50, 0}, {}, {}, {});
	Sequence->Play();
	Sequence->SkipToEnd();
	TestEqual(TEXT("A callback Skip cannot duplicate round callbacks"), Observer->Rounds.Num(), 3);
	TestEqual(TEXT("A callback Skip cannot duplicate destruction"), Observer->DestroyedCount, 1);
	TestEqual(TEXT("A callback Skip completes once"), Observer->FinishedCount, 1);
	TestFalse(TEXT("Reentrant Skip ends playback"), Sequence->IsPlaying());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxBattleEmptyCompletionTest, "Pax.Battle.Lifecycle.EmptyCompletion",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxBattleEmptyCompletionTest::RunTest(const FString& Parameters)
{
	UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
	if (!World) { AddError(TEXT("Test world missing")); return false; }
	APaxBattleSequenceActor* Sequence = World->SpawnActor<APaxBattleSequenceActor>();
	TStrongObjectPtr<UPaxBattleLifecycleObserver> Observer(Observe(Sequence));
	Sequence->BuildFromRounds({}, {}, {}, {}, {});
	Sequence->Play();
	Sequence->AdvanceForTest(0.1f);
	TestFalse(TEXT("An empty protocol ends playback"), Sequence->IsPlaying());
	TestEqual(TEXT("An empty protocol returns control through completion"), Observer->FinishedCount, 1);
	Sequence->SkipToEnd();
	TestEqual(TEXT("Empty completion remains idempotent"), Observer->FinishedCount, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxBattleCallbackRestartTest, "Pax.Battle.Lifecycle.CallbackRestart",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxBattleCallbackRestartTest::RunTest(const FString& Parameters)
{
	UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
	if (!World) { AddError(TEXT("Test world missing")); return false; }
	APaxBattleSequenceActor* Sequence = World->SpawnActor<APaxBattleSequenceActor>();
	TStrongObjectPtr<UPaxBattleLifecycleObserver> Observer(Observe(Sequence));
	Observer->bRestartOnFirstRound = true;
	Sequence->BuildFromRounds({100, 80, 60}, {100, 80, 60}, {}, {}, {});
	Sequence->Play();
	Sequence->AdvanceForTest(4.0f);
	TestTrue(TEXT("Replacement playback remains active"), Sequence->IsPlaying());
	TestEqual(TEXT("The old callback stack cannot consume replacement rounds"), Sequence->GetPlayedRounds(), 0);
	TestEqual(TEXT("Replacement playback keeps its initial hull"), Sequence->GetAttackerHull(), 400);
	TestEqual(TEXT("Replacement playback starts at zero seconds"), Sequence->GetElapsed(), 0.0f);
	TestEqual(TEXT("The old callback stack cannot finish replacement playback"), Observer->FinishedCount, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxBattleCompletionReplayTest, "Pax.Battle.Lifecycle.CompletionReplay",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxBattleCompletionReplayTest::RunTest(const FString& Parameters)
{
	UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
	if (!World) { AddError(TEXT("Test world missing")); return false; }
	APaxBattleSequenceActor* Sequence = World->SpawnActor<APaxBattleSequenceActor>();
	TStrongObjectPtr<UPaxBattleLifecycleObserver> Observer(Observe(Sequence));
	Observer->bReplayOnFirstFinish = true;
	Sequence->BuildFromRounds({100}, {80}, {}, {}, {});
	Sequence->Play();
	Sequence->SkipToEnd();
	TestTrue(TEXT("A completion listener may start another playback"), Sequence->IsPlaying());
	TestEqual(TEXT("The first playback completed once"), Observer->FinishedCount, 1);
	Sequence->SkipToEnd();
	TestFalse(TEXT("The second playback may also complete"), Sequence->IsPlaying());
	TestEqual(TEXT("Each playback receives one completion"), Observer->FinishedCount, 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxBattleEffectLifetimeSwapTest, "Pax.Battle.Lifecycle.EffectLifetimeSwap",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxBattleEffectLifetimeSwapTest::RunTest(const FString& Parameters)
{
	UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
	if (!World) { AddError(TEXT("Test world missing")); return false; }
	APaxBattleLifecycleHarness* Sequence = World->SpawnActor<APaxBattleLifecycleHarness>();
	UInstancedStaticMeshComponent* Pool = Sequence->GetTestEffectPool();
	Pool->SetRemoveSwap();
	Sequence->EmitEffect(FVector(10, 0, 0), 0.1f);
	Sequence->EmitEffect(FVector(20, 0, 0), 0.5f);
	Sequence->EmitEffect(FVector(30, 0, 0), 1.0f);
	Sequence->AgeTestEffects(0.2f);
	Sequence->AgeTestEffects(0.4f);
	TestEqual(TEXT("Only the long-lived effect remains"), Pool->GetInstanceCount(), 1);
	FTransform Remaining;
	if (Pool->GetInstanceCount() == 1)
	{
		Pool->GetInstanceTransform(0, Remaining, false);
		TestTrue(TEXT("Swap removal keeps a lifetime attached to its own transform"),
			Remaining.GetLocation().Equals(FVector(30, 0, 0), 0.01f));
	}
	Sequence->AgeTestEffects(0.5f);
	TestEqual(TEXT("The last effect expires"), Pool->GetInstanceCount(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxBattleSkipReplacementTest, "Pax.Battle.Lifecycle.SkipReplacement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxBattleSkipReplacementTest::RunTest(const FString& Parameters)
{
	UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
	if (!World) { AddError(TEXT("Test world missing")); return false; }
	APaxBattleSequenceActor* Sequence = World->SpawnActor<APaxBattleSequenceActor>();
	TStrongObjectPtr<UPaxBattleLifecycleObserver> Observer(Observe(Sequence));
	Observer->bRestartOnFirstRound = true;
	Sequence->BuildFromRounds({100, 80, 60}, {100, 80, 60}, {}, {}, {});
	Sequence->Play();
	Sequence->SkipToEnd();
	TestTrue(TEXT("A replacement created inside Skip remains active"), Sequence->IsPlaying());
	TestEqual(TEXT("The old Skip stops reporting rounds after replacement"), Observer->Rounds.Num(), 1);
	TestEqual(TEXT("The old Skip cannot consume replacement rounds"), Sequence->GetPlayedRounds(), 0);
	TestEqual(TEXT("The old Skip cannot change the replacement hull"), Sequence->GetAttackerHull(), 400);
	TestEqual(TEXT("The old Skip cannot advance the replacement clock"), Sequence->GetElapsed(), 0.0f);
	TestEqual(TEXT("The old Skip cannot finish the replacement"), Observer->FinishedCount, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxBattleEffectEvictionTest, "Pax.Battle.Lifecycle.EffectEviction",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxBattleEffectEvictionTest::RunTest(const FString& Parameters)
{
	UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
	if (!World) { AddError(TEXT("Test world missing")); return false; }
	IConsoleVariable* ForceSwap = IConsoleManager::Get().FindConsoleVariable(TEXT("r.InstancedStaticMeshes.ForceRemoveAtSwap"));
	if (!ForceSwap) { AddError(TEXT("The ISM removal-mode fixture is unavailable")); return false; }
	const int32 PreviousForceSwap = ForceSwap->GetInt();
	ForceSwap->SetWithCurrentPriority(0);
	ON_SCOPE_EXIT { ForceSwap->SetWithCurrentPriority(PreviousForceSwap); };
	for (bool bSwap : {false, true})
	{
		APaxBattleLifecycleHarness* Sequence = World->SpawnActor<APaxBattleLifecycleHarness>();
		UInstancedStaticMeshComponent* Pool = Sequence->GetTestEffectPool();
		if (bSwap) { Pool->SetRemoveSwap(); }
		TestEqual(TEXT("The requested removal policy is exercised"), Pool->SupportsRemoveSwap(), bSwap);
		for (int32 Index = 0; Index < 200; ++Index)
		{
			Sequence->EmitEffect(FVector(Index, 0, 0), Index == 199 ? 1.0f : 0.1f);
		}
		Sequence->EmitEffect(FVector(200, 0, 0), 2.0f);
		TestEqual(TEXT("An emission beyond capacity evicts without exceeding 200"), Pool->GetInstanceCount(), 200);
		Sequence->AgeTestEffects(0.2f);
		TestEqual(TEXT("Both long-lived effects survive eviction and short-effect expiration"), Pool->GetInstanceCount(), 2);
		bool bFoundOriginalLongLived = false;
		bool bFoundNewLongLived = false;
		for (int32 Index = 0; Index < Pool->GetInstanceCount(); ++Index)
		{
			FTransform Transform;
			Pool->GetInstanceTransform(Index, Transform, false);
			bFoundOriginalLongLived |= Transform.GetLocation().Equals(FVector(199, 0, 0), 0.01f);
			bFoundNewLongLived |= Transform.GetLocation().Equals(FVector(200, 0, 0), 0.01f);
		}
		TestTrue(TEXT("Eviction preserves the original long-lived transform"), bFoundOriginalLongLived);
		TestTrue(TEXT("Eviction preserves the new long-lived transform"), bFoundNewLongLived);
		Sequence->AgeTestEffects(1.0f);
		TestEqual(TEXT("The older long-lived effect expires first"), Pool->GetInstanceCount(), 1);
		if (Pool->GetInstanceCount() == 1)
		{
			FTransform Remaining;
			Pool->GetInstanceTransform(0, Remaining, false);
			TestTrue(TEXT("The newest effect keeps its own remaining lifetime"), Remaining.GetLocation().Equals(FVector(200, 0, 0), 0.01f));
		}
		Sequence->AgeTestEffects(1.0f);
		TestEqual(TEXT("Evicted-pool effects all expire"), Pool->GetInstanceCount(), 0);
	}
	return true;
}
