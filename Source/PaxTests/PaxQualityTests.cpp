#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "PaxBattleSequence.h"
#include "PaxGalaxyMapActor.h"
#include "PaxLookDev.h"
#include "PaxRenderPipeline.h"
#include "PaxSystemDetail.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxQualityExposureTest, "Pax.Quality.Exposure",
 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxQualityExposureTest::RunTest(const FString& Parameters)
{
 UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
 APaxRenderPipelineActor* Pipeline = APaxRenderPipelineActor::SpawnFor(World);
 if (!Pipeline) { AddError(TEXT("Pipeline missing")); return false; }
 const FPostProcessSettings& Settings = Pipeline->GetPostProcessComponent()->Settings;
 TestEqual(TEXT("Physical EV is not reused as exposure compensation"), Settings.AutoExposureBias, 0.0f);
 TestTrue(TEXT("Manual exposure has a physical camera definition"), Settings.AutoExposureApplyPhysicalCameraExposure != 0);
 return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxQualitySystemSwitchTest, "Pax.Quality.SystemSwitch",
 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxQualitySystemSwitchTest::RunTest(const FString& Parameters)
{
 UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
 APaxGalaxyMapActor* Map = World->SpawnActor<APaxGalaxyMapActor>();
 Map->BuildGalaxy(42, 8);
 const int32 FirstId = Map->GetStarSystemIds()[0], SecondId = Map->GetStarSystemIds()[1];
 Map->UpdateSystemDetail(FirstId, 1000.0f);
 if (!Map->GetSystemDetail()) { AddError(TEXT("First detail missing")); return false; }
 const FVector First = Map->GetSystemDetail()->GetPlanetPositions()[0];
 Map->UpdateSystemDetail(SecondId, 1000.0f);
 if (!Map->GetSystemDetail()) { AddError(TEXT("Second detail missing")); return false; }
 const FVector ExpectedShift = Map->FindStarPositionById(SecondId) - Map->FindStarPositionById(FirstId);
 const FVector ActualShift = Map->GetSystemDetail()->GetPlanetPositions()[0] - First;
 TestTrue(TEXT("Selecting a different system rebuilds around the selected star"),
   ActualShift.Size() > ExpectedShift.Size() * 0.5f);
 if (ActualShift.Size() <= ExpectedShift.Size() * 0.5f) { return false; }
 for (int32 Index = 0; Index < APaxSystemDetailActor::PlanetCount; ++Index)
 { TestNotNull(TEXT("Every planet has its own material"), Map->GetSystemDetail()->GetPlanetMaterial(Index)); }
 TestNull(TEXT("Out-of-range planet material is safe"), Map->GetSystemDetail()->GetPlanetMaterial(99));
 return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxQualityBattleAssetsTest, "Pax.Quality.BattleAssets",
 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxQualityBattleAssetsTest::RunTest(const FString& Parameters)
{
 UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
 APaxLookDevActor* Stage = APaxLookDevActor::BuildStage(World, 2);
 TArray<UStaticMeshComponent*> Meshes;
 Stage->GetComponents(Meshes);
 int32 ShipCount = 0;
 for (UStaticMeshComponent* Mesh : Meshes)
 {
  if (Mesh->GetName().StartsWith(TEXT("Concordia")) || Mesh->GetName().StartsWith(TEXT("Korrath")))
  {
   ++ShipCount;
   TestTrue(TEXT("Battle uses production ship meshes"), Mesh->GetStaticMesh()
     && Mesh->GetStaticMesh()->GetPathName().StartsWith(TEXT("/Game/Pax/Ships/")));
  }
 }
 TestEqual(TEXT("Six readable ships in the reference battle"), ShipCount, 6);
 return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxQualityEffectsTest, "Pax.Quality.BattleEffects",
 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxQualityEffectsTest::RunTest(const FString& Parameters)
{
 UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
 APaxBattleSequenceActor* Sequence = World->SpawnActor<APaxBattleSequenceActor>();
 Sequence->SetBattleLocation(FVector(12000.0f, 8000.0f, 2000.0f));
 TArray<int32> Hull;
 for (int32 Index = 0; Index < 30; ++Index) { Hull.Add(100 - Index); }
 Sequence->BuildFromRounds(Hull, Hull, {}, {}, {});
 Sequence->Play();
 Sequence->AdvanceForTest(20.0f);
 TArray<UInstancedStaticMeshComponent*> Groups;
 Sequence->GetComponents(Groups);
 for (UInstancedStaticMeshComponent* Group : Groups)
 {
  if (Group->GetName().EndsWith(TEXT("Fleet")))
  { TestEqual(TEXT("Tracer emission cannot grow fleet instance count"), Group->GetInstanceCount(), 3); }
  TestTrue(TEXT("Instance budget remains bounded"), Group->GetInstanceCount() <= Sequence->GetEffectBudget());
 }
 Sequence->SkipToEnd();
 TestEqual(TEXT("Skipping clears transient effects"), Sequence->GetActiveEffectCount(), 0);
 return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxQualityMapLabelsTest, "Pax.Quality.Map.Labels",
 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxQualityMapLabelsTest::RunTest(const FString& Parameters)
{
 UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
 APaxGalaxyMapActor* Map = World->SpawnActor<APaxGalaxyMapActor>();
 Map->BuildGalaxy(42,8);
 TArray<UTextRenderComponent*> Labels; Map->GetComponents(Labels);
 TestEqual(TEXT("Every star has a readable navigation label"),Labels.Num(),8);
 Map->BuildGalaxy(42,8); Labels.Reset(); Map->GetComponents(Labels);
 TestEqual(TEXT("Rebuilding cannot duplicate star labels"),Labels.Num(),8);
 return true;
}
