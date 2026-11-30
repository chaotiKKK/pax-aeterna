#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "PaxGalaxyGameMode.h"
#include "PaxLookDev.h"
#include "PaxRenderPipeline.h"

// Catches preplaced pipeline actors skipping the same initialization as runtime actors.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxRenderExistingBackdropTest, "Pax.Render.Lifecycle.ExistingBackdrop",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxRenderExistingBackdropTest::RunTest(const FString& Parameters)
{
	UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
	if (!World) { AddError(TEXT("Test world missing")); return false; }
	APaxRenderPipelineActor* Existing = World->SpawnActor<APaxRenderPipelineActor>();
	if (!Existing) { AddError(TEXT("Existing pipeline missing")); return false; }
	TestTrue(TEXT("The preplaced pipeline is reused"), APaxRenderPipelineActor::SpawnFor(World) == Existing);
	UInstancedStaticMeshComponent* Stars = Existing->FindComponentByClass<UInstancedStaticMeshComponent>();
	TestTrue(TEXT("Reusing a preplaced pipeline initializes its backdrop"), Stars && Stars->GetInstanceCount() > 0);
	TArray<UStaticMeshComponent*> Before;
	Existing->GetComponents(Before);
	APaxRenderPipelineActor::SpawnFor(World);
	TArray<UStaticMeshComponent*> After;
	Existing->GetComponents(After);
	TestEqual(TEXT("Repeated pipeline setup does not duplicate backdrop components"), After.Num(), Before.Num());
	return true;
}

// Runtime and reference stages must share one light rig, including its shadowless fills.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxRenderSharedLightingTest, "Pax.Render.Lifecycle.SharedLighting",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxRenderSharedLightingTest::RunTest(const FString& Parameters)
{
	UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
	if (!World) { AddError(TEXT("Test world missing")); return false; }
	APaxGalaxyCameraRig* Rig = nullptr;
	UPaxSelectionComponent* Selection = nullptr;
	if (!APaxGalaxyGameMode::SpawnGalaxy(World, 42, 8, Rig, Selection))
	{
		AddError(TEXT("Runtime scene missing")); return false;
	}

	ADirectionalLight* LightOwner = nullptr;
	for (TActorIterator<ADirectionalLight> It(World); It; ++It) { LightOwner = *It; break; }
	if (!LightOwner) { AddError(TEXT("Runtime key light missing")); return false; }
	const UDirectionalLightComponent* Key = Cast<UDirectionalLightComponent>(LightOwner->GetLightComponent());
	auto GatherLights = [&]()
	{
		TArray<UDirectionalLightComponent*> Lights;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			TArray<UDirectionalLightComponent*> Components;
			It->GetComponents(Components);
			Lights.Append(Components);
		}
		return Lights;
	};
	const TArray<UDirectionalLightComponent*> Initial = GatherLights();
	TestEqual(TEXT("Runtime provides key, fill and rim without capture-only lighting"), Initial.Num(), 3);
	int32 ShadowlessFills = 0;
	for (const UDirectionalLightComponent* Light : Initial)
	{
		TestTrue(TEXT("Each scene light is registered"), Light->IsRegistered());
		TestTrue(TEXT("All direct lights belong to the reused rig"), Light->GetOwner() == LightOwner);
		if (Light != Key && !Light->CastShadows) { ++ShadowlessFills; }
	}
	TestEqual(TEXT("Fill and rim do not add shadow passes"), ShadowlessFills, 2);

	APaxGalaxyGameMode::SpawnGalaxy(World, 42, 8, Rig, Selection);
	const TArray<UDirectionalLightComponent*> Reused = GatherLights();
	TestEqual(TEXT("Repeated scene setup keeps the direct-light count"), Reused.Num(), Initial.Num());
	for (const UDirectionalLightComponent* Light : Initial)
	{
		TestTrue(TEXT("Repeated scene setup retains each light component"), Reused.Contains(Light));
	}

	APaxLookDevActor* Stage = APaxLookDevActor::BuildStage(World, 2);
	TestNotNull(TEXT("Reference stage is built in the runtime world"), Stage);
	const TArray<UDirectionalLightComponent*> WithStage = GatherLights();
	TestEqual(TEXT("Reference stage adds no parallel direct lighting"), WithStage.Num(), 3);
	TestEqual(TEXT("Reference stage preserves the shared light count"), WithStage.Num(), Initial.Num());
	for (const UDirectionalLightComponent* Light : Initial)
	{
		TestTrue(TEXT("Reference stage retains the same light components"), WithStage.Contains(Light));
	}
	return true;
}
