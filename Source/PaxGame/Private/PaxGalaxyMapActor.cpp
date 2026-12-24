#include "PaxGalaxyMapActor.h"
#include "PaxMapPresentation.h"
#include "PaxSolarAppearance.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Camera/CameraComponent.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Engine/LocalPlayer.h"
#include "SceneView.h"
#include "Components/SplineMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "UnrealClient.h"
#include "Widgets/SWindow.h"
#include "Logging/LogMacros.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/UObjectGlobals.h" // LoadObject (Laufzeit-Asset-Lookup ohne Konstruktor-Kontext)

#include "FPaxSimTypes.h"      // aus PaxSim
#include "FGalaxyGenerator.h"  // aus PaxSim
#include "PaxMaterialLibrary.h"
#include "PaxOrbitCamera.h"
#include "PaxSelection.h"
#include "PaxSystemDetail.h"
#include "PaxCampaignSubsystem.h"
#include "PaxSystemNavigationActor.h"
#include "PaxBuildingVisualsActor.h"
#include "PaxUiMotion.h"
#include "PaxAppShellWidget.h"
#include "PaxGalaxyPlayerController.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
// Known captions sit below-right of their star; unknown marks stay tight on the star.
const FVector KnownSystemLabelOffset(700.0, -1700.0, 180.0);
const FVector UnknownSystemLabelOffset(560.0, -520.0, 160.0);
const FColor UnknownSystemLabelColor(126, 168, 192);
}

APaxGalaxyMapActor::APaxGalaxyMapActor()
{
	MapRoot = CreateDefaultSubobject<USceneComponent>(TEXT("MapRoot"));
	// Movable: die Karte wird zur Laufzeit (GameMode/Tests) befuellt und verschoben.
	MapRoot->SetMobility(EComponentMobility::Movable);
	SetRootComponent(MapRoot);

	StarsComponent = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Stars"));
	StarsComponent->SetupAttachment(MapRoot);
	// Movable: die Karte wird zur Laufzeit (GameMode/Tests) befuellt; Static wuerde
	// SetStaticMesh/Instanz-Aufbau im Spiel mit Warnungen quittieren.
	StarsComponent->SetMobility(EComponentMobility::Movable);
	StarsComponent->bUseDefaultCollision = true;
	NavigationGrid = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("NavigationGrid"));
	NavigationGrid->SetupAttachment(MapRoot);
	NavigationGrid->SetMobility(EComponentMobility::Movable);
	NavigationGrid->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	NavigationGrid->SetCastShadow(false);
	RouteMarkers = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("RouteMarkers"));
	RouteMarkers->SetupAttachment(MapRoot);
	RouteMarkers->SetMobility(EComponentMobility::Movable);
	RouteMarkers->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RouteMarkers->SetCastShadow(false);
	AiBorderMarkers = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("AiBorderMarkers"));
	AiBorderMarkers->SetupAttachment(MapRoot);
	AiBorderMarkers->SetMobility(EComponentMobility::Movable);
	AiBorderMarkers->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	AiBorderMarkers->SetCastShadow(false);
	FrontierMarkers = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("FrontierMarkers"));
	FrontierMarkers->SetupAttachment(MapRoot);
	FrontierMarkers->SetMobility(EComponentMobility::Movable);
	FrontierMarkers->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FrontierMarkers->SetCastShadow(false);
	FreePortMarkers = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("FreePortMarkers"));
	FreePortMarkers->SetupAttachment(MapRoot);
	FreePortMarkers->SetMobility(EComponentMobility::Movable);
	FreePortMarkers->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FreePortMarkers->SetCastShadow(false);
	DiscoveryMarkers = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("DiscoveryMarkers"));
	DiscoveryMarkers->SetupAttachment(MapRoot);
	DiscoveryMarkers->SetMobility(EComponentMobility::Movable);
	DiscoveryMarkers->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	DiscoveryMarkers->SetCastShadow(false);

	// Einzige Asset-Abhaengigkeit: Engine-Basis-Form (Regel: keine eigenen Assets).
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (SphereMesh.Succeeded())
	{
		StarsComponent->SetStaticMesh(SphereMesh.Object);
		if (RouteMarkers) { RouteMarkers->SetStaticMesh(SphereMesh.Object); }
		if (AiBorderMarkers) { AiBorderMarkers->SetStaticMesh(SphereMesh.Object); }
		if (FrontierMarkers) { FrontierMarkers->SetStaticMesh(SphereMesh.Object); }
		if (FreePortMarkers) { FreePortMarkers->SetStaticMesh(SphereMesh.Object); }
		if (DiscoveryMarkers) { DiscoveryMarkers->SetStaticMesh(SphereMesh.Object); }
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("PaxGalaxyMap: Sphere-Mesh nicht gefunden"));
	}

	PrimaryActorTick.bCanEverTick = true; // Task 7: Tick fuer Planeten-Detailstufe aktiv
}

void APaxGalaxyMapActor::BeginPlay()
{
	Super::BeginPlay();

	if (!bBuilt)
	{
		BuildGalaxy(GalaxySeed, 8);
	}
}

void APaxGalaxyMapActor::BuildGalaxy(int32 Seed, int32 SystemCount)
{
    if (BuildingVisuals) {BuildingVisuals->Destroy();BuildingVisuals=nullptr;}
	if (SystemDetail) { SystemDetail->Destroy(); SystemDetail = nullptr; }
	if (SystemNavigation) { SystemNavigation->Destroy(); SystemNavigation = nullptr; }
	ClearRoutes();
	DetailSystemId = INDEX_NONE;
	if (Selection) { Selection->ClearSelection(); }
	// Idempotenz: alte Instanzen verwerfen.
	StarSystemIds.Reset();
	StarPositions.Reset();
	StarsComponent->ClearInstances();
	GalaxySeed = Seed;
	for (UTextRenderComponent* Label : SystemLabels) { if(Label) { Label->DestroyComponent(); } }
	SystemLabels.Reset();SystemLabelAnchors.Reset();SystemLabelRelations.Reset();CaptionObstacleOverride.Reset();CaptionPixelOffsets.Reset();CaptionSuppressed.Reset();bCaptionLayoutValid=false;
    NavigationGrid->ClearInstances();
	NavigationGrid->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
	NavigationGrid->SetMaterial(0,UPaxMaterialLibrary::CreateStarInstance(this,FLinearColor(.012f,.045f,.075f),1.f));
	for (int32 Line=-6; Line<=6; ++Line)
	{
		NavigationGrid->AddInstance(FTransform(FRotator::ZeroRotator,FVector(0.f,Line*10000.f,-60.f),FVector(1200.f,1.f,.035f)));
		NavigationGrid->AddInstance(FTransform(FRotator::ZeroRotator,FVector(Line*10000.f,0.f,-60.f),FVector(1.f,1200.f,.035f)));
	}

	const std::vector<FSimSystem> Systems = FGalaxyGenerator::Generate(Seed, SystemCount);
	// MID mit Emissive-Farbe (Engine-Material, funktioniert in jedem Build).
	StarMID = UPaxMaterialLibrary::CreateStarInstance(this, FLinearColor(1.0f, .81f, .51f), 8.0f);
	StarMaterial = StarMID;
	StarsComponent->SetMaterial(0, StarMID);

	// Das Engine-Emissive-Material hat kein InstancedStaticMeshes-Usage-Flag; im
	// Spiel wird daher das Default-Material (grau, lit) verwendet. Ohne Licht in
	// der Szene waere das schwarz - der GameMode spawnt Key + Ambient (SpawnLighting).

	for (const FSimSystem& System : Systems)
	{
		const FVector WorldPosition(System.PositionX * MapScale, System.PositionY * MapScale, 0.0f);
		StarSystemIds.Add(System.Id);
		StarPositions.Add(GetActorTransform().TransformPosition(WorldPosition));
		// Sternradius ~20 m: bei 50000 cm Kartenradius und ~30000 cm Kameraabstand
		// bleibt ein Stern mehrere Pixel gross (sonst sub-pixel und unsichtbar).
		StarsComponent->AddInstance(FTransform(FRotator::ZeroRotator, WorldPosition, FVector(7.0f)));
		static const TCHAR* Names[] = {TEXT("SOL"),TEXT("ALTAIR"),TEXT("VEGA"),TEXT("SIRIUS"),TEXT("RIGEL"),TEXT("DENEB"),TEXT("MIZAR"),TEXT("CAPELLA")};
		UTextRenderComponent* Label=NewObject<UTextRenderComponent>(this);
		Label->SetupAttachment(MapRoot); Label->SetMobility(EComponentMobility::Movable);
		Label->SetCollisionEnabled(ECollisionEnabled::NoCollision); Label->SetCastShadow(false);
		const int32 NameIndex=(System.Id-1)%UE_ARRAY_COUNT(Names);
		Label->SetText(FText::FromString(System.Id<=8 ? FString(Names[NameIndex]) : FString::Printf(TEXT("%s %d"),Names[NameIndex],System.Id)));
		Label->SetWorldSize(650.f); Label->SetTextRenderColor(FColor(124,173,204));
		Label->SetHorizontalAlignment(EHTA_Left); Label->RegisterComponent();
		Label->SetRelativeLocation(WorldPosition+FVector(700.f,-1700.f,180.f));
		SystemLabelAnchors.Add(WorldPosition+FVector(700.f,-1700.f,180.f));
		Label->SetRelativeRotation(FRotationMatrix::MakeFromXZ(FVector::UpVector,FVector::YAxisVector).Rotator());
		SystemLabels.Add(Label);
	}

	bBuilt = true;
}

