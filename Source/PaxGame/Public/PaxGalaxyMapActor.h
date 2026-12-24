#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PaxSystemProjection.h"

#include "PaxGalaxyMapActor.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USceneComponent;
class USplineMeshComponent;
class UPaxOrbitCameraComponent;
class UPaxSelectionComponent;
class APaxSystemDetailActor;
class UPaxCampaignSubsystem;
class APaxSystemNavigationActor;
class UPrimitiveComponent;
class APaxBuildingVisualsActor;

/**
 * Galaxiekarte: Stern-Instanzen aus den PaxSim-Positionen (Task 2, M3).
 * Skala: 1 normalisierte Sim-Einheit = 50000 UE-cm (50 m).
 */
UCLASS()
class PAXGAME_API APaxGalaxyMapActor : public AActor
{
	GENERATED_BODY()

public:
	APaxGalaxyMapActor();

	/**
	 * Baut (idempotent) die Sterne aus FGalaxyGenerator::Generate(Seed, SystemCount)
	 * als Instanzen auf dem Stern-Mesh (Skalierung 0.5, Radius ~50 cm).
	 */
	void BuildGalaxy(int32 Seed, int32 SystemCount);
	/** Projects authoritative campaign names, positions and planet data into this view. */
	void BindCampaign(UPaxCampaignSubsystem* InCampaign);
	/** Development spectator lens. It changes only the rendered fog-of-war perspective. */
	void SetObserverEmpireId(int32 EmpireId);
	int32 GetObserverEmpireId() const;
	/** Test seam: extra absolute-space obstacle rectangles, equivalent to an open tooltip window. */
	void SetCaptionObstacleOverrideForTesting(const TArray<FBox2D>& InAbsoluteBounds);
	int32 GetFocusedSystemId() const;
    void EnterSystemView(int32 SystemId);
    void LeaveSystemView();
    void SetSystemViewMode(EPaxSystemViewMode Mode);
    EPaxSystemViewMode GetSystemViewMode() const {return SystemViewMode;}
    bool IsPhysicalSystemModel() const;
    uint64 GetProjectionRevision() const {return ProjectionRevision;}
    double GetSystemViewRadius() const;
    double GetSystemStarRadius() const;
    double GetWorldUnitsPerAU() const;
    double GetPlanetDisplayRadius(int32 PlanetId) const;
    double GetSystemCameraDistance() const;
    FPaxSystemProjection GetSystemProjection(int32 SystemId) const;
    FVector NavigationToWorld(int32 SystemId,const FVector& Navigation) const;
    /** Render-space position expressed in navigation units, using the display orbit for a planet-bound ship. */
    FVector GetShipNavigationPosition(int32 ShipId,double TickFraction) const;
    /** View-only layout; tactical orbit symbols never rewrite navigation data. */
    FVector GetShipDisplayPosition(int32 ShipId,double TickFraction) const;
    FVector GetSchematicPlanetOrbitPosition(int32 PlanetId,const FVector& MapLocalDirection) const;
    bool ShouldShowSystemGuides() const;
    bool WorldToNavigation(int32 SystemId,const FVector& World,FVector& OutNavigation) const;
    bool PickSystemBody(const FVector& RayOrigin,const FVector& RayDirection,int32& OutPlanetId,bool& bOutStar) const;
	int32 GetLinkedSystemForComponent(const UPrimitiveComponent* Component) const;
	int32 GetSystemForStarComponent(const UPrimitiveComponent* Component,int32 InstanceIndex) const;
	bool GetPlanetPosition(int32 PlanetId, FVector& OutWorld) const;
	APaxSystemNavigationActor* GetSystemNavigation() const { return SystemNavigation; }
    APaxBuildingVisualsActor* GetBuildingVisuals() const {return BuildingVisuals;}
	virtual void SetActorHiddenInGame(bool bNewHidden) override;

	/** Weltpositionen der Sterne (cm), parallel zu den System-Ids. */
	const TArray<FVector>& GetStarPositions() const { return StarPositions; }

	/** Sim-System-Ids der Sterne, parallel zu den Positionen. */
	const TArray<int32>& GetStarSystemIds() const { return StarSystemIds; }

	/** Reachable jump targets and the hovered star of the current selection preview. */
	void SetJumpPreviewTargets(const TArray<int32>& ReachableSystemIds, int32 HoveredSystemId);
	int32 GetJumpPreviewHovered() const { return JumpPreviewHovered; }
	const TArray<int32>& GetJumpPreviewReachable() const { return JumpPreviewReachable; }
	/** 1 without preview, 1.35 reachable, 2 hovered; the visible star keeps the pace. */
	float GetJumpPreviewStarScale(int32 SystemId) const;

	/** Amber waypoint markers and legs for the planned or active fleet route. */
	void SetRoutePlan(const TArray<int32>& WaypointSystemIds, int32 OriginSystemId, int32 NextWaypointIndex, bool bPlanning);
	const TArray<int32>& GetRoutePlanWaypoints() const { return RoutePlanWaypoints; }
	int32 GetRoutePlanNextWaypoint() const { return RoutePlanNextWaypoint; }
	int32 GetRouteMarkerCount() const;
	int32 GetRouteLegCount() const { return RoutePlanLegMeshes.Num(); }

