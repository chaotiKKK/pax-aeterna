#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/InputComponent.h"
#include "Components/TextRenderComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "PaxBattleSequence.h"
#include "PaxDemoRoundActor.h"
#include "PaxGalaxyGameMode.h"
#include "PaxGalaxyMapActor.h"
#include "PaxGalaxyPlayerController.h"
#include "PaxOrbitCamera.h"
#include "PaxRenderPipeline.h"
#include "PaxSelection.h"
#include "PaxSession.h"
#include "PaxSystemDetail.h"
#include "UObject/Script.h"

namespace
{
	APlayerController* CreateCameraController(UWorld* World)
	{
		APlayerController* PC = World->SpawnActor<APlayerController>();
		if (PC != nullptr)
		{
			// Editor test worlds do not run the normal game login/initialization path.
			if (World->GetFirstPlayerController() != PC) { World->AddController(PC); }
			if (PC->PlayerCameraManager == nullptr)
			{
				PC->PlayerCameraManager = World->SpawnActor<APlayerCameraManager>();
				PC->PlayerCameraManager->InitializeFor(PC);
			}
			PC->bAutoManageActiveCameraTarget = false;
		}
		return PC;
	}

	template <typename TActor>
	int32 CountActors(UWorld* World)
	{
		int32 Count = 0;
		for (TActorIterator<TActor> It(World); It; ++It)
		{
			if (IsValid(*It)) { ++Count; }
		}
		return Count;
	}
}

// Catches camera input mutating its stored values without updating the visible camera.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxInteractionCameraAppliedTest, "Pax.Interaction.Camera.Applied",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxInteractionCameraAppliedTest::RunTest(const FString& Parameters)
{
	UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
	if (World == nullptr) { AddError(TEXT("Test world missing")); return false; }
	APaxGalaxyCameraRig* Rig = World->SpawnActor<APaxGalaxyCameraRig>();
	if (Rig == nullptr) { AddError(TEXT("Camera rig missing")); return false; }
	UPaxOrbitCameraComponent* Orbit = Rig->GetOrbitComponent();
	UCameraComponent* Camera = Rig->GetCameraComponent();
	Orbit->Apply();
	TestTrue(TEXT("The default strategic camera is above the map plane"), Camera->GetComponentLocation().Z > 0.0f);
	const FVector BeforeZoom = Camera->GetComponentLocation();
	Orbit->Zoom(1.0f);
	TestTrue(TEXT("Zoom immediately moves the visible camera closer"),
		FVector::Dist(Camera->GetComponentLocation(), FVector::ZeroVector)
			< FVector::Dist(BeforeZoom, FVector::ZeroVector) - 1.0f);
	const FVector BeforeOrbit = Camera->GetComponentLocation();
	Orbit->Orbit(90.0f, 0.0f);
	TestFalse(TEXT("Orbit immediately changes the visible view"), Camera->GetComponentLocation().Equals(BeforeOrbit, 1.0f));
	const FVector BeforePan = Camera->GetComponentLocation();
	Orbit->Pan(1000.0f, 0.0f);
	TestTrue(TEXT("Pan translates the visible camera by the requested distance"),
		FMath::IsNearlyEqual(FVector::Dist(BeforePan, Camera->GetComponentLocation()), 1000.0f, 1.0f));
	TestTrue(TEXT("Camera still faces its orbit target"),
		Camera->GetForwardVector().Equals((Orbit->GetTarget() - Camera->GetComponentLocation()).GetSafeNormal(), 0.001f));
	return true;
}