void APaxGalaxyMapActor::BindCampaign(UPaxCampaignSubsystem* InCampaign)
{
    ExplicitSystemId=0;++ProjectionRevision;
    if (Campaign) {Campaign->OnCampaignChanged.RemoveAll(this);Campaign->OnCampaignReplaced.RemoveAll(this);}
	// Binding is an explicit generation boundary, including same-seed New/Load.
	UpdateSystemDetail(-1, BIG_NUMBER);
	if (Selection) { Selection->ClearSelection(); }
	Campaign = InCampaign;
    bNavigationDirty=true;
    if (Campaign)
    {
        Campaign->OnCampaignChanged.AddUObject(this,&APaxGalaxyMapActor::MarkNavigationDirty);
        Campaign->OnCampaignReplaced.AddUObject(this,&APaxGalaxyMapActor::MarkNavigationDirty);
    }
	if (!Campaign || !Campaign->HasActiveGame()) { return; }
	const FPaxCampaignState& State = Campaign->GetCampaign()->GetState();
	if (GalaxySeed != State.Setup.Seed || StarSystemIds.Num() != static_cast<int32>(State.Systems.size()))
	{
		BuildGalaxy(State.Setup.Seed, State.Setup.SystemCount);
	}
    if (State.Setup.bExpandedCatalog)
    {
        // PerInstanceRandom is rebuilt from this seed with the scene proxy;
        // object-name-derived editor seeds would change spectra after New/Load.
        StarsComponent->InstancingRandomSeed=PaxSolarAppearance::NormalizeSeed(State.Setup.Seed);
        StarsComponent->AdditionalRandomSeeds.Reset();
        if (UMaterialInterface* Master=UPaxMaterialLibrary::LoadMaster(TEXT("M_PaxSolarSurface")))
        {
#if WITH_EDITOR
            // FinishAll only drains submitted work. Explicitly submit deferred
            // first-use material permutations before capturing the photosphere.
            Master->EnsureIsComplete();
#endif
            if (!StarMID || StarMID->GetMaterial()!=Master)
                StarMID=UMaterialInstanceDynamic::Create(Master,this);
            if (StarMID)
            {
                StarMID->SetScalarParameterValue(TEXT("SimTime"),float(State.Tick*FPaxCampaign::TickSeconds+Campaign->GetClockRemainder()));
                StarMID->SetScalarParameterValue(TEXT("Spectrum"),.5f);
                StarMID->SetScalarParameterValue(TEXT("Brightness"),State.Setup.PhysicalWorldVersion==1?8.f:24.f);
                StarMaterial=StarMID;
                StarsComponent->SetMaterial(0,StarMID);
            }
        }
        StarsComponent->MarkRenderStateDirty();
    }
    else if (StarMID && StarMID->GetMaterial()->GetFName()==TEXT("M_PaxSolarSurface"))
    {
        StarMID=UPaxMaterialLibrary::CreateStarInstance(this,FLinearColor(1.f,.81f,.51f),8.f);
        StarMaterial=StarMID; StarsComponent->SetMaterial(0,StarMID);
    }
	for (const FPaxCampaignSystem& System : State.Systems)
	{
		const int32 Index = StarSystemIds.IndexOfByKey(System.Id);
		if (!StarPositions.IsValidIndex(Index)) { continue; }
		const bool bKnown=Campaign->GetCampaign()->IsSystemDiscovered(GetObserverEmpireId(),System.Id);
		const FVector Local(System.X * MapScale, System.Y * MapScale, 0.0);
		StarPositions[Index] = GetActorTransform().TransformPosition(Local);
		FTransform StarTransform;
		if (StarsComponent->GetInstanceTransform(Index, StarTransform, false))
		{
			StarTransform.SetTranslation(Local);
            const double MeshRadius=StarsComponent->GetStaticMesh()?StarsComponent->GetStaticMesh()->GetBounds().BoxExtent.GetMax():50.;
            const double OverviewRadius=State.Setup.PhysicalWorldVersion==1?540.:State.Setup.bExpandedCatalog?950.:350.;
            StarTransform.SetScale3D(FVector(OverviewRadius/FMath::Max(1.,MeshRadius))*(bKnown?1.f:.28f));
            if (StarBaseScales.Num() != StarsComponent->GetInstanceCount()) { StarBaseScales.SetNum(StarsComponent->GetInstanceCount()); }
            StarBaseScales[Index] = StarTransform.GetScale3D();
			StarsComponent->UpdateInstanceTransform(Index, StarTransform, false, true, true);
		}
		if(DisplayedDiscoveredSystems.Num()!=State.Systems.size())DisplayedDiscoveredSystems.Init(255,State.Systems.size());
		if(DisplayedDiscoveredSystems.IsValidIndex(Index))DisplayedDiscoveredSystems[Index]=bKnown?1:0;
		RefreshSystemLabel(Index,UTF8_TO_TCHAR(System.Name.c_str()),bKnown,static_cast<uint8>(PaxMapPresentation::ERelation::Unclaimed),0,Local);
		if(SystemLabels.IsValidIndex(Index)&&IsValid(SystemLabels[Index])&&SystemLabelAnchors.IsValidIndex(Index))
		{SystemLabels[Index]->SetRelativeLocation(SystemLabelAnchors[Index]);}
		bCaptionLayoutValid=false;
	}
    MarkNavigationDirty();
	BuildRoutes();
    ApplyJumpPreviewScales();
    SetRoutePlan({}, 0, 0, false);
	SetAiBorderFocus({}, false);
	SetFrontierFocus({}, false);
	SetFreePortFocus({}, false);
	RefreshDiscoveryMarkers();
	// Campaign presentation uses the simulation clock. Existing route shaders are
	// deliberately static instead of retaining an unrelated wall-time panner.
	if (UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(RouteMaterial)) { MID->SetScalarParameterValue(TEXT("Speed"), 0.f); }
}

int32 APaxGalaxyMapActor::GetObserverEmpireId() const
{
    return ObserverEmpireOverride>=0?ObserverEmpireOverride:Campaign?Campaign->GetPlayerEmpireId():0;
}

void APaxGalaxyMapActor::SetCaptionObstacleOverrideForTesting(const TArray<FBox2D>& InAbsoluteBounds)
{
    CaptionObstacleOverride=InAbsoluteBounds;
    bCaptionLayoutValid=false;
}

void APaxGalaxyMapActor::RefreshSystemLabel(int32 Index,const FString& Name,bool bKnown,uint8 Relation,int32 OwnCount,const FVector& Local)
{
    if(!SystemLabels.IsValidIndex(Index)||!IsValid(SystemLabels[Index])) {return;}
    using PaxMapPresentation::ERelation;
    const ERelation RelationKind=static_cast<ERelation>(Relation);
    FString Caption;
    if(bKnown)
    {
        Caption=Name;
        if(RelationKind==ERelation::Own) {Caption=FString::Printf(TEXT("%s  ·  %d EIGEN"),*Name,FMath::Max(1,OwnCount));}
        else if(RelationKind==ERelation::Contested) {Caption+=TEXT("  ·  UMKÄMPFT");}
        else if(RelationKind==ERelation::Hostile) {Caption+=TEXT("  ·  FEINDLICH");}
        else if(RelationKind==ERelation::Contact) {Caption+=TEXT("  ·  FREMD");}
    }
    else {Caption=JumpPreviewHovered==StarSystemIds[Index]?TEXT("UNERFORSCHT"):TEXT("?");}
    const auto Tint=PaxMapPresentation::ColorFor(RelationKind);
    const FColor Color=bKnown?FColor(Tint.Red,Tint.Green,Tint.Blue):UnknownSystemLabelColor;
    auto* Label=SystemLabels[Index].Get();
    if(Label->Text.ToString()!=Caption) {Label->SetText(FText::FromString(Caption));}
    if(Label->TextRenderColor!=Color) {Label->SetTextRenderColor(Color);}
    const FVector Anchor=Local+(bKnown?KnownSystemLabelOffset:UnknownSystemLabelOffset);
    if(SystemLabelAnchors.Num()!=SystemLabels.Num()) {SystemLabelAnchors.SetNum(SystemLabels.Num());}
    if(!SystemLabelAnchors[Index].Equals(Anchor,.01)) {SystemLabelAnchors[Index]=Anchor;bCaptionLayoutValid=false;}
    if(SystemLabelRelations.Num()!=StarSystemIds.Num()) {SystemLabelRelations.Init(0,StarSystemIds.Num());}
    if(SystemLabelRelations.IsValidIndex(Index))
    {SystemLabelRelations[Index]=bKnown?uint8(RelationKind==ERelation::Own?3:RelationKind==ERelation::Contested?2:RelationKind==ERelation::Hostile?2:1):uint8(0);}
}

void APaxGalaxyMapActor::SetObserverEmpireId(int32 EmpireId)
{
    if(EmpireId>=0&&(!Campaign||!Campaign->HasActiveGame()||!Campaign->GetCampaign()->FindEmpire(EmpireId)))return;
    if(ObserverEmpireOverride==EmpireId)return;
    ObserverEmpireOverride=EmpireId;
    DisplayedDiscoveredSystems.Init(255,StarSystemIds.Num());
    MarkNavigationDirty();
}

FVector APaxGalaxyMapActor::FindStarPositionById(int32 SystemId) const
{
	const int32 Index = StarSystemIds.IndexOfByKey(SystemId);
	if (Index == INDEX_NONE)
	{
		UE_LOG(LogTemp, Warning, TEXT("PaxGalaxyMap: System-Id %d nicht gefunden"), SystemId);
		return FVector::ZeroVector;
	}
	    return StarPositions[Index];
}