	/** Read-only frontier highlight opened from the empire screen. */
	void SetAiBorderFocus(const TArray<int32>& SystemIds, bool bVisible);
	const TArray<int32>& GetAiBorderFocusSystems() const { return AiBorderFocusSystems; }
	int32 GetAiBorderFocusMarkerCount() const;

	/** Cyan frontier-sector highlight opened from the empire screen. */
	void SetFrontierFocus(const TArray<int32>& SystemIds, bool bVisible);
	const TArray<int32>& GetFrontierFocusSystems() const { return FrontierFocusSystems; }
	int32 GetFrontierFocusMarkerCount() const;

	/** Amber free-port trade corridor opened from the empire screen. */
	void SetFreePortFocus(const TArray<int32>& SystemIds, bool bVisible);
	const TArray<int32>& GetFreePortFocusSystems() const { return FreePortFocusSystems; }
	int32 GetFreePortFocusMarkerCount() const;

	/** Persistent teal markers for unresolved discovery signals visible to the player. */
	int32 GetDiscoveryMarkerCount() const;
	const TArray<int32>& GetDiscoveryMarkerSystems() const { return DiscoveryMarkerSystems; }

	/** Instanz-Komponente der Sterne. */
	UInstancedStaticMeshComponent* GetStarsComponent() const { return StarsComponent; }

	/** Weltposition des Sterns mit dieser Sim-Id, oder FVector::ZeroVector falls unbekannt. */
	FVector FindStarPositionById(int32 SystemId) const;

	/** Picks the star system at a viewport pixel position: visible label bounds first, then the nearest star within a pixel radius. */
	int32 PickStarSystemAtScreenPosition(const FVector2D& ScreenPosition, double MaxPixelRadius = 0.0, bool* bOutFromCaption = nullptr) const;

	/**
	 * Baut (idempotent) die Sprungrouten aus FGalaxyGenerator::GenerateRoutes(GalaxySeed)
	 * auf: eine USplineMeshComponent pro Kante (Cylinder-Mesh, Forward-Axis X,
	 * Start/End an den Sternpositionen, Emissive-Instanz in kühlem Blau).
	 */
	void BuildRoutes();

	/** Entfernt alle Routen-Spline-Meshes. */
	void ClearRoutes();

	/** Spline-Meshes der Routen, eine Komponente pro Kante. */
	const TArray<TObjectPtr<USplineMeshComponent>>& GetRouteSplineMeshes() const { return RouteSplineMeshes; }

	/**
	 * Setzt die Orbit-Kamera, die die Planeten-Detailstufe steuert (Task 7).
	 */
	void SetOrbitCamera(UPaxOrbitCameraComponent* InCamera);

	/**
	 * Setzt die Auswahlkomponente, die die Detailstufe ueber Tick steuert (Task 7).
	 */
	void SetSelection(UPaxSelectionComponent* InSelection);

	/**
	 * Aktueller Planeten-Detail-Actor (null, wenn keine Detailstufe aktiv).
	 */
	APaxSystemDetailActor* GetSystemDetail() const;

	/**
	 * Koellt die Planeten-Detailstufe anhand des Abstands zur ausgewaehlten Sonne
	 * (nah < PlanetZoomThreshold -> Detail aktiv).
	 */
	void UpdateSystemDetail(int32 SelectedSystemId, float CameraDistanceToSelectedStar);

	/** Skala: 1 normale Sim-Einheit = 50000 UE-cm. */
	static constexpr float MapScale = 50000.0f;

protected:
	virtual void BeginPlay() override;

	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    void MarkNavigationDirty();
    /** Writes one system's caption, fog mark, relation colour, anchor and layout priority. */
    void RefreshSystemLabel(int32 Index,const FString& Name,bool bKnown,uint8 Relation,int32 OwnCount,const FVector& Local);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> MapRoot;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UInstancedStaticMeshComponent> StarsComponent;
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> NavigationGrid;
	UPROPERTY()
	TArray<TObjectPtr<class UTextRenderComponent>> SystemLabels;
    TArray<FVector> SystemLabelAnchors;
    TArray<FVector2D> CaptionPixelOffsets;
    TArray<uint8> CaptionSuppressed;
    TArray<FBox2D> CaptionScreenBounds;
    TArray<FBox2D> CaptionHudBounds;
    TArray<uint8> SystemLabelRelations;
    TArray<FBox2D> CaptionObstacleOverride;
    FMatrix CaptionViewRotation=FMatrix::Identity,CaptionProjection=FMatrix::Identity;
    FTransform CaptionMapTransform=FTransform::Identity;
    FVector CaptionViewOrigin=FVector::ZeroVector;
    FIntRect CaptionViewRect;
    uint32 CaptionMetrics=0;
    bool bCaptionLayoutValid=false;
    void UpdateGalaxyCaptionPlacement();