// Catches repeated scene setup creating another map, camera, light set or pipeline.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxInteractionSceneReuseTest, "Pax.Interaction.Scene.Reuse",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxInteractionSceneReuseTest::RunTest(const FString& Parameters)
{
	UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
	if (World == nullptr) { AddError(TEXT("Test world missing")); return false; }
	APaxGalaxyCameraRig* FirstRig = nullptr;
	UPaxSelectionComponent* FirstSelection = nullptr;
	APaxGalaxyMapActor* FirstMap = APaxGalaxyGameMode::SpawnGalaxy(World, 42, 8, FirstRig, FirstSelection);
	if (FirstMap == nullptr || FirstRig == nullptr || FirstSelection == nullptr) { AddError(TEXT("Initial scene missing")); return false; }
	FirstRig->GetOrbitComponent()->Pan(700.0f, 0.0f);
	const FVector PannedTarget = FirstRig->GetOrbitComponent()->GetTarget();
	APaxGalaxyCameraRig* SecondRig = nullptr;
	UPaxSelectionComponent* SecondSelection = nullptr;
	APaxGalaxyMapActor* SecondMap = APaxGalaxyGameMode::SpawnGalaxy(World, 42, 8, SecondRig, SecondSelection);
	TestTrue(TEXT("Scene setup returns the existing map"), SecondMap == FirstMap);
	TestTrue(TEXT("Scene setup returns the existing rig"), SecondRig == FirstRig);
	TestTrue(TEXT("Scene setup returns the existing selection"), SecondSelection == FirstSelection);
	TestTrue(TEXT("Reusing the scene preserves camera navigation"), SecondRig != nullptr
		&& SecondRig->GetOrbitComponent()->GetTarget().Equals(PannedTarget));
	TestEqual(TEXT("One galaxy"), CountActors<APaxGalaxyMapActor>(World), 1);
	TestEqual(TEXT("One camera rig"), CountActors<APaxGalaxyCameraRig>(World), 1);
	TestEqual(TEXT("One key light"), CountActors<ADirectionalLight>(World), 1);
	TestEqual(TEXT("One ambient light"), CountActors<ASkyLight>(World), 1);
	TestEqual(TEXT("One rendering pipeline"), CountActors<APaxRenderPipelineActor>(World), 1);
	return true;
}

// Catches the spectator demo creating a parallel session and rebuilding an existing scene.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxInteractionDemoReuseTest, "Pax.Interaction.Demo.Reuse",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxInteractionDemoReuseTest::RunTest(const FString& Parameters)
{
	UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
	if (World == nullptr) { AddError(TEXT("Test world missing")); return false; }
	APaxGalaxyGameMode* Mode = World->SpawnActor<APaxGalaxyGameMode>();
	APaxDemoRoundActor* Demo = World->SpawnActor<APaxDemoRoundActor>();
	if (Mode == nullptr || Demo == nullptr) { AddError(TEXT("Game mode or demo missing")); return false; }
	UPaxSessionSubsystem* SharedSession = Mode->EnsureSession();
	SharedSession->GetMutableState().Resources.Energy = 321;
	APaxGalaxyCameraRig* Rig = nullptr;
	UPaxSelectionComponent* Selection = nullptr;
	APaxGalaxyMapActor* Map = APaxGalaxyGameMode::SpawnGalaxy(World, 42, 8, Rig, Selection);
	Demo->BuildPlanning();
	Demo->BuildPlanning();
	TestTrue(TEXT("Demo uses the game mode session"), Demo->GetSession() == SharedSession);
	TestEqual(TEXT("Reused demo keeps the existing economy"), Demo->GetSession()->GetState().Resources.Energy, 321);
	TestTrue(TEXT("Demo uses the existing galaxy"), Demo->GetGalaxyMap() == Map);
	TestEqual(TEXT("Demo planning is idempotent for the galaxy"), CountActors<APaxGalaxyMapActor>(World), 1);
	TestEqual(TEXT("Demo planning is idempotent for the camera"), CountActors<APaxGalaxyCameraRig>(World), 1);
	TestEqual(TEXT("Demo planning is idempotent for lighting"), CountActors<ADirectionalLight>(World), 1);
	return true;
}