int32 APaxGalaxyMapActor::PickStarSystemAtScreenPosition(const FVector2D& ScreenPosition, double MaxPixelRadius, bool* bOutFromCaption) const
{
    if (bOutFromCaption) { *bOutFromCaption = false; }
    if (IsHidden() || bStarsIsolated || ScreenPosition.ContainsNaN()) { return 0; }
    for (int32 Index = 0; Index < CaptionScreenBounds.Num(); ++Index)
    {
        if (!CaptionScreenBounds[Index].bIsValid || !CaptionScreenBounds[Index].IsInside(ScreenPosition)) { continue; }
        if (StarSystemIds.IsValidIndex(Index) && SystemLabels.IsValidIndex(Index) && IsValid(SystemLabels[Index]) && SystemLabels[Index]->IsVisible())
        {
            if (bOutFromCaption) { *bOutFromCaption = true; }
            return StarSystemIds[Index];
        }
    }
    APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
    if (!PC) { return 0; }
    double Radius = MaxPixelRadius;
    if (Radius <= 0.)
    {
        int32 Width = 0, Height = 0;
        PC->GetViewportSize(Width, Height);
        Radius = FMath::Clamp(30.0 * double(Height > 0 ? Height : 1080) / 1080.0, 18.0, 64.0);
    }
    int32 BestSystem = 0;
    double BestDistance = Radius * Radius;
    for (int32 Index = 0; Index < StarPositions.Num(); ++Index)
    {
        if (!StarSystemIds.IsValidIndex(Index)) { continue; }
        FVector2D Pixel;
        if (!PC->ProjectWorldLocationToScreen(StarPositions[Index], Pixel, true)) { continue; }
        const double Distance = FVector2D::DistSquared(Pixel, ScreenPosition);
        if (Distance < BestDistance) { BestDistance = Distance; BestSystem = StarSystemIds[Index]; }
    }
    return BestSystem;
}

void APaxGalaxyMapActor::BuildRoutes()
{
	// Idempotenz: alte Routen verwerfen.
	ClearRoutes();

	// Einzige Asset-Abhaengigkeit: Engine-Basis-Form per LoadObject
	// (kein ConstructorHelpers – kein Konstruktor-Kontext).
	UStaticMesh* CylinderMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylinderMesh == nullptr)
	{
		UE_LOG(LogTemp, Error, TEXT("PaxGalaxyMap: Cylinder-Mesh nicht gefunden"));
		return;
	}

	// Kuehles Blau als eigenstaendige MID (unlit, in jedem Build sichtbar).
	const bool Expanded=Campaign&&Campaign->HasActiveGame()&&Campaign->GetCampaign()->GetState().Setup.bExpandedCatalog;
	RouteMaterial = UPaxMaterialLibrary::CreateRouteInstance(this,
        Expanded ? FLinearColor(.16f,.93f,1.62f) : FLinearColor(.12f,.42f,.64f), .12f);

	// Campaigns reuse the cached deterministic route graph of their current layout;
	// the standalone map falls back to the same generator for the seeded galaxy.
	std::vector<FSimRoute> GeneratedRoutes;
	const std::vector<FSimRoute>* RouteSource = nullptr;
	if (Campaign && Campaign->HasActiveGame())
	{
		RouteSource = &Campaign->GetCampaign()->GetGalaxyRoutes();
	}
	else
	{
		GeneratedRoutes = FGalaxyGenerator::GenerateRoutes(FGalaxyGenerator::Generate(GalaxySeed, StarSystemIds.Num()));
		RouteSource = &GeneratedRoutes;
	}
	const std::vector<FSimRoute>& Routes = *RouteSource;
	for (const FSimRoute& Route : Routes)
	{
		bool bRouteVisible=true;
		if(Campaign&&Campaign->HasActiveGame()&&Campaign->GetCampaign()->GetState().Setup.GalaxyFogOfWarVersion==1)
		{
			const int32 Observer=GetObserverEmpireId();
			bRouteVisible=Campaign->GetCampaign()->IsSystemDiscovered(Observer,Route.FromSystemId)
				||Campaign->GetCampaign()->IsSystemDiscovered(Observer,Route.ToSystemId);
		}
		const FVector FromPos = GetActorTransform().InverseTransformPosition(FindStarPositionById(Route.FromSystemId));
		const FVector ToPos = GetActorTransform().InverseTransformPosition(FindStarPositionById(Route.ToSystemId));
		USplineMeshComponent* SplineMesh = NewObject<USplineMeshComponent>(this);
		// Movable: Routen entstehen zur Laufzeit (BuildRoutes) - Static wuerde
		// SetStaticMesh im Spiel mit Warnungen quittieren.
		SplineMesh->SetMobility(EComponentMobility::Movable);
		SplineMesh->SetupAttachment(MapRoot);
		SplineMesh->RegisterComponent();
		SplineMesh->SetStaticMesh(CylinderMesh);
		SplineMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		SplineMesh->SetCastShadow(false);
		SplineMesh->SetForwardAxis(ESplineMeshAxis::Z);
		const FVector Direction = (ToPos - FromPos).GetSafeNormal();
		const float Length = FVector::Dist(FromPos, ToPos);
		// Shallow, consistent arc gives each lane a readable curve while both
		// endpoints stay exactly on their star centres.
		const FVector LeftNormal(-Direction.Y, Direction.X, 0.f);
		const FVector Bow = LeftNormal * (Length * .11f);
		SplineMesh->SetStartAndEnd(FromPos, Direction * Length + Bow, ToPos, Direction * Length - Bow);
		const float RouteWidth = IsPhysicalSystemModel() ? 1.85f : 1.3f;
		SplineMesh->SetStartScale(FVector2D(RouteWidth));
		SplineMesh->SetEndScale(FVector2D(RouteWidth));
		SplineMesh->SetMaterial(0, RouteMaterial);
		SplineMesh->SetVisibility(bRouteVisible);
		RouteSplineMeshes.Add(SplineMesh);
		RouteSystemEndpoints.Add(FIntPoint(Route.FromSystemId,Route.ToSystemId));
	}
}

void APaxGalaxyMapActor::ClearRoutes()
{
	for (USplineMeshComponent* SplineMesh : RouteSplineMeshes)
	{
		if (IsValid(SplineMesh))
		{
			SplineMesh->DestroyComponent();
		}
	}
	RouteSplineMeshes.Reset();
	RouteSystemEndpoints.Reset();
}

void APaxGalaxyMapActor::SetOrbitCamera(UPaxOrbitCameraComponent* InCamera)
{
	OrbitCamera = InCamera;
}

void APaxGalaxyMapActor::SetSelection(UPaxSelectionComponent* InSelection)
{
	Selection = InSelection;
}

APaxSystemDetailActor* APaxGalaxyMapActor::GetSystemDetail() const
{
	return SystemDetail;
}

void APaxGalaxyMapActor::UpdateSystemDetail(int32 SelectedSystemId, float CameraDistanceToSelectedStar)
{
    const bool Physical=IsPhysicalSystemModel();
    if(Physical) SelectedSystemId=ExplicitSystemId;
	const bool bWantsDetail = (!IsHidden() && StarSystemIds.Contains(SelectedSystemId) && (Physical?ExplicitSystemId>0:CameraDistanceToSelectedStar < PlanetZoomThreshold)
		&& (!Campaign || (Campaign->HasActiveGame() && Campaign->IsNetworkSynchronized()
			&&Campaign->GetCampaign()->IsSystemDiscovered(Campaign->GetPlayerEmpireId(),SelectedSystemId))));
	const bool bChangedSystem = DetailSystemId != SelectedSystemId;
	const bool Expanded=Campaign&&Campaign->HasActiveGame()&&Campaign->GetCampaign()->GetState().Setup.bExpandedCatalog;
	const bool Isolate=Expanded&&bWantsDetail;
	if (Isolate&&!bStarsIsolated)
	{
		OverviewStarCollision=StarsComponent->GetCollisionEnabled();
		StarsComponent->SetVisibility(false);StarsComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);bStarsIsolated=true;
	}
	else if (!Isolate&&bStarsIsolated)
	{
		StarsComponent->SetVisibility(true);StarsComponent->SetCollisionEnabled(OverviewStarCollision);bStarsIsolated=false;
	}
	for (int32 Index=0;Index<SystemLabels.Num();++Index)
	{
		if (!SystemLabels[Index]) {continue;}
		const bool Visible=!Isolate||(!Physical&&StarSystemIds.IsValidIndex(Index)&&StarSystemIds[Index]==SelectedSystemId);
		if (SystemLabels[Index]->IsVisible()!=Visible) {SystemLabels[Index]->SetVisibility(Visible);}
	}
	// Galaxy-scale guides would dominate the focused system at this magnification.
	if (NavigationGrid) { NavigationGrid->SetVisibility(!bWantsDetail&&!Physical); }
	for (USplineMeshComponent* Route : RouteSplineMeshes)
	{
		if (IsValid(Route)) { Route->SetVisibility(!bWantsDetail); }
	}
	if (SystemDetail && bWantsDetail && DetailSystemId != SelectedSystemId)
	{
		SystemDetail->BindCampaign(Campaign);
		SystemDetail->SetActorRotation(GetActorRotation()); SystemDetail->SetActorScale3D(GetActorScale3D());
		SystemDetail->BuildPlanets(SelectedSystemId, FindStarPositionById(SelectedSystemId));
		DetailSystemId = SelectedSystemId;
	}
	if (bWantsDetail && SystemDetail == nullptr)
	{
		const FVector StarPosition = FindStarPositionById(SelectedSystemId);
		SystemDetail = GetWorld()->SpawnActor<APaxSystemDetailActor>(APaxSystemDetailActor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, FActorSpawnParameters());
		if (SystemDetail != nullptr)
		{
			SystemDetail->AttachToActor(this, FAttachmentTransformRules::KeepWorldTransform);
			SystemDetail->SetActorRotation(GetActorRotation()); SystemDetail->SetActorScale3D(GetActorScale3D());
			SystemDetail->BindCampaign(Campaign);
			SystemDetail->BuildPlanets(SelectedSystemId, StarPosition);
			DetailSystemId = SelectedSystemId;
		}
	}
	else if (!bWantsDetail && SystemDetail != nullptr)
	{
		SystemDetail->Destroy();
		SystemDetail = nullptr;
		DetailSystemId = INDEX_NONE;
	}
    if (bWantsDetail&&Expanded&&SystemDetail)
    {
        if (!IsValid(BuildingVisuals))
        {
            BuildingVisuals=GetWorld()->SpawnActor<APaxBuildingVisualsActor>();
            if (BuildingVisuals) {BuildingVisuals->AttachToActor(this,FAttachmentTransformRules::KeepWorldTransform);}
        }
        if (BuildingVisuals) {BuildingVisuals->BindCampaign(Campaign,SystemDetail,SelectedSystemId);}
    }
    else if (BuildingVisuals) {BuildingVisuals->Destroy();BuildingVisuals=nullptr;}
	if (bWantsDetail && Campaign && Campaign->HasActiveGame())
	{
		if (!IsValid(SystemNavigation))
		{
            bNavigationDirty=true;
			SystemNavigation = GetWorld()->SpawnActor<APaxSystemNavigationActor>();
			if (SystemNavigation) { SystemNavigation->AttachToActor(this, FAttachmentTransformRules::KeepWorldTransform); }
		}
        if (SystemNavigation&&(bChangedSystem||bNavigationDirty))
        {
            const auto& Domain=*Campaign->GetCampaign();
            const auto Reachable=Expanded?Domain.GetReachableSystemIds(Campaign->GetPlayerEmpireId(),SelectedSystemId):Domain.GetNeighborSystemIds(SelectedSystemId);
            TArray<int32> Expected;for (int32 Id:Reachable) {Expected.Add(Id);}
            if (bChangedSystem||Expected!=SystemNavigation->GetLinkedSystemIds()) {SystemNavigation->BuildFor(this,Campaign,SelectedSystemId);}
            bNavigationDirty=false;
        }
	}
    else if (SystemNavigation) {SystemNavigation->Destroy();SystemNavigation=nullptr;bNavigationDirty=true;}
}