	UPROPERTY()
	TObjectPtr<UMaterialInterface> StarMaterial;

	/** MID der Sterne (Emissive-Farbe, von BuildGalaxy gesetzt). */
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> StarMID;

	/** Emissive-Instanz der Sprungrouten (kuehles Blau, BuildRoutes). */
	UPROPERTY()
	TObjectPtr<UMaterialInterface> RouteMaterial;

	UPROPERTY()
	TArray<TObjectPtr<USplineMeshComponent>> RouteSplineMeshes;
	TArray<FIntPoint> RouteSystemEndpoints;

	UPROPERTY()
	TArray<FVector> StarPositions;
	TArray<FVector> StarBaseScales;
	TArray<uint8> DisplayedDiscoveredSystems;
	TArray<int32> JumpPreviewReachable;
	int32 JumpPreviewHovered = 0;
	void ApplyJumpPreviewScales();

	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> RouteMarkers;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> RoutePlanMaterial;
	UPROPERTY()
	TArray<TObjectPtr<USplineMeshComponent>> RoutePlanLegMeshes;
	TArray<int32> RoutePlanWaypoints;
	TArray<FTransform> RouteMarkerBases;
	int32 RoutePlanOrigin = 0;
	int32 RoutePlanNextWaypoint = 0;
	bool bRoutePlanPreview = false;
	uint64 RoutePlanSignature = 0;
	void RebuildRoutePlanVisuals();

	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> AiBorderMarkers;
	TObjectPtr<UInstancedStaticMeshComponent> FrontierMarkers;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> AiBorderMaterial;
	UPROPERTY()
	TObjectPtr<USplineMeshComponent> AiBorderLeg;
	TObjectPtr<USplineMeshComponent> FrontierLeg;
	TObjectPtr<UInstancedStaticMeshComponent> FreePortMarkers;
	TObjectPtr<USplineMeshComponent> FreePortLeg;
	TArray<int32> FreePortFocusSystems;
	TArray<FTransform> FreePortMarkerBases;
	uint64 FreePortFocusSignature = 0;
	TObjectPtr<UMaterialInstanceDynamic> FreePortFocusMaterial;
	TArray<int32> AiBorderFocusSystems;
	TArray<FTransform> AiBorderMarkerBases;
	uint64 AiBorderFocusSignature = 0;
	TArray<int32> FrontierFocusSystems;
	TArray<FTransform> FrontierMarkerBases;
	uint64 FrontierFocusSignature = 0;
	TObjectPtr<UMaterialInstanceDynamic> FrontierFocusMaterial;
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> DiscoveryMarkers;
	TObjectPtr<UMaterialInstanceDynamic> DiscoveryMarkerMaterial;
	TArray<int32> DiscoveryMarkerSystems;
	TArray<FTransform> DiscoveryMarkerBases;
	uint64 DiscoveryMarkerSignature = 0;
	void RebuildAiBorderFocus();
	void RebuildFrontierFocus();
	void RebuildFreePortFocus();
	void RefreshDiscoveryMarkers();

	UPROPERTY()
	TArray<int32> StarSystemIds;

	UPROPERTY()
	int32 GalaxySeed = 42;

	/** Idempotenz: verhindert Doppelbau (BuildGalaxy/BeginPlay). */
	bool bBuilt = false;

	/** Orbit-Kamera, die die Planeten-Detailstufe ueber Tick steuert (Task 7). */
	UPROPERTY()
	TObjectPtr<UPaxOrbitCameraComponent> OrbitCamera;

	/** Auswahlkomponente, die die Detailstufe ueber Tick steuert (Task 7). */
	UPROPERTY()
	TObjectPtr<UPaxSelectionComponent> Selection;
	UPROPERTY()
	TObjectPtr<UPaxCampaignSubsystem> Campaign;
	int32 ObserverEmpireOverride = INDEX_NONE;

	/** Aktueller Planeten-Detail-Actor (Task 7). */
	UPROPERTY()
	TObjectPtr<APaxSystemDetailActor> SystemDetail;
	UPROPERTY()
	TObjectPtr<APaxSystemNavigationActor> SystemNavigation;
    UPROPERTY() TObjectPtr<APaxBuildingVisualsActor> BuildingVisuals;
	int32 DetailSystemId = INDEX_NONE;
    int32 ExplicitSystemId=0;
    EPaxSystemViewMode SystemViewMode=EPaxSystemViewMode::TacticalOverview;
    uint64 ProjectionRevision=0;
	bool bStarsIsolated=false;
	ECollisionEnabled::Type OverviewStarCollision=ECollisionEnabled::QueryAndPhysics;
    bool bNavigationDirty=true;

	/** Planeten-Detailstufe aktiv, wenn die Kamera nahe genug an den Stern ran (Task 7). */
	static constexpr float PlanetZoomThreshold = 15000.0f;
};