// Catches unrelated ISM instance indices being interpreted as galaxy-system indices.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxInteractionSelectionComponentTest, "Pax.Interaction.Selection.Component",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxInteractionSelectionComponentTest::RunTest(const FString& Parameters)
{
	UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
	if (World == nullptr) { AddError(TEXT("Test world missing")); return false; }
	APaxGalaxyMapActor* Map = World->SpawnActor<APaxGalaxyMapActor>();
	Map->BuildGalaxy(42, 8);
	UPaxSelectionComponent* Selection = NewObject<UPaxSelectionComponent>(Map);
	Selection->RegisterComponent();
	Selection->Initialize(Map);
	AActor* OtherActor = World->SpawnActor<AActor>();
	UInstancedStaticMeshComponent* OtherInstances = NewObject<UInstancedStaticMeshComponent>(OtherActor);
	OtherActor->SetRootComponent(OtherInstances);
	OtherInstances->SetStaticMesh(Map->GetStarsComponent()->GetStaticMesh());
	OtherInstances->SetCollisionProfileName(TEXT("BlockAll"));
	OtherInstances->RegisterComponent();
	const FVector OtherPosition(300000.0f, 300000.0f, 1000.0f);
	OtherInstances->AddInstance(FTransform(FRotator::ZeroRotator, OtherPosition, FVector(10.0f)));
	const FVector RayOrigin = OtherPosition + FVector(0.0f, 0.0f, 5000.0f);
	FHitResult Hit;
	FCollisionQueryParams QueryParams;
	QueryParams.bTraceComplex = true;
	TestTrue(TEXT("Fixture ray hits an unrelated instance"), World->LineTraceSingleByChannel(
		Hit, RayOrigin, RayOrigin - FVector(0.0f, 0.0f, 10000.0f), ECC_Visibility, QueryParams)
		&& Hit.Component.Get() == OtherInstances && Hit.Item == 0);
	TestFalse(TEXT("Unrelated instances cannot select a galaxy system"),
		Selection->SelectAtWorldRay(RayOrigin, FVector(0.0f, 0.0f, -1.0f)));
	TestEqual(TEXT("No system selected"), Selection->GetSelectedSystemId(), -1);
	return true;
}