void APaxGalaxyMapActor::MarkNavigationDirty()
{
    bNavigationDirty=true;
    if (!Campaign || !Campaign->HasActiveGame()) {return;}
    const auto& Domain=*Campaign->GetCampaign();
    const auto& State=Domain.GetState();
    RefreshDiscoveryMarkers();
    if (State.Setup.PhysicalWorldVersion!=1&&ObserverEmpireOverride<0) {return;}
    const int32 Player=GetObserverEmpireId();
    struct FColonyControl { int32 Own=0, Hostile=0, Contact=0; };
    TMap<int32,FColonyControl> Colonies;
    for (const auto& Planet : State.Planets)
    {
        if (Planet.OwnerEmpireId<0 || Planet.bDestroyed) continue;
        if(!Domain.IsSystemDiscovered(Player,Planet.SystemId))continue;
        auto& Control=Colonies.FindOrAdd(Planet.SystemId);
        if (Planet.OwnerEmpireId==Player) ++Control.Own;
        else if (Domain.IsHostile(Player,Planet.OwnerEmpireId)) ++Control.Hostile;
        else ++Control.Contact;
    }
    for (const auto& System:State.Systems)
    {
        const int32 Index=StarSystemIds.IndexOfByKey(System.Id);
        if (!SystemLabels.IsValidIndex(Index) || !IsValid(SystemLabels[Index])) {continue;}
        const bool bKnown=Domain.IsSystemDiscovered(Player,System.Id);
        if(!DisplayedDiscoveredSystems.IsValidIndex(Index)||DisplayedDiscoveredSystems[Index]!=(bKnown?1:0))
        {
            if(DisplayedDiscoveredSystems.Num()!=StarSystemIds.Num())DisplayedDiscoveredSystems.Init(255,StarSystemIds.Num());
            if(DisplayedDiscoveredSystems.IsValidIndex(Index))DisplayedDiscoveredSystems[Index]=bKnown?1:0;
            if(StarBaseScales.IsValidIndex(Index)&&StarsComponent)
            {
                FTransform Transform;
                if(StarsComponent->GetInstanceTransform(Index,Transform,false))
                {
                    const FPaxCampaignState& Current=Domain.GetState();
                    const double MeshRadius=StarsComponent->GetStaticMesh()?StarsComponent->GetStaticMesh()->GetBounds().BoxExtent.GetMax():50.;
                    const double OverviewRadius=Current.Setup.PhysicalWorldVersion==1?540.:Current.Setup.bExpandedCatalog?950.:350.;
                    StarBaseScales[Index]=FVector(OverviewRadius/FMath::Max(1.,MeshRadius))*(bKnown?1.f:.28f);
                    Transform.SetScale3D(StarBaseScales[Index]);
                    StarsComponent->UpdateInstanceTransform(Index,Transform,false,true,true);
                }
            }
        }
        const FString Name=UTF8_TO_TCHAR(System.Name.c_str());
        const FColonyControl Control=bKnown?Colonies.FindRef(System.Id):FColonyControl{};
        using PaxMapPresentation::ERelation;
        ERelation Relation=ERelation::Unclaimed;
        if (Control.Own && Control.Hostile) {Relation=ERelation::Contested;}
        else if (Control.Own) {Relation=ERelation::Own;}
        else if (Control.Hostile) {Relation=ERelation::Hostile;}
        else if (Control.Contact) {Relation=ERelation::Contact;}
        RefreshSystemLabel(Index,Name,bKnown,static_cast<uint8>(Relation),Control.Own,FVector(System.X*MapScale,System.Y*MapScale,0.));
    }
    const bool bSystemFocused=DetailSystemId>0;
    for(int32 Index=0;Index<RouteSplineMeshes.Num()&&Index<RouteSystemEndpoints.Num();++Index)
    {
        const FIntPoint Edge=RouteSystemEndpoints[Index];
        const bool bRouteVisible=!bSystemFocused&&(Domain.IsSystemDiscovered(Player,Edge.X)||Domain.IsSystemDiscovered(Player,Edge.Y));
        if(IsValid(RouteSplineMeshes[Index])&&RouteSplineMeshes[Index]->IsVisible()!=bRouteVisible)RouteSplineMeshes[Index]->SetVisibility(bRouteVisible);
    }
}

int32 APaxGalaxyMapActor::GetFocusedSystemId() const { return IsValid(SystemDetail) && !IsHidden() ? DetailSystemId : 0; }
int32 APaxGalaxyMapActor::GetSystemForStarComponent(const UPrimitiveComponent* Component,int32 InstanceIndex) const
{
    if (IsHidden()||!Component) {return 0;}
    if (IsValid(SystemDetail)&&Component==SystemDetail->GetStellarSurface()
        &&SystemDetail->GetStellarSurface()->IsVisible()&&InstanceIndex==0) {return DetailSystemId;}
    return Component==StarsComponent&&StarsComponent->IsVisible()&&StarsComponent->GetCollisionEnabled()!=ECollisionEnabled::NoCollision
        &&StarSystemIds.IsValidIndex(InstanceIndex)?StarSystemIds[InstanceIndex]:0;
}
int32 APaxGalaxyMapActor::GetLinkedSystemForComponent(const UPrimitiveComponent* Component) const
{ return !IsHidden() && IsValid(SystemNavigation) ? SystemNavigation->GetLinkedSystemForComponent(Component) : 0; }
bool APaxGalaxyMapActor::GetPlanetPosition(int32 PlanetId, FVector& OutWorld) const
{
	OutWorld = FVector::ZeroVector;
	if (!Campaign || !Campaign->HasActiveGame()) { return false; }
	const FPaxCampaignPlanet* Planet = Campaign->GetCampaign()->FindPlanet(PlanetId);
	if (!Planet || Planet->bDestroyed || !StarSystemIds.Contains(Planet->SystemId)) { return false; }
	const double Fraction = FMath::Clamp(Campaign->GetClockRemainder()/FPaxCampaign::TickSeconds, 0., .999999);
    if(IsPhysicalSystemModel()&&ExplicitSystemId==Planet->SystemId)
    {
        const auto Physical=Campaign->GetCampaign()->GetPlanetPresentationPositionAU(PlanetId,Fraction);
        const auto Navigation=Campaign->GetCampaign()->PhysicalAUToNavigation(Planet->SystemId,Physical);
        OutWorld=NavigationToWorld(Planet->SystemId,FVector(Navigation.X,Navigation.Y,Navigation.Z));
    }
    else
    {
        const FPaxCampaignPoint Point = Campaign->GetCampaign()->GetPlanetLocalPosition(PlanetId, Fraction);
        OutWorld = FindStarPositionById(Planet->SystemId) + GetActorTransform().TransformVector(FVector(Point.X, Point.Y, 0.));
    }
	return true;
}
void APaxGalaxyMapActor::SetActorHiddenInGame(bool bNewHidden)
{
	Super::SetActorHiddenInGame(bNewHidden);
	if (bNewHidden) { UpdateSystemDetail(-1, BIG_NUMBER); }
}
void APaxGalaxyMapActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (Campaign) {Campaign->OnCampaignChanged.RemoveAll(this);Campaign->OnCampaignReplaced.RemoveAll(this);}
    if (BuildingVisuals) {BuildingVisuals->Destroy();BuildingVisuals=nullptr;}
	if (SystemDetail) { SystemDetail->Destroy(); SystemDetail = nullptr; }
	if (SystemNavigation) { SystemNavigation->Destroy(); SystemNavigation = nullptr; }
	Super::EndPlay(EndPlayReason);
}

int32 APaxGalaxyMapActor::GetAiBorderFocusMarkerCount() const
{
    return AiBorderMarkers ? AiBorderMarkers->GetInstanceCount() : 0;
}

int32 APaxGalaxyMapActor::GetFrontierFocusMarkerCount() const
{
    return FrontierMarkers ? FrontierMarkers->GetInstanceCount() : 0;
}

int32 APaxGalaxyMapActor::GetFreePortFocusMarkerCount() const
{
    return FreePortMarkers ? FreePortMarkers->GetInstanceCount() : 0;
}

int32 APaxGalaxyMapActor::GetDiscoveryMarkerCount() const
{
    return DiscoveryMarkers ? DiscoveryMarkers->GetInstanceCount() : 0;
}

