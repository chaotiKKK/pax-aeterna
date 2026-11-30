#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Components/StaticMeshComponent.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "PaxCampaignSubsystem.h"
#include "PaxCampaignVisualsActor.h"
#include "PaxGalaxyMapActor.h"
#include "PaxShipPreviewActor.h"
#include "PaxShipVisualCatalog.h"
#include "PaxShipVisualComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TextureResource.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxShipVisualCatalogTest, "Pax.Campaign.Visual.Catalog",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxShipVisualCatalogTest::RunTest(const FString& Parameters)
{
	FPaxHullVisualRecipe Corvette;
	TestTrue(TEXT("Campaign corvette hull resolves"), FPaxShipVisualCatalog::GetHull(2, Corvette));
	TestTrue(TEXT("Hull IDs are not the legacy AssetLibrary indices"), Corvette.AssetPath.Contains(TEXT("CRV_Lance_Hull")) && !Corvette.AssetPath.Contains(TEXT("ARK")));
	FPaxModuleVisualRecipe Kinetic, Ion;
	TestTrue(TEXT("Kinetic visual is available"), FPaxShipVisualCatalog::GetModule(1, Kinetic));
	TestTrue(TEXT("Ion visual is available"), FPaxShipVisualCatalog::GetModule(2, Ion));
	TestTrue(TEXT("Different weapons use different visible parts"), Kinetic.AssetPath != Ion.AssetPath);
	FPaxResolvedShipVisual Resolved;
	FString Error;
	TestTrue(TEXT("Flagship command equipment resolves"), FPaxShipVisualCatalog::Resolve(5, 11, {7, 1}, Resolved, Error));
	TestTrue(TEXT("The command array is part of the assembled flagship"), Resolved.Parts.ContainsByPredicate([](const FPaxResolvedShipPart& Part) { return Part.ModuleId == 7; }));
	TestFalse(TEXT("A command array cannot be placed on a corvette"), FPaxShipVisualCatalog::Resolve(2, 6, {7}, Resolved, Error));
	TestFalse(TEXT("Unknown equipment is rejected"), FPaxShipVisualCatalog::Resolve(2, 6, {9999}, Resolved, Error));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxShipVisualAssemblyTest, "Pax.Campaign.Visual.Assembly",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxShipVisualAssemblyTest::RunTest(const FString& Parameters)
{
	UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
	if (!World) { AddError(TEXT("World missing")); return false; }
	AActor* Owner = World->SpawnActor<AActor>();
	UPaxShipVisualComponent* Visual = NewObject<UPaxShipVisualComponent>(Owner);
	Owner->AddInstanceComponent(Visual); Owner->SetRootComponent(Visual); Visual->RegisterComponent();
	Owner->SetActorLocation(FVector(5000.0, 8000.0, 2000.0)); Owner->SetActorRotation(FRotator(0.0, 75.0, 0.0));
	const FLinearColor Accent(.1f, .7f, 1.f);
	if (!TestTrue(TEXT("A real researched design assembles"), Visual->SetDesign(2, 6, {1}, Accent))) { AddError(Visual->GetLastError()); return false; }
	TestTrue(TEXT("The assembly includes hull, mandatory core and weapon"), Visual->GetPartCount() >= 3);
	UStaticMeshComponent* OriginalHull = Visual->GetMeshes()[0];
	TestTrue(TEXT("Unchanged draft is accepted"), Visual->SetDesign(2, 6, {1}, Accent));
	TestTrue(TEXT("Unchanged refresh retains actual mesh components"), Visual->GetMeshes()[0] == OriginalHull);
	FTransform Muzzle;
	TestTrue(TEXT("The chosen weapon has an actual muzzle"), Visual->GetMuzzleTransform(0, Muzzle));
	TestTrue(TEXT("Muzzle conversion happens in the owner's world transform"), !Muzzle.GetLocation().ContainsNaN()
		&& FVector::Dist(Muzzle.GetLocation(), Owner->GetActorLocation()) > 10.0 && FVector::Dist(Muzzle.GetLocation(), Owner->GetActorLocation()) < 5000.0);
	TestFalse(TEXT("Invalid edits preserve the last valid assembly"), Visual->SetDesign(2, 6, {9999}, Accent));
	TestTrue(TEXT("Rejected edit leaves the visible hull intact"), Visual->GetMeshes()[0] == OriginalHull);
	Visual->Clear();
	TestEqual(TEXT("Closing an assembly removes its parts"), Visual->GetPartCount(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxShipPreviewIdleTest, "Pax.Campaign.Visual.PreviewIdle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxShipPreviewIdleTest::RunTest(const FString& Parameters)
{
	UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
	if (!World) { return false; }
	APaxShipPreviewActor* Preview = APaxShipPreviewActor::SpawnFor(World);
	if (!TestNotNull(TEXT("Packaged-compatible preview actor"), Preview)) { return false; }
	if (!TestTrue(TEXT("Full flagship preview assembles"), Preview->SetDesign(5, 11, {7, 1, 2, 3, 4, 5, 8, 9}, FLinearColor(.1f, .7f, 1.f)))) { return false; }
	TestFalse(TEXT("An inactive preview never captures"), Preview->CaptureIfNeeded(true));
	Preview->SetPreviewActive(true);
	TestTrue(TEXT("A changed visible design captures once"), Preview->CaptureIfNeeded(true));
	const int32 Count = Preview->GetCaptureCount();
	Preview->SetDesign(5, 11, {7, 1, 2, 3, 4, 5, 8, 9}, FLinearColor(.1f, .7f, 1.f));
	Preview->SetPreviewActive(true);
	TestFalse(TEXT("Clock/name refresh does not capture unchanged geometry"), Preview->CaptureIfNeeded(true));
	TestEqual(TEXT("Idle capture count remains unchanged"), Preview->GetCaptureCount(), Count);
	const FString Directory = FPaths::ProjectSavedDir() / TEXT("QualityUpgrade/captures");
	IFileManager::Get().MakeDirectory(*Directory, true);
	UKismetRenderingLibrary::ExportRenderTarget(World, Preview->GetRenderTarget(), Directory, TEXT("flagship-designer.png"));
	Preview->RotatePreview(25.f); Preview->SetPreviewActive(false);
	TestFalse(TEXT("Closing a dirty preview still stops capture"), Preview->CaptureIfNeeded(true));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxFlagshipFirstImageTest, "Pax.Campaign.Visual.FlagshipFirstImage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxFlagshipFirstImageTest::RunTest(const FString& Parameters)
{
	UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
	if (!World) { return false; }
	APaxShipPreviewActor* Preview = APaxShipPreviewActor::SpawnFor(World);
	if (!Preview || !Preview->SetDesign(5, 11, {7, 1, 2, 3, 4, 5, 8, 9}, FLinearColor(.1f,.7f,1.f))) { return false; }
	Preview->SetPreviewActive(true);
	if (!TestTrue(TEXT("The first visible flagship captures"), Preview->CaptureIfNeeded(true))) { return false; }
	auto ReadCyan = [](UTextureRenderTarget2D* Target)
	{
		TArray<FColor> Pixels;
		if (!Target || !Target->GameThread_GetRenderTargetResource()->ReadPixels(Pixels)) { return -1; }
		int32 Count = 0;
		for (const FColor& Pixel : Pixels)
		{
			if (int32(Pixel.B) > int32(Pixel.R)+20 && int32(Pixel.G) > int32(Pixel.R)+15 && Pixel.G > 80) { ++Count; }
		}
		return Count;
	};
	const int32 FirstCyan = ReadCyan(Preview->GetRenderTarget());
	TestTrue(TEXT("The FIRST actual image contains visible faction accents rather than a gray placeholder"), FirstCyan >= 30);
	const int32 Warmups = Preview->GetResourceWarmupCount();
	Preview->RotatePreview(0.0f);
	if (!TestTrue(TEXT("The comparison image captures the same camera"), Preview->CaptureIfNeeded(true))) { return false; }
	const int32 LaterCyan = ReadCyan(Preview->GetRenderTarget());
	AddInfo(FString::Printf(TEXT("Flagship pixels first=%d later=%d"), FirstCyan, LaterCyan));
	TestTrue(TEXT("The later image also contains the expected colored rendering"), LaterCyan >= 30);
	TestTrue(TEXT("Cold-image accents are comparable to a later image"), FirstCyan >= LaterCyan * .8);
	TestEqual(TEXT("Another view capture does not reload all resources"), Preview->GetResourceWarmupCount(), Warmups);
	const auto& Meshes = Preview->GetVisual()->GetMeshes();
	if (!TestTrue(TEXT("The flagship has real rendered parts"), !Meshes.IsEmpty())) { return false; }
	const UMaterialInstanceDynamic* Material = Cast<UMaterialInstanceDynamic>(Meshes[0]->GetMaterial(0));
	AddInfo(FString::Printf(TEXT("Displayed hull material=%s class=%s"), *GetNameSafe(Meshes[0]->GetMaterial(0)),
		Meshes[0]->GetMaterial(0) ? *Meshes[0]->GetMaterial(0)->GetClass()->GetName() : TEXT("none")));
	float AccentStrength = 0;
	if (!TestTrue(TEXT("The actual displayed hull uses an accent material"), Material && Material->GetScalarParameterValue(FMaterialParameterInfo(TEXT("AccentStrength")), AccentStrength))) { return false; }
	FLinearColor ActualAccent;
	TestTrue(TEXT("The displayed hull carries the selected faction color"), Material->GetVectorParameterValue(FMaterialParameterInfo(TEXT("AccentColor")), ActualAccent)
		&& ActualAccent.Equals(FLinearColor(.1f,.7f,1.f), .001f));
	TestTrue(TEXT("Runtime faction light matches the authored Blender emission strength"), FMath::IsNearlyEqual(AccentStrength, 2.8f, .01f));
	AddInfo(FString::Printf(TEXT("Flagship pixels first=%d later=%d accentStrength=%.2f"), FirstCyan, LaterCyan, AccentStrength));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignShipProjectionTest, "Pax.Campaign.Visual.StateProjection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCampaignShipProjectionTest::RunTest(const FString& Parameters)
{
	UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
	if (!World) { return false; }
	UGameInstance* Instance = NewObject<UGameInstance>(GetTransientPackage());
	UPaxCampaignSubsystem* Session = NewObject<UPaxCampaignSubsystem>(Instance);
	FPaxCampaignSetup Setup;
	if (!Session->NewCampaign(Setup)) { AddError(TEXT("Campaign missing")); return false; }
	APaxGalaxyMapActor* Map = World->SpawnActor<APaxGalaxyMapActor>(); Map->BuildGalaxy(Setup.Seed, Setup.SystemCount);
	APaxCampaignVisualsActor* Projection = World->SpawnActor<APaxCampaignVisualsActor>();
	Projection->BindCampaign(Session, Map); Projection->RefreshState();
	int32 Alive = 0;
	for (const FPaxCampaignShip& Ship : Session->GetCampaign()->GetState().Ships) { if (Ship.Hull > 0) { ++Alive; } }
	TestEqual(TEXT("Each real ship has one visual, with no precomputed extras"), Projection->GetLiveVisualCount(), Alive);
	Session->SetUserPaused(true); Projection->AdvancePresentationForTesting(1.0f);
	TestEqual(TEXT("Paused presentation cannot manufacture combat effects"), Projection->GetEffectCount(), 0);
	Projection->BindCampaign(Session, Map);
	TestEqual(TEXT("Replacing even a same-address campaign clears old effect history"), Projection->GetEffectCount(), 0);
	Projection->RefreshState();
	TestEqual(TEXT("Rebinding reconstructs the actual ship count"), Projection->GetLiveVisualCount(), Alive);
	return true;
}