// A selection outline must leave the star/planets visible and remain transparent to selection rays.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxInteractionHollowRingTest, "Pax.Interaction.Selection.HollowRing",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxInteractionHollowRingTest::RunTest(const FString& Parameters)
{
	UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
	if (!World) { AddError(TEXT("Test world missing")); return false; }
	APaxGalaxyMapActor* Map = World->SpawnActor<APaxGalaxyMapActor>();
	Map->BuildGalaxy(42, 8);
	UPaxSelectionComponent* Selection = NewObject<UPaxSelectionComponent>(Map);
	Selection->RegisterComponent(); Selection->Initialize(Map);
	const FVector Star = Map->GetStarPositions()[0];
	TestTrue(TEXT("The first star can be selected"), Selection->SelectAtWorldPosition(Star));
	APaxSelectionRingActor* Initial = Cast<APaxSelectionRingActor>(Selection->GetSelectionRing());
	if (!Initial || !Initial->RingMesh || !Initial->RingMesh->GetStaticMesh())
	{
		AddError(TEXT("Selection geometry missing")); return false;
	}
	TestTrue(TEXT("The marker cannot block world selection"), Initial->RingMesh->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
	TestFalse(TEXT("The marker adds no shadow geometry"), Initial->RingMesh->CastShadow);

	const FBox MeshBounds = Initial->RingMesh->GetStaticMesh()->GetBoundingBox();
	TArray<FBox> Pieces;
	if (const UInstancedStaticMeshComponent* Instances = Cast<UInstancedStaticMeshComponent>(Initial->RingMesh))
	{
		for (int32 Index = 0; Index < Instances->GetInstanceCount(); ++Index)
		{
			FTransform Transform;
			if (Instances->GetInstanceTransform(Index, Transform, true)) { Pieces.Add(MeshBounds.TransformBy(Transform.ToMatrixWithScale())); }
		}
	}
	else { Pieces.Add(MeshBounds.TransformBy(Initial->RingMesh->GetComponentTransform().ToMatrixWithScale())); }
	TestTrue(TEXT("The outline has rendered geometry"), !Pieces.IsEmpty());
	bool bCenterClear = !Pieces.IsEmpty();
	bool bCompactOutline = !Pieces.IsEmpty();
	for (const FBox& Piece : Pieces)
	{
		const FBox Projected(FVector(Piece.Min.X, Piece.Min.Y, Star.Z), FVector(Piece.Max.X, Piece.Max.Y, Star.Z));
		bCenterClear &= Projected.ComputeSquaredDistanceToPoint(Star) > FMath::Square(400.0);
		for (int32 Corner = 0; Corner < 4; ++Corner)
		{
			const FVector Point(Corner & 1 ? Piece.Max.X : Piece.Min.X, Corner & 2 ? Piece.Max.Y : Piece.Min.Y, Star.Z);
			bCompactOutline &= FVector::DistSquared2D(Point, Star) < FMath::Square(750.0);
		}
	}
	TestTrue(TEXT("Rendered pieces leave the star-sized central opening empty"), bCenterClear);
	TestTrue(TEXT("The outline stays close to the selected star"), bCompactOutline);
	for (int32 Sample = 0; Sample < 12; ++Sample)
	{
		const double Angle = 2.0 * PI * Sample / 12.0;
		const FVector Point = Star + FVector(FMath::Cos(Angle) * 600.0, FMath::Sin(Angle) * 600.0, 0.0);
		bool bCovered = false;
		for (const FBox& Piece : Pieces)
		{
			const FBox Projected(FVector(Piece.Min.X, Piece.Min.Y, Star.Z), FVector(Piece.Max.X, Piece.Max.Y, Star.Z));
			bCovered |= Projected.ExpandBy(20.0).IsInsideOrOn(Point);
		}
		TestTrue(TEXT("The outline surrounds the star on every side"), bCovered);
	}

	FHitResult Hit;
	FCollisionQueryParams Params; Params.bTraceComplex = true;
	TestTrue(TEXT("A selection ray still reaches the star through the marker"), World->LineTraceSingleByChannel(Hit,
		Star + FVector(0.0, 0.0, 5000.0), Star - FVector(0.0, 0.0, 5000.0), ECC_Visibility, Params)
		&& Hit.Component.Get() == Map->GetStarsComponent());
	Selection->SelectAtWorldPosition(Star);
	TestTrue(TEXT("Selecting the same star reuses the existing outline"), Selection->GetSelectionRing() == Initial);
	const FVector OtherStar = Map->GetStarPositions()[1];
	Selection->SelectAtWorldPosition(OtherStar);
	TestTrue(TEXT("Selecting another star moves the same outline"), Selection->GetSelectionRing() == Initial);
	TestTrue(TEXT("The reused outline follows its selected star"), Selection->GetSelectionRing()
		&& Selection->GetSelectionRing()->GetActorLocation().Equals(OtherStar, 0.1));
	TestEqual(TEXT("Selection keeps only one live outline actor"), CountActors<APaxSelectionRingActor>(World), 1);
	Selection->ClearSelection();
	TestNull(TEXT("Clearing selection removes the outline"), Selection->GetSelectionRing());
	return true;
}

// Catches battle playback without a view switch and without a return after Skip.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxInteractionBattleReturnTest, "Pax.Interaction.Battle.Return",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxInteractionBattleReturnTest::RunTest(const FString& Parameters)
{
	// These fixtures use an Editor world, without the game's actor initialization.
	FEditorScriptExecutionGuard ScriptExecution;
	UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
	if (World == nullptr) { AddError(TEXT("Test world missing")); return false; }
	APlayerController* PC = CreateCameraController(World);
	APaxGalaxyGameMode* Mode = World->SpawnActor<APaxGalaxyGameMode>();
	APaxGalaxyCameraRig* Rig = nullptr;
	UPaxSelectionComponent* Selection = nullptr;
	APaxGalaxyGameMode::SpawnGalaxy(World, 42, 8, Rig, Selection);
	if (PC == nullptr || Mode == nullptr || Rig == nullptr) { AddError(TEXT("Battle fixture missing")); return false; }
	PC->bAutoManageActiveCameraTarget = false;
	PC->SetViewTarget(Rig);
	Mode->StartBattle(0);
	APaxBattleSequenceActor* Sequence = Mode->GetBattleSequence();
	if (Sequence == nullptr) { AddError(TEXT("Battle sequence missing")); return false; }
	TestTrue(TEXT("Battle uses its cinematic camera"), PC->GetViewTarget() == Sequence);
	Sequence->SkipToEnd();
	TestTrue(TEXT("Skip returns to the strategic map"), PC->GetViewTarget() == Rig);
	return true;
}

// Catches a nonlethal/retreat completion leaving the spectator in the Battle phase.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxInteractionDemoFinishTest, "Pax.Interaction.Demo.Finish",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxInteractionDemoFinishTest::RunTest(const FString& Parameters)
{
	FEditorScriptExecutionGuard ScriptExecution;
	UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
	if (World == nullptr) { AddError(TEXT("Test world missing")); return false; }
	APaxDemoRoundActor* Demo = World->SpawnActor<APaxDemoRoundActor>();
	if (Demo == nullptr) { AddError(TEXT("Demo fixture missing")); return false; }
	Demo->BuildPlanning();
	APlayerController* PC = CreateCameraController(World);
	if (PC == nullptr) { AddError(TEXT("Demo controller missing")); return false; }
	for (TActorIterator<APaxGalaxyCameraRig> It(World); It; ++It) { PC->SetViewTarget(*It); break; }
	AActor* MapView = PC->GetViewTarget();
	Demo->StartBattle();
	APaxBattleSequenceActor* Sequence = Demo->GetSequence();
	if (Sequence == nullptr) { AddError(TEXT("Demo battle sequence missing")); return false; }
	const TArray<int32> Hull = {100, 80};
	const TArray<int32> Shield = {10, 0};
	const TArray<bool> Retreat = {false, true};
	Sequence->BuildFromRounds(Hull, Hull, Shield, Shield, Retreat);
	Sequence->Play();
	Sequence->AdvanceForTest(Sequence->GetDuration() + 0.1f);
	TestTrue(TEXT("Nonlethal completion reaches the result phase"), Demo->GetPhase() == EPaxDemoPhase::Result);
	TestTrue(TEXT("Completed demo restores the strategic camera"), PC->GetViewTarget() == MapView);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxInteractionFocusSelectedTest, "Pax.Interaction.Navigation.FocusSelected",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxInteractionFocusSelectedTest::RunTest(const FString& Parameters)
{
	UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
	if (!World) { AddError(TEXT("Test world missing")); return false; }
	APaxGalaxyMapActor* Map = World->SpawnActor<APaxGalaxyMapActor>();
	APaxGalaxyCameraRig* Rig = World->SpawnActor<APaxGalaxyCameraRig>();
	APaxGalaxyPlayerController* PC = World->SpawnActor<APaxGalaxyPlayerController>();
	Map->BuildGalaxy(42, 8);
	UPaxSelectionComponent* Selection = NewObject<UPaxSelectionComponent>(Map);
	Selection->RegisterComponent(); Selection->Initialize(Map);
	PC->SetMapActor(Map); PC->SetOrbitCamera(Rig->GetOrbitComponent()); PC->SetSelection(Selection);
	UPaxOrbitCameraComponent* Orbit = Rig->GetOrbitComponent();
	Orbit->Orbit(47.0f, -12.0f);
	Orbit->Pan(7000.0f, -3000.0f);
	const FVector BeforeSelection = Rig->GetCameraComponent()->GetComponentLocation();
	PC->FocusSelectedSystem();
	TestTrue(TEXT("Focusing without a selected system preserves the view"),
		Rig->GetCameraComponent()->GetComponentLocation().Equals(BeforeSelection));
	const FVector Star = Map->GetStarPositions()[2];
	Selection->SelectAtWorldPosition(Star);
	PC->FocusSelectedSystem();
	Orbit->TickComponent(UPaxOrbitCameraComponent::FocusTransitionSeconds, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Focus recenters on the selected system after rotated navigation"), Orbit->GetTarget().Equals(Star, 0.5f));
	TestTrue(TEXT("Focus moves the real camera into the system-detail range"),
		FMath::IsNearlyEqual(FVector::Dist(Rig->GetCameraComponent()->GetComponentLocation(), Star), 12500.0f, 1.0f));
	TestTrue(TEXT("The focused view looks at the selected system"), Rig->GetCameraComponent()->GetForwardVector().Equals(
		(Star - Rig->GetCameraComponent()->GetComponentLocation()).GetSafeNormal(), 0.001f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxInteractionOverviewTest, "Pax.Interaction.Navigation.Overview",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxInteractionOverviewTest::RunTest(const FString& Parameters)
{
	UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
	if (!World) { AddError(TEXT("Test world missing")); return false; }
	APaxGalaxyCameraRig* Rig = World->SpawnActor<APaxGalaxyCameraRig>();
	APaxGalaxyPlayerController* PC = World->SpawnActor<APaxGalaxyPlayerController>();
	UPaxOrbitCameraComponent* Orbit = Rig->GetOrbitComponent();
	PC->SetOrbitCamera(Orbit);
	Orbit->Orbit(75.0f, -30.0f); Orbit->Pan(3000.0f, 2000.0f); Orbit->Zoom(5.0f);
	PC->ShowGalaxyOverview();
	TestTrue(TEXT("Overview recenters the entire galaxy"), Orbit->GetTarget().Equals(FVector::ZeroVector, 0.5f));
	TestTrue(TEXT("Overview uses the full-galaxy distance"), FMath::IsNearlyEqual(Orbit->GetDistance(), 110000.0f, 1.0f));
	TestTrue(TEXT("Overview restores the overhead pitch"), FMath::IsNearlyEqual(Orbit->GetPitch(), -55.0f, 0.01f));
	TestTrue(TEXT("Overview moves the visible camera to the overview sphere"),
		FMath::IsNearlyEqual(Rig->GetCameraComponent()->GetComponentLocation().Size(), 110000.0f, 1.0f));
	return true;
}

// Focusing a system must frame all its planets in the playable area between HUD panels.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxInteractionSystemFramingTest, "Pax.Interaction.Navigation.SystemFraming",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxInteractionSystemFramingTest::RunTest(const FString& Parameters)
{
	UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
	if (!World) { AddError(TEXT("Test world missing")); return false; }
	APaxGalaxyCameraRig* Rig = nullptr;
	UPaxSelectionComponent* Selection = nullptr;
	APaxGalaxyMapActor* Map = APaxGalaxyGameMode::SpawnGalaxy(World, 42, 8, Rig, Selection);
	APaxGalaxyPlayerController* PC = World->SpawnActor<APaxGalaxyPlayerController>();
	if (!Map || !Rig || !Selection || !PC) { AddError(TEXT("Navigation scene missing")); return false; }
	PC->SetMapActor(Map); PC->SetOrbitCamera(Rig->GetOrbitComponent()); PC->SetSelection(Selection);
	const TArray<TObjectPtr<USplineMeshComponent>> Routes = Map->GetRouteSplineMeshes();
	TestTrue(TEXT("The overview has galaxy routes"), !Routes.IsEmpty());
	TArray<UInstancedStaticMeshComponent*> MapInstances;
	Map->GetComponents(MapInstances);
	UInstancedStaticMeshComponent* Grid = nullptr;
	for (UInstancedStaticMeshComponent* Component : MapInstances)
	{
		if (Component->GetFName() == FName(TEXT("NavigationGrid"))) { Grid = Component; break; }
	}
	if (!Grid) { AddError(TEXT("Navigation grid missing")); return false; }
	UPaxOrbitCameraComponent* Orbit = Rig->GetOrbitComponent();
	const UCameraComponent* Camera = Rig->GetCameraComponent();
	for (const float Yaw : {0.0f, 75.0f})
	{
		Orbit->Orbit(Yaw - Orbit->GetYaw(), -55.0f - Orbit->GetPitch());
		for (const int32 SystemId : Map->GetStarSystemIds())
		{
			Selection->SelectAtWorldPosition(Map->FindStarPositionById(SystemId));
			PC->FocusSelectedSystem();
			Orbit->TickComponent(UPaxOrbitCameraComponent::FocusTransitionSeconds, LEVELTICK_All, nullptr);
			Map->TickActor(0.016f, LEVELTICK_All, Map->PrimaryActorTick);
			APaxSystemDetailActor* Detail = Map->GetSystemDetail();
			if (!Detail) { AddError(TEXT("Focused system detail missing")); continue; }
			TestFalse(TEXT("System detail hides the galaxy grid"), Grid->IsVisible());
			for (const USplineMeshComponent* Route : Routes)
			{
				TestFalse(TEXT("System detail hides large-scale galaxy routes"), Route->IsVisible());
			}
			TArray<UStaticMeshComponent*> Surfaces;
			Detail->GetComponents(Surfaces);
			int32 PlanetCount = 0;
			const double FocalPixels = 1920.0 / (2.0 * FMath::Tan(FMath::DegreesToRadians(Camera->FieldOfView * 0.5f)));
			for (const UStaticMeshComponent* Surface : Surfaces)
			{
				const UStaticMesh* Mesh = Surface->GetStaticMesh();
				if (!Mesh || !Surface->GetName().StartsWith(TEXT("Planet"))) { continue; }
				++PlanetCount;
				const FVector Center = Surface->GetComponentTransform().TransformPosition(Mesh->GetBounds().Origin);
				const double Radius = Mesh->GetBounds().SphereRadius * Surface->GetComponentScale().GetAbsMax();
				const FVector Relative = Center - Camera->GetComponentLocation();
				const double Depth = FVector::DotProduct(Relative, Camera->GetForwardVector());
				if (Depth <= Radius) { AddError(TEXT("A planet intersects or lies behind the camera plane")); continue; }
				// Perspective silhouette extrema of a bounding sphere, using the actual camera basis/FOV.
				auto ProjectAxis = [&](double Axis)
				{
					const double Denominator = Depth * Depth - Radius * Radius;
					const double Extent = Radius * FMath::Sqrt(Axis * Axis + Denominator);
					return FVector2D((Axis * Depth - Extent) / Denominator, (Axis * Depth + Extent) / Denominator);
				};
				const FVector2D Horizontal = ProjectAxis(FVector::DotProduct(Relative, Camera->GetRightVector()));
				const FVector2D Vertical = ProjectAxis(FVector::DotProduct(Relative, Camera->GetUpVector()));
				const double Left = 960.0 + FocalPixels * Horizontal.X;
				const double Right = 960.0 + FocalPixels * Horizontal.Y;
				const double Top = 540.0 - FocalPixels * Vertical.Y;
				const double Bottom = 540.0 - FocalPixels * Vertical.X;
				TestTrue(FString::Printf(TEXT("System %d yaw %.0f %s is fully inside the unobscured 1080p view"),
					SystemId, Yaw, *Surface->GetName()), Left >= 400.0 && Right <= 1470.0 && Top >= 128.0 && Bottom <= 1000.0);
			}
			TestEqual(TEXT("Every focused system presents all three planet surfaces"), PlanetCount, 3);
		}
	}
	PC->ShowGalaxyOverview();
	Map->TickActor(0.016f, LEVELTICK_All, Map->PrimaryActorTick);
	TestNull(TEXT("Overview removes the system detail"), Map->GetSystemDetail());
	TestTrue(TEXT("Overview restores the galaxy grid"), Grid->IsVisible());
	TestEqual(TEXT("Detail switching preserves route components"), Map->GetRouteSplineMeshes().Num(), Routes.Num());
	for (const USplineMeshComponent* Route : Routes)
	{
		TestTrue(TEXT("Overview restores galaxy routes"), Route->IsVisible());
		TestTrue(TEXT("Overview reuses its existing route components"), Map->GetRouteSplineMeshes().Contains(Route));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxInteractionNavigationKeysTest, "Pax.Interaction.Navigation.KeysOnce",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxInteractionNavigationKeysTest::RunTest(const FString& Parameters)
{
	UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
	if (!World) { AddError(TEXT("Test world missing")); return false; }
	APaxGalaxyPlayerController* PC = World->SpawnActor<APaxGalaxyPlayerController>();
	PC->SetupInputComponent(); PC->SetupInputComponent();
	UInputComponent* Input = PC->GetInputComponent();
	if (!Input) { AddError(TEXT("Navigation input missing")); return false; }
	int32 Focus = 0, Overview = 0, DoubleClick = 0;
	for (const FInputKeyBinding& Binding : Input->KeyBindings)
	{
		if (!Binding.KeyDelegate.IsBound()) { continue; }
		if (Binding.Chord.Key.GetFName() == FName(TEXT("F")) && Binding.KeyEvent == IE_Pressed) { ++Focus; }
		if (Binding.Chord.Key.GetFName() == FName(TEXT("Home")) && Binding.KeyEvent == IE_Pressed) { ++Overview; }
		if (Binding.Chord.Key.GetFName() == FName(TEXT("LeftMouseButton")) && Binding.KeyEvent == IE_DoubleClick) { ++DoubleClick; }
	}
	TestEqual(TEXT("F is bound once"), Focus, 1);
	TestEqual(TEXT("Home is bound once"), Overview, 1);
	TestEqual(TEXT("Double-click is bound once"), DoubleClick, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxInteractionLabelFacingTest, "Pax.Interaction.Map.LabelFacing",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxInteractionLabelFacingTest::RunTest(const FString& Parameters)
{
	UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
	if (!World) { AddError(TEXT("Test world missing")); return false; }
	APaxGalaxyMapActor* Map = World->SpawnActor<APaxGalaxyMapActor>();
	APaxGalaxyCameraRig* Rig = World->SpawnActor<APaxGalaxyCameraRig>();
	Map->BuildGalaxy(42, 8);
	Map->SetOrbitCamera(Rig->GetOrbitComponent());
	TArray<UTextRenderComponent*> Labels;
	Map->GetComponents(Labels);
	TestEqual(TEXT("Billboarding preserves all star labels"), Labels.Num(), 8);
	if (Labels.IsEmpty()) { return false; }
	auto CheckFacing = [&]()
	{
		Map->TickActor(0.016f, LEVELTICK_All, Map->PrimaryActorTick);
		const UCameraComponent* Camera = Rig->GetCameraComponent();
		for (UTextRenderComponent* Label : Labels)
		{
			TestTrue(TEXT("Text normal faces the strategic camera"), Label->GetForwardVector().Equals(-Camera->GetForwardVector(), 0.001f));
			TestTrue(TEXT("Text up follows screen up"), Label->GetUpVector().Equals(Camera->GetUpVector(), 0.001f));
			// TextRender's glyphs run along local -Y, unlike the component +Y axis.
			TestTrue(TEXT("Text baseline reads toward screen right"), (-Label->GetRightVector()).Equals(Camera->GetRightVector(), 0.001f));
		}
	};
	auto CheckReadableSize = [&]()
	{
		const UCameraComponent* Camera = Rig->GetCameraComponent();
		const double Depth = FVector::DotProduct(Labels[0]->GetComponentLocation() - Camera->GetComponentLocation(), Camera->GetForwardVector());
		// This Editor-world fixture has no game viewport; use the 1920px reference.
		const double ProjectedPixels = Labels[0]->WorldSize * 1920.0
			/ (2.0 * Depth * FMath::Tan(FMath::DegreesToRadians(Camera->FieldOfView * 0.5f)));
		TestTrue(TEXT("The navigation label stays readable without dominating the screen"), ProjectedPixels >= 15.0 && ProjectedPixels <= 19.0);
	};
	Rig->GetOrbitComponent()->Zoom(FMath::Loge(110000.0f / Rig->GetOrbitComponent()->GetDistance()) / FMath::Loge(0.9f));
	Rig->GetOrbitComponent()->Orbit(0.0f, -25.0f);
	CheckFacing();
	CheckReadableSize();
	Rig->GetOrbitComponent()->Orbit(75.0f, 10.0f);
	CheckFacing();
	UPaxSelectionComponent* Selection = NewObject<UPaxSelectionComponent>(Map);
	Selection->RegisterComponent(); Selection->Initialize(Map);
	APaxGalaxyPlayerController* PC = World->SpawnActor<APaxGalaxyPlayerController>();
	PC->SetMapActor(Map); PC->SetOrbitCamera(Rig->GetOrbitComponent()); PC->SetSelection(Selection);
	Selection->SelectAtWorldPosition(Map->GetStarPositions()[0]);
	PC->FocusSelectedSystem();
	Rig->GetOrbitComponent()->TickComponent(UPaxOrbitCameraComponent::FocusTransitionSeconds, LEVELTICK_All, nullptr);
	CheckFacing();
	CheckReadableSize();
	return true;
}