void APaxGalaxyMapActor::RefreshDiscoveryMarkers()
{
    if (!DiscoveryMarkers) { return; }
    TArray<int32> Systems;
    if (Campaign && Campaign->HasActiveGame())
    {
        const auto& Domain = *Campaign->GetCampaign();
        if (Domain.GetState().Setup.DiscoveryVersion == 1)
        {
            const int32 Player = GetObserverEmpireId();
            for (const auto& Site : Domain.GetVisibleDiscoverySites(Player))
                if (Site.ResolvedByEmpireId < 0) { Systems.AddUnique(Site.SystemId); }
        }
    }
    uint64 Signature = 1469598103934665603ull;
    const auto Mix = [&Signature](uint64 Value) { Signature = (Signature ^ Value) * 1099511628211ull; };
    Mix(Systems.Num());
    for (const int32 Id : Systems) { Mix(static_cast<uint64>(Id)); }
    if (Signature == DiscoveryMarkerSignature) { return; }
    DiscoveryMarkerSignature = Signature;
    DiscoveryMarkerSystems = MoveTemp(Systems);
    DiscoveryMarkers->ClearInstances();
    DiscoveryMarkerBases.Reset();
    if (DiscoveryMarkerSystems.IsEmpty()) { return; }
    if (!DiscoveryMarkerMaterial)
    {
        DiscoveryMarkerMaterial = UPaxMaterialLibrary::CreateRouteInstance(this, FLinearColor(.30f, .95f, .72f), .46f);
    }
    const FTransform MapTransform = GetActorTransform();
    for (const int32 Id : DiscoveryMarkerSystems)
    {
        FVector Local = MapTransform.InverseTransformPosition(FindStarPositionById(Id));
        Local.Z += 360.f;
        FTransform Marker(Local);
        Marker.SetScale3D(FVector(108.f));
        DiscoveryMarkerBases.Add(Marker);
        DiscoveryMarkers->AddInstance(Marker, true);
    }
    DiscoveryMarkers->SetMaterial(0, DiscoveryMarkerMaterial);
}

void APaxGalaxyMapActor::SetFrontierFocus(const TArray<int32>& SystemIds, bool bVisible)
{
    uint64 Signature = 1469598103934665603ull;
    const auto Mix = [&Signature](uint64 Value) { Signature = (Signature ^ Value) * 1099511628211ull; };
    Mix(bVisible ? 1 : 2);
    for (const int32 Id : SystemIds) { Mix(static_cast<uint64>(Id)); }
    if (Signature == FrontierFocusSignature) { return; }
    FrontierFocusSignature = Signature;
    FrontierFocusSystems = bVisible ? SystemIds : TArray<int32>();
    RebuildFrontierFocus();
}

void APaxGalaxyMapActor::RebuildFrontierFocus()
{
    if (!FrontierMarkers) { return; }
    if (FrontierLeg) { FrontierLeg->DestroyComponent(); FrontierLeg = nullptr; }
    FrontierMarkers->ClearInstances();
    FrontierMarkerBases.Reset();
    if (FrontierFocusSystems.IsEmpty()) { return; }
    if (!FrontierFocusMaterial)
    {
        FrontierFocusMaterial = UPaxMaterialLibrary::CreateRouteInstance(this, FLinearColor(.18f, .82f, 1.f), .34f);
    }
    const FTransform MapTransform = GetActorTransform();
    const int32 Last = FrontierFocusSystems.Num() - 1;
    for (int32 Index = 0; Index <= Last; ++Index)
    {
        FVector Local = MapTransform.InverseTransformPosition(FindStarPositionById(FrontierFocusSystems[Index]));
        Local.Z += 300.f;
        FTransform Marker(Local);
        Marker.SetScale3D(FVector(Index == Last ? 118.f : 88.f));
        FrontierMarkerBases.Add(Marker);
        FrontierMarkers->AddInstance(Marker, true);
    }
    FrontierMarkers->SetMaterial(0, FrontierFocusMaterial);
    if (Last < 1) { return; }
    UStaticMesh* CylinderMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    if (!CylinderMesh) { return; }
    const FVector From = MapTransform.InverseTransformPosition(FindStarPositionById(FrontierFocusSystems[0])) + FVector(0., 0., 300.);
    const FVector To = MapTransform.InverseTransformPosition(FindStarPositionById(FrontierFocusSystems[Last])) + FVector(0., 0., 300.);
    FrontierLeg = NewObject<USplineMeshComponent>(this);
    FrontierLeg->SetMobility(EComponentMobility::Movable);
    FrontierLeg->SetupAttachment(MapRoot);
    FrontierLeg->RegisterComponent();
    FrontierLeg->SetStaticMesh(CylinderMesh);
    FrontierLeg->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    FrontierLeg->SetCastShadow(false);
    FrontierLeg->SetForwardAxis(ESplineMeshAxis::Z);
    const FVector Direction = (To - From).GetSafeNormal();
    const float Length = FVector::Dist(From, To);
    FrontierLeg->SetStartAndEnd(From, Direction * Length, To, Direction * Length);
    FrontierLeg->SetStartScale(FVector2D(2.0f));
    FrontierLeg->SetEndScale(FVector2D(2.0f));
    FrontierLeg->SetMaterial(0, FrontierFocusMaterial);
}

void APaxGalaxyMapActor::SetFreePortFocus(const TArray<int32>& SystemIds, bool bVisible)
{
    uint64 Signature = 1469598103934665603ull;
    const auto Mix = [&Signature](uint64 Value) { Signature = (Signature ^ Value) * 1099511628211ull; };
    Mix(bVisible ? 1 : 2);
    for (const int32 Id : SystemIds) { Mix(static_cast<uint64>(Id)); }
    if (Signature == FreePortFocusSignature) { return; }
    FreePortFocusSignature = Signature;
    FreePortFocusSystems = bVisible ? SystemIds : TArray<int32>();
    RebuildFreePortFocus();
}

void APaxGalaxyMapActor::RebuildFreePortFocus()
{
    if (!FreePortMarkers) { return; }
    if (FreePortLeg) { FreePortLeg->DestroyComponent(); FreePortLeg = nullptr; }
    FreePortMarkers->ClearInstances();
    FreePortMarkerBases.Reset();
    if (FreePortFocusSystems.IsEmpty()) { return; }
    if (!FreePortFocusMaterial)
    {
        FreePortFocusMaterial = UPaxMaterialLibrary::CreateRouteInstance(this, FLinearColor(.98f, .70f, .20f), .42f);
    }
    const FTransform MapTransform = GetActorTransform();
    const int32 Last = FreePortFocusSystems.Num() - 1;
    for (int32 Index = 0; Index <= Last; ++Index)
    {
        FVector Local = MapTransform.InverseTransformPosition(FindStarPositionById(FreePortFocusSystems[Index]));
        Local.Z += 300.f;
        FTransform Marker(Local);
        Marker.SetScale3D(FVector(Index == Last ? 124.f : 92.f));
        FreePortMarkerBases.Add(Marker);
        FreePortMarkers->AddInstance(Marker, true);
    }
    FreePortMarkers->SetMaterial(0, FreePortFocusMaterial);
    if (Last < 1) { return; }
    UStaticMesh* CylinderMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    if (!CylinderMesh) { return; }
    const FVector From = MapTransform.InverseTransformPosition(FindStarPositionById(FreePortFocusSystems[0])) + FVector(0., 0., 300.);
    const FVector To = MapTransform.InverseTransformPosition(FindStarPositionById(FreePortFocusSystems[Last])) + FVector(0., 0., 300.);
    FreePortLeg = NewObject<USplineMeshComponent>(this);
    FreePortLeg->SetMobility(EComponentMobility::Movable);
    FreePortLeg->SetupAttachment(MapRoot);
    FreePortLeg->RegisterComponent();
    FreePortLeg->SetStaticMesh(CylinderMesh);
    FreePortLeg->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    FreePortLeg->SetCastShadow(false);
    FreePortLeg->SetForwardAxis(ESplineMeshAxis::Z);
    const FVector Direction = (To - From).GetSafeNormal();
    const float Length = FVector::Dist(From, To);
    FreePortLeg->SetStartAndEnd(From, Direction * Length, To, Direction * Length);
    FreePortLeg->SetStartScale(FVector2D(2.2f));
    FreePortLeg->SetEndScale(FVector2D(2.2f));
    FreePortLeg->SetMaterial(0, FreePortFocusMaterial);
}

void APaxGalaxyMapActor::SetAiBorderFocus(const TArray<int32>& SystemIds, bool bVisible)
{
    uint64 Signature = 1469598103934665603ull;
    const auto Mix = [&Signature](uint64 Value) { Signature = (Signature ^ Value) * 1099511628211ull; };
    Mix(bVisible ? 1 : 2);
    for (const int32 Id : SystemIds) { Mix(static_cast<uint64>(Id)); }
    if (Signature == AiBorderFocusSignature) { return; }
    AiBorderFocusSignature = Signature;
    AiBorderFocusSystems = bVisible ? SystemIds : TArray<int32>();
    RebuildAiBorderFocus();
}

void APaxGalaxyMapActor::RebuildAiBorderFocus()
{
    if (!AiBorderMarkers) { return; }
    if (AiBorderLeg) { AiBorderLeg->DestroyComponent(); AiBorderLeg = nullptr; }
    AiBorderMarkers->ClearInstances();
    AiBorderMarkerBases.Reset();
    if (AiBorderFocusSystems.IsEmpty()) { return; }
    if (!AiBorderMaterial)
    {
        AiBorderMaterial = UPaxMaterialLibrary::CreateRouteInstance(this, FLinearColor(1.0f, .26f, .16f), .34f);
    }
    const FTransform MapTransform = GetActorTransform();
    const int32 Last = AiBorderFocusSystems.Num() - 1;
    for (int32 Index = 0; Index <= Last; ++Index)
    {
        FVector Local = MapTransform.InverseTransformPosition(FindStarPositionById(AiBorderFocusSystems[Index]));
        Local.Z += 300.f;
        FTransform Marker(Local);
        Marker.SetScale3D(FVector(Index == Last ? 130.f : 92.f));
        AiBorderMarkerBases.Add(Marker);
        AiBorderMarkers->AddInstance(Marker, true);
    }
    AiBorderMarkers->SetMaterial(0, AiBorderMaterial);
    if (Last < 1) { return; }
    UStaticMesh* CylinderMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    if (!CylinderMesh) { return; }
    const FVector From = MapTransform.InverseTransformPosition(FindStarPositionById(AiBorderFocusSystems[0])) + FVector(0., 0., 300.);
    const FVector To = MapTransform.InverseTransformPosition(FindStarPositionById(AiBorderFocusSystems[Last])) + FVector(0., 0., 300.);
    AiBorderLeg = NewObject<USplineMeshComponent>(this);
    AiBorderLeg->SetMobility(EComponentMobility::Movable);
    AiBorderLeg->SetupAttachment(MapRoot);
    AiBorderLeg->RegisterComponent();
    AiBorderLeg->SetStaticMesh(CylinderMesh);
    AiBorderLeg->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    AiBorderLeg->SetCastShadow(false);
    AiBorderLeg->SetForwardAxis(ESplineMeshAxis::Z);
    const FVector Direction = (To - From).GetSafeNormal();
    const float Length = FVector::Dist(From, To);
    AiBorderLeg->SetStartAndEnd(From, Direction * Length, To, Direction * Length);
    AiBorderLeg->SetStartScale(FVector2D(2.0f));
    AiBorderLeg->SetEndScale(FVector2D(2.0f));
    AiBorderLeg->SetMaterial(0, AiBorderMaterial);
}

int32 APaxGalaxyMapActor::GetRouteMarkerCount() const
{
    return RouteMarkers ? RouteMarkers->GetInstanceCount() : 0;
}

void APaxGalaxyMapActor::SetRoutePlan(const TArray<int32>& WaypointSystemIds, int32 OriginSystemId, int32 NextWaypointIndex, bool bPlanning)
{
    uint64 Signature = 1469598103934665603ull;
    const auto Mix = [&Signature](uint64 Value) { Signature = (Signature ^ Value) * 1099511628211ull; };
    Mix(static_cast<uint64>(OriginSystemId));
    Mix(static_cast<uint64>(NextWaypointIndex));
    Mix(static_cast<uint64>(bPlanning ? 1 : 2));
    for (const int32 Id : WaypointSystemIds) { Mix(static_cast<uint64>(Id)); }
    if (Signature == RoutePlanSignature) { return; }
    RoutePlanSignature = Signature;
    RoutePlanWaypoints = WaypointSystemIds;
    RoutePlanOrigin = OriginSystemId;
    RoutePlanNextWaypoint = NextWaypointIndex;
    bRoutePlanPreview = bPlanning;
    RebuildRoutePlanVisuals();
}

void APaxGalaxyMapActor::RebuildRoutePlanVisuals()
{
    if (!RouteMarkers) { return; }
    for (USplineMeshComponent* SplineMesh : RoutePlanLegMeshes)
    {
        if (SplineMesh) { SplineMesh->DestroyComponent(); }
    }
    RoutePlanLegMeshes.Reset();
    RouteMarkers->ClearInstances();
    RouteMarkerBases.Reset();
    if (RoutePlanWaypoints.IsEmpty()) { return; }

    if (!RoutePlanMaterial)
    {
        RoutePlanMaterial = UPaxMaterialLibrary::CreateRouteInstance(this, FLinearColor(1.15f, .66f, .18f), .22f);
    }
    const FTransform MapTransform = GetActorTransform();
    for (int32 Index = 0; Index < RoutePlanWaypoints.Num(); ++Index)
    {
        const FVector World = FindStarPositionById(RoutePlanWaypoints[Index]);
        FVector Local = MapTransform.InverseTransformPosition(World);
        Local.Z += 260.f;
        FTransform Marker(Local);
        const bool bNext = bRoutePlanPreview ? Index == RoutePlanWaypoints.Num() - 1 : Index == RoutePlanNextWaypoint;
        Marker.SetScale3D(FVector(bNext ? 78.f : 52.f));
        RouteMarkerBases.Add(Marker);
        RouteMarkers->AddInstance(Marker, true);
    }
    RouteMarkers->SetMaterial(0, RoutePlanMaterial);

    UStaticMesh* CylinderMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    if (!CylinderMesh) { return; }
    int32 Previous = RoutePlanOrigin;
    for (const int32 SystemId : RoutePlanWaypoints)
    {
        if (Previous > 0 && Previous != SystemId)
        {
            const FVector From = MapTransform.InverseTransformPosition(FindStarPositionById(Previous)) + FVector(0., 0., 260.);
            const FVector To = MapTransform.InverseTransformPosition(FindStarPositionById(SystemId)) + FVector(0., 0., 260.);
            USplineMeshComponent* SplineMesh = NewObject<USplineMeshComponent>(this);
            SplineMesh->SetMobility(EComponentMobility::Movable);
            SplineMesh->SetupAttachment(MapRoot);
            SplineMesh->RegisterComponent();
            SplineMesh->SetStaticMesh(CylinderMesh);
            SplineMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            SplineMesh->SetCastShadow(false);
            SplineMesh->SetForwardAxis(ESplineMeshAxis::Z);
            const FVector Direction = (To - From).GetSafeNormal();
            const float Length = FVector::Dist(From, To);
            SplineMesh->SetStartAndEnd(From, Direction * Length, To, Direction * Length);
            SplineMesh->SetStartScale(FVector2D(1.15f));
            SplineMesh->SetEndScale(FVector2D(1.15f));
            SplineMesh->SetMaterial(0, RoutePlanMaterial);
            RoutePlanLegMeshes.Add(SplineMesh);
        }
        Previous = SystemId;
    }
}

void APaxGalaxyMapActor::SetJumpPreviewTargets(const TArray<int32>& ReachableSystemIds, int32 HoveredSystemId)
{
    if (JumpPreviewHovered == HoveredSystemId && JumpPreviewReachable == ReachableSystemIds) { return; }
    const int32 PreviousHovered = JumpPreviewHovered;
    JumpPreviewHovered = HoveredSystemId;
    JumpPreviewReachable = ReachableSystemIds;
    ApplyJumpPreviewScales();
    if (PreviousHovered == HoveredSystemId) { return; }
    // Unknown systems stay a quiet "?" mark until the pointer singles one out.
    for (const int32 SystemId : {PreviousHovered, JumpPreviewHovered})
    {
        if (SystemId <= 0) { continue; }
        const int32 Index = StarSystemIds.IndexOfByKey(SystemId);
        if (Index == INDEX_NONE || !DisplayedDiscoveredSystems.IsValidIndex(Index) || DisplayedDiscoveredSystems[Index] != 0) { continue; }
        const FVector Local = StarPositions.IsValidIndex(Index) ? MapRoot->GetComponentTransform().InverseTransformPosition(StarPositions[Index]) : FVector::ZeroVector;
        RefreshSystemLabel(Index, FString(), false, static_cast<uint8>(PaxMapPresentation::ERelation::Unclaimed), 0, Local);
    }
}

float APaxGalaxyMapActor::GetJumpPreviewStarScale(int32 SystemId) const
{
    if (SystemId == JumpPreviewHovered) { return 2.f; }
    return JumpPreviewReachable.Contains(SystemId) ? 1.35f : 1.f;
}

void APaxGalaxyMapActor::ApplyJumpPreviewScales()
{
    if (!StarsComponent) { return; }
    for (int32 Index = 0; Index < StarSystemIds.Num(); ++Index)
    {
        if (!StarBaseScales.IsValidIndex(Index)) { continue; }
        FTransform Transform;
        if (!StarsComponent->GetInstanceTransform(Index, Transform, false)) { continue; }
        Transform.SetScale3D(StarBaseScales[Index] * GetJumpPreviewStarScale(StarSystemIds[Index]));
        StarsComponent->UpdateInstanceTransform(Index, Transform, false, true, true);
    }
}

void APaxGalaxyMapActor::UpdateGalaxyCaptionPlacement()
{
    const auto* PC=Cast<APaxGalaxyPlayerController>(GetWorld()->GetFirstPlayerController());
    const auto* Shell=PC?PC->GetAppShell():nullptr;
    const auto RestoreAnchors=[&]()
    {
        if(bCaptionLayoutValid||!CaptionPixelOffsets.IsEmpty())
        {
            for(int32 Index=0;Index<SystemLabels.Num();++Index)
            {
                if(IsValid(SystemLabels[Index])&&SystemLabelAnchors.IsValidIndex(Index))
                {SystemLabels[Index]->SetRelativeLocation(SystemLabelAnchors[Index]);}
            }
        }
        CaptionPixelOffsets.Reset();CaptionSuppressed.Reset();CaptionScreenBounds.Reset();bCaptionLayoutValid=false;
    };
    if(!Shell||Shell->GetScreen()!=EPaxAppScreen::Galaxy||Shell->IsFrontEndPresentationActive()||IsHidden()||bStarsIsolated)
    {RestoreAnchors();return;}
    const ULocalPlayer* LocalPlayer=PC->GetLocalPlayer();
    const UGameViewportClient* ViewportClient=LocalPlayer?LocalPlayer->ViewportClient:nullptr;
    FSceneViewProjectionData ProjectionData;
    if(!ViewportClient||!ViewportClient->Viewport||!LocalPlayer->GetProjectionData(ViewportClient->Viewport,ProjectionData))
    {RestoreAnchors();return;}
    FVector2D ViewportPixels;ViewportClient->GetViewportSize(ViewportPixels);
    const FGeometry ViewportGeometry=UWidgetLayoutLibrary::GetViewportWidgetGeometry(Shell);
    const FVector2D ViewportUnits=ViewportGeometry.GetLocalSize();
    if(ViewportPixels.X<=0.||ViewportPixels.Y<=0.||ViewportUnits.X<=0.||ViewportUnits.Y<=0.)
    {RestoreAnchors();return;}
    const FIntRect ViewRect=ProjectionData.GetConstrainedViewRect();
    if(ViewRect.Width()<=0||ViewRect.Height()<=0) {RestoreAnchors();return;}
    const auto AbsoluteToPixel=[&](const FVector2D& Absolute)
    {return ViewportGeometry.AbsoluteToLocal(Absolute)*ViewportPixels/ViewportUnits;};
    TArray<FBox2D> AbsoluteBounds,Obstacles;Shell->CollectMapHudBounds(AbsoluteBounds);
    if(FSlateApplication::IsInitialized())
    {
        // Open tooltips are separate Slate windows; keep captions clear of them too.
        for(const TSharedRef<SWindow>& Window:FSlateApplication::Get().GetTopLevelWindows())
        {
            if(!Window->IsVisible()||Window->GetType()!=EWindowType::ToolTip) {continue;}
            const FSlateRect Client=Window->GetClientRectInScreen();
            if(Client.Right-Client.Left>1.f&&Client.Bottom-Client.Top>1.f)
            {AbsoluteBounds.Add(FBox2D(FVector2D(Client.Left,Client.Top),FVector2D(Client.Right,Client.Bottom)));}
        }
    }
    AbsoluteBounds.Append(CaptionObstacleOverride);
    for(const FBox2D& Bounds:AbsoluteBounds)
    {
        FBox2D Pixels(ForceInit);
        for(const FVector2D Corner:{Bounds.Min,FVector2D(Bounds.Max.X,Bounds.Min.Y),Bounds.Max,FVector2D(Bounds.Min.X,Bounds.Max.Y)})
        {Pixels+=AbsoluteToPixel(Corner);}
        if(Pixels.bIsValid) {Obstacles.Add(Pixels);}
    }
    uint32 NewMetrics=GetTypeHash(SystemLabels.Num());
    for(int32 Index=0;Index<SystemLabels.Num();++Index)
    {
        const auto* Label=SystemLabels[Index].Get();if(!IsValid(Label)) {continue;}
        NewMetrics=HashCombine(NewMetrics,GetTypeHash(Label->Text.ToString()));
        NewMetrics=HashCombine(NewMetrics,GetTypeHash(Label->WorldSize));
        NewMetrics=HashCombine(NewMetrics,GetTypeHash(Label->Font.Get()));
        if(SystemLabelAnchors.IsValidIndex(Index)) {NewMetrics=HashCombine(NewMetrics,GetTypeHash(SystemLabelAnchors[Index]));}
    }
    NewMetrics=HashCombine(NewMetrics,GetTypeHash(Selection?Selection->GetSelectedSystemId():0));
    NewMetrics=HashCombine(NewMetrics,GetTypeHash(JumpPreviewHovered));
    bool bSameBounds=CaptionHudBounds.Num()==Obstacles.Num();
    for(int32 Index=0;bSameBounds&&Index<Obstacles.Num();++Index)
    {bSameBounds=CaptionHudBounds[Index].Min.Equals(Obstacles[Index].Min,.01)&&CaptionHudBounds[Index].Max.Equals(Obstacles[Index].Max,.01);}
    const FTransform MapTransform=MapRoot->GetComponentTransform();
    if(bCaptionLayoutValid&&bSameBounds&&CaptionMetrics==NewMetrics&&CaptionViewRect==ViewRect
        &&CaptionViewOrigin.Equals(ProjectionData.ViewOrigin,.001)&&CaptionViewRotation.Equals(ProjectionData.ViewRotationMatrix,1.e-6)
        &&CaptionProjection.Equals(ProjectionData.ProjectionMatrix,1.e-6)&&CaptionMapTransform.Equals(MapTransform,.001))
    {
        // UpdateSystemDetail restores its base visibility each frame. Keep a
        // cached obstruction decision without reprojecting any glyph bounds.
        for(int32 Index=0;Index<SystemLabels.Num();++Index)
        {if(IsValid(SystemLabels[Index])&&CaptionSuppressed.IsValidIndex(Index)&&CaptionSuppressed[Index]) {SystemLabels[Index]->SetVisibility(false);}}
        return;
    }
    if(CaptionViewRect!=ViewRect) {CaptionPixelOffsets.Reset();}
    CaptionPixelOffsets.SetNumZeroed(SystemLabels.Num());CaptionSuppressed.Init(1,SystemLabels.Num());CaptionScreenBounds.Init(FBox2D(ForceInit), SystemLabels.Num());
    const FMatrix ViewProjection=ProjectionData.ComputeViewProjectionMatrix();
    const FMatrix InverseViewRotation=ProjectionData.ViewRotationMatrix.InverseFast();
    const auto ProjectBounds=[&](const UTextRenderComponent* Label,const FVector& Baseline,FBox2D& Out)
    {
        FTransform RenderTransform(Label->GetRenderMatrix());RenderTransform.AddToTranslation(Baseline-Label->GetComponentLocation());
        const FBox WorldBounds=Label->CalcBounds(RenderTransform).GetBox();Out=FBox2D(ForceInit);
        for(int32 Corner=0;Corner<8;++Corner)
        {
            const FVector World((Corner&1)?WorldBounds.Max.X:WorldBounds.Min.X,(Corner&2)?WorldBounds.Max.Y:WorldBounds.Min.Y,(Corner&4)?WorldBounds.Max.Z:WorldBounds.Min.Z);
            FVector2D Pixel;if(!FSceneView::ProjectWorldToScreen(World,ViewRect,ViewProjection,Pixel)) {return false;}
            PC->PostProcessWorldToScreen(World,Pixel,false);
            if(!FMath::IsFinite(Pixel.X)||!FMath::IsFinite(Pixel.Y)) {return false;}
            Out+=Pixel;
        }
        return Out.bIsValid;
    };
    const FBox2D VisibleViewport(FVector2D(ViewRect.Min),FVector2D(ViewRect.Max));
    struct FLabelSlot { int32 Index; int32 Priority; FBox2D Original; };
    TArray<FLabelSlot,TInlineAllocator<32>> Slots;
    TArray<uint8,TInlineAllocator<32>> Slotted;
    Slotted.SetNumZeroed(SystemLabels.Num());
    for(int32 Index=0;Index<SystemLabels.Num();++Index)
    {
        auto* Label=SystemLabels[Index].Get();if(!IsValid(Label)||!SystemLabelAnchors.IsValidIndex(Index)) {continue;}
        const FVector Baseline=MapTransform.TransformPosition(SystemLabelAnchors[Index]);
        FBox2D Original;if(!ProjectBounds(Label,Baseline,Original)||!Original.Intersect(VisibleViewport)) {continue;}
        int32 Priority=SystemLabelRelations.IsValidIndex(Index)?SystemLabelRelations[Index]:1;
        if(StarSystemIds.IsValidIndex(Index))
        {
            if(JumpPreviewHovered==StarSystemIds[Index]) {Priority+=8;}
            if(Selection&&Selection->GetSelectedSystemId()==StarSystemIds[Index]) {Priority+=4;}
        }
        Slotted[Index]=1;Slots.Add({Index,Priority,Original});
    }
    // Own, selected and hovered captions claim their authored anchor first;
    // unknown marks then arrange themselves around them and the HUD.
    Slots.Sort([](const FLabelSlot& A,const FLabelSlot& B)
    {return A.Priority!=B.Priority?A.Priority>B.Priority:A.Index<B.Index;});
    TArray<FBox2D,TInlineAllocator<32>> Placed;
    const auto IsFree=[&](const FBox2D& Bounds)
    {
        return Bounds.Min.X>=ViewRect.Min.X+4.&&Bounds.Min.Y>=ViewRect.Min.Y+4.
            &&Bounds.Max.X<=ViewRect.Max.X-4.&&Bounds.Max.Y<=ViewRect.Max.Y-4.
            &&!Obstacles.ContainsByPredicate([&](const FBox2D& Obstacle){return Bounds.Intersect(Obstacle.ExpandBy(4.));})
            &&!Placed.ContainsByPredicate([&](const FBox2D& Other){return Bounds.Intersect(Other.ExpandBy(4.));});
    };
    const float RingRadii[]={6.f,12.f,18.f,24.f,30.f,36.f,44.f,52.f,60.f};
    const double RingAngles[]={0.,180.,-32.,32.,212.,148.,-64.,64.,244.,116.,-90.,90.};
    for(const FLabelSlot& Slot:Slots)
    {
        const int32 Index=Slot.Index;
        auto* Label=SystemLabels[Index].Get();
        const FVector Baseline=MapTransform.TransformPosition(SystemLabelAnchors[Index]);
        const uint8 Relation=SystemLabelRelations.IsValidIndex(Index)?SystemLabelRelations[Index]:1;
        const bool bHovered=StarSystemIds.IsValidIndex(Index)&&JumpPreviewHovered==StarSystemIds[Index];
        // A quiet "?" stays glued to its star; full captions may step aside further.
        const float MaxRadius=(Relation==0&&!bHovered)?24.f:60.f;
        FVector2D Offset=FVector2D::ZeroVector;
        bool bVisible=IsFree(Slot.Original);
        if(!bVisible)
        {
            TArray<FVector2D,TInlineAllocator<128>> Candidates;
            const FVector2D Previous=CaptionPixelOffsets.IsValidIndex(Index)?CaptionPixelOffsets[Index]:FVector2D::ZeroVector;
            if(!Previous.IsNearlyZero()&&Previous.SizeSquared()<=FMath::Square(MaxRadius)&&IsFree(Slot.Original.ShiftBy(Previous)))
            {Candidates.Add(Previous);}
            else
            {
                for(const float Radius:RingRadii)
                {
                    if(Radius>MaxRadius+.5f) {break;}
                    for(const double Degrees:RingAngles)
                    {
                        const double Radians=FMath::DegreesToRadians(Degrees);
                        Candidates.Add(FVector2D(FMath::RoundToDouble(FMath::Cos(Radians)*Radius),FMath::RoundToDouble(FMath::Sin(Radians)*Radius)));
                    }
                }
            }
            for(const FVector2D& Candidate:Candidates)
            {
                if(!IsFree(Slot.Original.ShiftBy(Candidate))) {continue;}
                Offset=Candidate;bVisible=true;break;
            }
        }
        FVector Position=Baseline;
        if(bVisible&&!Offset.IsNearlyZero())
        {
            const FVector View=ProjectionData.ViewRotationMatrix.TransformVector(Baseline-ProjectionData.ViewOrigin);
            const double Depth=ProjectionData.IsPerspectiveProjection()?View.Z:1.;
            const double LensX=ProjectionData.ProjectionMatrix.M[0][0],LensY=ProjectionData.ProjectionMatrix.M[1][1];
            if(Depth<=0.||FMath::IsNearlyZero(LensX)||FMath::IsNearlyZero(LensY)) {bVisible=false;Offset=FVector2D::ZeroVector;}
            else {Position+=InverseViewRotation.TransformVector(FVector(2.*Offset.X*Depth/(ViewRect.Width()*LensX),-2.*Offset.Y*Depth/(ViewRect.Height()*LensY),0.));}
        }
        if(!Label->GetComponentLocation().Equals(Position,.001)) {Label->SetWorldLocation(Position);}
        FBox2D FinalBounds(ForceInit);
        if(bVisible&&ProjectBounds(Label,Position,FinalBounds)&&FinalBounds.Intersect(VisibleViewport))
        {
            Placed.Add(FinalBounds);CaptionScreenBounds[Index]=FinalBounds.ExpandBy(4.);
        }
        else
        {
            bVisible=false;Offset=FVector2D::ZeroVector;
            if(!Label->GetComponentLocation().Equals(Baseline,.001)) {Label->SetWorldLocation(Baseline);}
        }
        if(Label->IsVisible()!=bVisible) {Label->SetVisibility(bVisible);}
        CaptionPixelOffsets[Index]=Offset;CaptionSuppressed[Index]=bVisible?0:1;
    }
    for(int32 Index=0;Index<SystemLabels.Num();++Index)
    {
        auto* Label=SystemLabels[Index].Get();if(!IsValid(Label)||Slotted.IsValidIndex(Index)&&Slotted[Index]) {continue;}
        if(SystemLabelAnchors.IsValidIndex(Index))
        {
            const FVector Baseline=MapTransform.TransformPosition(SystemLabelAnchors[Index]);
            if(!Label->GetComponentLocation().Equals(Baseline,.001)) {Label->SetWorldLocation(Baseline);}
        }
        if(Label->IsVisible()) {Label->SetVisibility(false);}
    }
    CaptionViewOrigin=ProjectionData.ViewOrigin;CaptionViewRotation=ProjectionData.ViewRotationMatrix;
    CaptionProjection=ProjectionData.ProjectionMatrix;CaptionViewRect=ViewRect;CaptionMapTransform=MapTransform;
    CaptionMetrics=NewMetrics;CaptionHudBounds=MoveTemp(Obstacles);bCaptionLayoutValid=true;
}

void APaxGalaxyMapActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
    if (RouteMarkers && PaxUiMotion::MotionEnabled() && !IsHidden())
    {
        const int32 PulseIndex = bRoutePlanPreview ? RoutePlanWaypoints.Num() - 1 : RoutePlanNextWaypoint;
        if (RouteMarkerBases.IsValidIndex(PulseIndex))
        {
            FTransform Transform = RouteMarkerBases[PulseIndex];
            Transform.SetScale3D(Transform.GetScale3D() * (1.f + .16f * FMath::Sin(static_cast<float>(GetWorld()->GetRealTimeSeconds()) * 4.5f)));
            RouteMarkers->UpdateInstanceTransform(PulseIndex, Transform, false, true, true);
        }
    }
    if (AiBorderMarkers && PaxUiMotion::MotionEnabled() && !IsHidden() && AiBorderMarkerBases.Num() > 1)
    {
        FTransform Transform = AiBorderMarkerBases.Last();
        Transform.SetScale3D(Transform.GetScale3D() * (1.f + .2f * FMath::Sin(static_cast<float>(GetWorld()->GetRealTimeSeconds()) * 4.2f)));
        AiBorderMarkers->UpdateInstanceTransform(AiBorderMarkerBases.Num() - 1, Transform, false, true, true);
    }
    if (FrontierMarkers && PaxUiMotion::MotionEnabled() && !IsHidden() && FrontierMarkerBases.Num() > 1)
    {
        FTransform Transform = FrontierMarkerBases.Last();
        Transform.SetScale3D(Transform.GetScale3D() * (1.f + .18f * FMath::Sin(static_cast<float>(GetWorld()->GetRealTimeSeconds()) * 4.7f)));
        FrontierMarkers->UpdateInstanceTransform(FrontierMarkerBases.Num() - 1, Transform, false, true, true);
    }
    if (FreePortMarkers && PaxUiMotion::MotionEnabled() && !IsHidden() && FreePortMarkerBases.Num() > 1)
    {
        FTransform Transform = FreePortMarkerBases.Last();
        Transform.SetScale3D(Transform.GetScale3D() * (1.f + .22f * FMath::Sin(static_cast<float>(GetWorld()->GetRealTimeSeconds()) * 5.2f)));
        FreePortMarkers->UpdateInstanceTransform(FreePortMarkerBases.Num() - 1, Transform, false, true, true);
    }
    if (DiscoveryMarkers && PaxUiMotion::MotionEnabled() && !IsHidden())
    {
        for (int32 Index = 0; Index < DiscoveryMarkerBases.Num(); ++Index)
        {
            FTransform Transform = DiscoveryMarkerBases[Index];
            Transform.SetScale3D(Transform.GetScale3D() * (1.f + .14f * FMath::Sin(static_cast<float>(GetWorld()->GetRealTimeSeconds()) * 4.8f + Index)));
            DiscoveryMarkers->UpdateInstanceTransform(Index, Transform, false, true, true);
        }
    }
    if (JumpPreviewHovered && StarsComponent && PaxUiMotion::MotionEnabled() && !IsHidden())
    {
        // A slow breathing scale keeps the target readable without adding paint geometry.
        const int32 Index = StarSystemIds.IndexOfByKey(JumpPreviewHovered);
        FTransform Transform;
        if (StarBaseScales.IsValidIndex(Index) && StarsComponent->GetInstanceTransform(Index, Transform, false))
        {
            const float Pulse = 1.9f + .15f * FMath::Sin(static_cast<float>(GetWorld()->GetRealTimeSeconds()) * 5.f);
            Transform.SetScale3D(StarBaseScales[Index] * Pulse);
            StarsComponent->UpdateInstanceTransform(Index, Transform, false, true, true);
        }
    }
    if (Campaign && Campaign->HasActiveGame() && Campaign->GetCampaign()->GetState().Setup.bExpandedCatalog && StarMID)
    {
        const double Seconds=Campaign->GetCampaign()->GetState().Tick*FPaxCampaign::TickSeconds+Campaign->GetClockRemainder();
        StarMID->SetScalarParameterValue(TEXT("SimTime"),float(Seconds));
    }
	const AActor* CameraActor = OrbitCamera != nullptr ? OrbitCamera->GetOwner() : nullptr;
	const UCameraComponent* Camera = CameraActor ? CameraActor->FindComponentByClass<UCameraComponent>() : nullptr;
	const UCameraComponent* LabelCamera = Camera;
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		if (const AActor* ViewTarget = PC->GetViewTarget())
		{
			if (const UCameraComponent* ActiveCamera = ViewTarget->FindComponentByClass<UCameraComponent>()) { LabelCamera = ActiveCamera; }
		}
	}
	if (LabelCamera != nullptr)
	{
		// TextRender faces local +X; its glyph baseline runs along local -Y.
		const FQuat Facing = FRotationMatrix::MakeFromXZ(-LabelCamera->GetForwardVector(), LabelCamera->GetUpVector()).ToQuat();
		float ViewWidth = 1920.0f; // Reference size for editor worlds without a game viewport.
		if (const UGameViewportClient* ViewportClient = GetWorld()->GetGameViewport())
		{
			if (ViewportClient->Viewport != nullptr && ViewportClient->Viewport->GetSizeXY().X > 0)
			{
				ViewWidth = static_cast<float>(ViewportClient->Viewport->GetSizeXY().X);
			}
		}
		const double FrustumWidthPerDepth = 2.0 * FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(LabelCamera->FieldOfView, 5.0f, 170.0f) * 0.5f));
		for (int32 Index = 0; Index < SystemLabels.Num(); ++Index)
		{
			UTextRenderComponent* Label = SystemLabels[Index].Get();
			if (!IsValid(Label)) { continue; }
			if (!Label->GetComponentQuat().Equals(Facing, 0.0001)) { Label->SetWorldRotation(Facing); }
			const double Depth = FVector::DotProduct(Label->GetComponentLocation() - LabelCamera->GetComponentLocation(), LabelCamera->GetForwardVector());
			if (Depth <= 0.0) { continue; }
			// "?" stays a small mark; hovered fog and known captions keep their reading size.
			const FString Caption = Label->Text.ToString();
			const double Pixels = Caption == TEXT("?") ? 12.0 : Caption == TEXT("UNERFORSCHT") ? 13.0 : 17.0;
			const float WorldSize = static_cast<float>(FMath::Clamp(Pixels * FrustumWidthPerDepth * Depth / ViewWidth, 32.0, 3200.0));
			// Avoid rebuilding glyph geometry for subpixel camera motion.
			if (FMath::Abs(Label->WorldSize - WorldSize) > FMath::Max(0.5f, WorldSize * 0.01f)) { Label->SetWorldSize(WorldSize); }
		}
	}
	if (Selection != nullptr && OrbitCamera != nullptr && Selection->GetSelectedSystemId() >= 0)
	{
		const FVector StarPosition = FindStarPositionById(Selection->GetSelectedSystemId());
		const float CameraDistance = Camera ? FVector::Dist(Camera->GetComponentLocation(), StarPosition) : BIG_NUMBER;
		UpdateSystemDetail(Selection->GetSelectedSystemId(), CameraDistance);
	}
	else
	{
		UpdateSystemDetail(-1, 0.0f);
	}
    UpdateGalaxyCaptionPlacement();
}
