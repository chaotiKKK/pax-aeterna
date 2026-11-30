#include "PaxSystemProjection.h"
#include "PaxGalaxyMapActor.h"
#include "PaxSystemDetail.h"
#include "PaxCampaignSubsystem.h"
#include "PaxOrbitCamera.h"
#include "PaxSystemNavigationActor.h"
#include "PaxBuildingVisualsActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/PlayerController.h"
#include "UnrealClient.h"

double FPaxSystemProjection::RadiusForAU(double RadiusAU) const
{
    if (!FMath::IsFinite(RadiusAU)||RadiusAU<=0.) return 0.;
    if (Mode==EPaxSystemViewMode::PhysicalScale) return RadiusAU*WorldUnitsPerAU;
    const double Inner=FMath::Max(InnerOrbitAU,1.e-8),Outer=FMath::Max(OuterOrbitAU,Inner*1.001);
    if (RadiusAU<=Inner) return OverviewInnerRadius*RadiusAU/Inner;
    return OverviewInnerRadius+(OverviewOuterRadius-OverviewInnerRadius)*FMath::Loge(RadiusAU/Inner)/FMath::Loge(Outer/Inner);
}
FVector FPaxSystemProjection::ToLocalWorld(const FVector& Navigation) const
{
    if (Navigation.ContainsNaN()) return FVector::ZeroVector;
    const double Length=Navigation.Size();
    return Length>1.e-15 ? Navigation*(RadiusForAU(Length/FMath::Max(NavigationUnitsPerAU,1.e-9))/Length):FVector::ZeroVector;
}
FVector FPaxSystemProjection::ToNavigation(const FVector& LocalWorld) const
{
    if (LocalWorld.ContainsNaN()) return FVector::ZeroVector;
    const double Radius=LocalWorld.Size();if (Radius<=1.e-15) return FVector::ZeroVector;
    double AU;
    if (Mode==EPaxSystemViewMode::PhysicalScale) AU=Radius/FMath::Max(WorldUnitsPerAU,1.e-9);
    else
    {
        const double Inner=FMath::Max(InnerOrbitAU,1.e-8),Outer=FMath::Max(OuterOrbitAU,Inner*1.001);
        AU=Radius<=OverviewInnerRadius ? Inner*Radius/OverviewInnerRadius : Inner*FMath::Exp((Radius-OverviewInnerRadius)/(OverviewOuterRadius-OverviewInnerRadius)*FMath::Loge(Outer/Inner));
    }
    return LocalWorld*(AU*NavigationUnitsPerAU/Radius);
}
double FPaxSystemProjection::BodyRadius(double RadiusKm,EPaxAstralBodyKind Kind) const
{
    if (!FMath::IsFinite(RadiusKm)||RadiusKm<=0.) return 0.;
    if (Mode==EPaxSystemViewMode::PhysicalScale) return RadiusKm/PaxPhysicalWorld::AuKm*WorldUnitsPerAU;
    if (Kind==EPaxAstralBodyKind::Star) return 650.;
    return Kind==EPaxAstralBodyKind::GasGiant ? FMath::Clamp(RadiusKm/105.,445.,620.) : FMath::Clamp(RadiusKm/16.,320.,460.);
}
double FPaxSystemProjection::OuterWorldRadius() const {return RadiusForAU(FMath::Max(OuterOrbitAU,InnerOrbitAU))*1.08;}
double FPaxSystemProjection::ReferenceCameraDistance() const
{return OuterWorldRadius()*(Mode==EPaxSystemViewMode::TacticalOverview?2.13:2.4);}

void APaxGalaxyMapActor::EnterSystemView(int32 SystemId)
{
    if (!IsPhysicalSystemModel()||!StarSystemIds.Contains(SystemId)) return;
    if(Campaign&&Campaign->HasActiveGame()
        &&!Campaign->GetCampaign()->IsSystemDiscovered(Campaign->GetPlayerEmpireId(),SystemId))return;
    if (ExplicitSystemId!=SystemId) {ExplicitSystemId=SystemId;++ProjectionRevision;}
    UpdateSystemDetail(SystemId,0.f);
    if (OrbitCamera) OrbitCamera->SetDistanceBounds(50.,FMath::Max(150000.,GetSystemViewRadius()*8.));
}
void APaxGalaxyMapActor::LeaveSystemView()
{
    if (ExplicitSystemId) {ExplicitSystemId=0;++ProjectionRevision;}
    UpdateSystemDetail(-1,BIG_NUMBER);
    if (OrbitCamera) OrbitCamera->SetDistanceBounds(500.,150000.);
}
void APaxGalaxyMapActor::SetSystemViewMode(EPaxSystemViewMode Mode)
{
    if (SystemViewMode==Mode) return;
    SystemViewMode=Mode;++ProjectionRevision;
    if (!IsPhysicalSystemModel()) return;
    if (SystemDetail) SystemDetail->BuildPlanets(DetailSystemId,FindStarPositionById(DetailSystemId));
    // Structural changes happen only on this explicit mode switch; normal
    // presentation ticks retain their component pools.
    if (BuildingVisuals) {BuildingVisuals->Destroy();BuildingVisuals=nullptr;}
    if (SystemNavigation) {SystemNavigation->Destroy();SystemNavigation=nullptr;bNavigationDirty=true;}
    if (OrbitCamera&&ExplicitSystemId>0) OrbitCamera->SetDistanceBounds(50.,FMath::Max(150000.,GetSystemViewRadius()*8.));
}
bool APaxGalaxyMapActor::IsPhysicalSystemModel() const
{return Campaign&&Campaign->HasActiveGame()&&Campaign->GetCampaign()->GetState().Setup.PhysicalWorldVersion==1;}
FPaxSystemProjection APaxGalaxyMapActor::GetSystemProjection(int32 SystemId) const
{
    FPaxSystemProjection Result;Result.Mode=SystemViewMode;
    if (!Campaign||!Campaign->HasActiveGame()) return Result;
    const auto& Domain=*Campaign->GetCampaign();const auto* System=Domain.FindSystem(SystemId);
    if (!System||!Domain.HasPhysicalSystem(SystemId)) return Result;
    Result.NavigationUnitsPerAU=double(System->Physical.NavigationUnitsPerAuMillionths)/PaxPhysicalWorld::Million;
    Result.StarRadiusKm=double(System->Physical.RadiusSolarMillionths)/PaxPhysicalWorld::Million*PaxPhysicalWorld::SolarRadiusKm;
    Result.InnerOrbitAU=1.e30;Result.OuterOrbitAU=0.;
    for (const auto& Planet:Domain.GetState().Planets)
    {
        if (Planet.SystemId!=SystemId) continue;
        const double A=double(Planet.Physical.Orbit.SemiMajorAxisAuMillionths)/PaxPhysicalWorld::Million;
        const double E=double(Planet.Physical.Orbit.EccentricityMillionths)/PaxPhysicalWorld::Million;
        Result.InnerOrbitAU=FMath::Min(Result.InnerOrbitAU,A*(1.-E));
        Result.OuterOrbitAU=FMath::Max(Result.OuterOrbitAU,A*(1.+E));
    }
    const auto Zone=Domain.GetHabitableZoneAU(SystemId);
    Result.OuterOrbitAU=FMath::Max(Result.OuterOrbitAU,Zone.Y)*1.04;
    return Result;
}
double APaxGalaxyMapActor::GetSystemViewRadius() const
{return IsPhysicalSystemModel()&&ExplicitSystemId>0 ? GetSystemProjection(ExplicitSystemId).OuterWorldRadius()*GetActorScale3D().GetAbsMax():6500.;}
double APaxGalaxyMapActor::GetSystemStarRadius() const
{
    if (!IsPhysicalSystemModel()||ExplicitSystemId<=0) return 950.;
    const auto Projection=GetSystemProjection(ExplicitSystemId);
    return Projection.BodyRadius(Projection.StarRadiusKm,EPaxAstralBodyKind::Star)*GetActorScale3D().GetAbsMax();
}
double APaxGalaxyMapActor::GetWorldUnitsPerAU() const {return GetSystemProjection(ExplicitSystemId).WorldUnitsPerAU;}
double APaxGalaxyMapActor::GetPlanetDisplayRadius(int32 PlanetId) const
{
    if (!Campaign||!Campaign->HasActiveGame()) return 0.;
    const auto* Planet=Campaign->GetCampaign()->FindPlanet(PlanetId);if (!Planet||Planet->bDestroyed) return 0.;
    if (!IsPhysicalSystemModel()) return (Planet->TypeId==2?430.:260.)*GetActorScale3D().GetAbsMax();
    return GetSystemProjection(Planet->SystemId).BodyRadius(double(Planet->Physical.RadiusKm),Planet->TypeId==2?EPaxAstralBodyKind::GasGiant:EPaxAstralBodyKind::RockyPlanet)*GetActorScale3D().GetAbsMax();
}
double APaxGalaxyMapActor::GetSystemCameraDistance() const
{return IsPhysicalSystemModel()&&ExplicitSystemId>0 ? GetSystemProjection(ExplicitSystemId).ReferenceCameraDistance()*GetActorScale3D().GetAbsMax():12500.;}
FVector APaxGalaxyMapActor::NavigationToWorld(int32 SystemId,const FVector& Navigation) const
{
    const FVector Local=IsPhysicalSystemModel()&&ExplicitSystemId==SystemId ? GetSystemProjection(SystemId).ToLocalWorld(Navigation):Navigation;
    return FindStarPositionById(SystemId)+GetActorTransform().TransformVector(Local);
}
bool APaxGalaxyMapActor::WorldToNavigation(int32 SystemId,const FVector& World,FVector& OutNavigation) const
{
    OutNavigation=FVector::ZeroVector;if (!StarSystemIds.Contains(SystemId)||World.ContainsNaN()) return false;
    const FVector Local=GetActorTransform().InverseTransformVector(World-FindStarPositionById(SystemId));
    OutNavigation=IsPhysicalSystemModel()&&ExplicitSystemId==SystemId ? GetSystemProjection(SystemId).ToNavigation(Local):Local;
    return !OutNavigation.ContainsNaN();
}
FVector APaxGalaxyMapActor::GetShipNavigationPosition(int32 ShipId,double TickFraction) const
{
    if(!Campaign||!Campaign->HasActiveGame())return FVector::ZeroVector;
    const auto& Domain=*Campaign->GetCampaign();const auto* Ship=Domain.FindShip(ShipId);if(!Ship)return FVector::ZeroVector;
    const auto Point = Domain.GetShipLocalPosition(ShipId, TickFraction);
    const FVector Navigation(Point.X, Point.Y, 0.);
    if (!Domain.HasPhysicalSystem(Ship->SystemId) || Ship->Hull <= 0 || Ship->TransitTicks || Ship->BattleId
        || Ship->OrderKind != EPaxCampaignOrderKind::Navigate || !Ship->NavigationPlanetId)
    {
        return Navigation;
    }

    const auto* Planet = Domain.FindPlanet(Ship->NavigationPlanetId);
    if (!Planet || Planet->bDestroyed || Planet->SystemId != Ship->SystemId) { return Navigation; }
    const auto Physical = Domain.GetPlanetLocalPosition(Planet->Id, TickFraction);
    const auto Display = Domain.PhysicalAUToNavigation(Planet->SystemId,
        Domain.GetPlanetPresentationPositionAU(Planet->Id, TickFraction));
    const FVector Offset(Display.X - Physical.X, Display.Y - Physical.Y, Display.Z);
    if (Ship->bNavigationArrived) { return Navigation + Offset; }

    // Ease the display correction as the ship approaches its canonical target.
    const FVector2D Remaining(Point.X - Ship->NavigationTargetX, Point.Y - Ship->NavigationTargetY);
    const double BlendDistance = FMath::Max(Offset.Size(), Domain.GetPlanetApproachRadiusNavigation(Planet->Id));
    const double Blend = FMath::SmoothStep(0., 1., 1. - Remaining.Size() / BlendDistance);
    return Navigation + Offset * Blend;
}
bool APaxGalaxyMapActor::ShouldShowSystemGuides() const
{
    if(!IsPhysicalSystemModel()||GetFocusedSystemId()<=0||!OrbitCamera)return true;
    const auto* CameraOwner=OrbitCamera->GetOwner();
    const UCameraComponent* Camera=CameraOwner?CameraOwner->FindComponentByClass<UCameraComponent>():nullptr;
    if(const auto* PC=GetWorld()?GetWorld()->GetFirstPlayerController():nullptr)
        if(const auto* View=PC->GetViewTarget())if(const auto* ActiveCamera=View->FindComponentByClass<UCameraComponent>())Camera=ActiveCamera;
    const double Distance=Camera?FVector::Distance(Camera->GetComponentLocation(),OrbitCamera->GetTarget()):OrbitCamera->GetDistance();
    return Distance>=GetSystemCameraDistance()*.25;
}
FVector APaxGalaxyMapActor::GetSchematicPlanetOrbitPosition(int32 PlanetId,const FVector& MapLocalDirection) const
{
    FVector Center;if(!GetPlanetPosition(PlanetId,Center))return FVector::ZeroVector;
    // Reserve the largest tactical hull's half-span around the displayed orbit.
    const double Clearance=350.*GetActorScale3D().GetAbsMax();
    const FVector Direction=MapLocalDirection.GetSafeNormal();
    return Center+GetActorTransform().TransformVectorNoScale(Direction.IsNearlyZero()?FVector::XAxisVector:Direction)
        *(GetPlanetDisplayRadius(PlanetId)+Clearance);
}
FVector APaxGalaxyMapActor::GetShipDisplayPosition(int32 ShipId,double TickFraction) const
{
    if(!Campaign||!Campaign->HasActiveGame())return FVector::ZeroVector;
    const auto& Domain=*Campaign->GetCampaign();const auto* Ship=Domain.FindShip(ShipId);if(!Ship)return FVector::ZeroVector;
    const FVector Navigation=GetShipNavigationPosition(ShipId,TickFraction);
    if(IsPhysicalSystemModel()&&SystemViewMode==EPaxSystemViewMode::TacticalOverview&&GetFocusedSystemId()==Ship->SystemId
        &&Ship->NavigationPlanetId>0&&Ship->bNavigationArrived&&!Ship->TransitTicks&&!Ship->BattleId)
    {
        FVector Position;const auto* Target=Domain.FindPlanet(Ship->NavigationPlanetId);
        if(Target&&!Target->bDestroyed&&GetPlanetPosition(Target->Id,Position))
        {
            const auto Planet=Domain.PhysicalAUToNavigation(Ship->SystemId,Domain.GetPlanetPresentationPositionAU(Ship->NavigationPlanetId,TickFraction));
            return GetSchematicPlanetOrbitPosition(Ship->NavigationPlanetId,Navigation-FVector(Planet.X,Planet.Y,Planet.Z));
        }
    }
    return NavigationToWorld(Ship->SystemId,Navigation);
}
bool APaxGalaxyMapActor::PickSystemBody(const FVector& RayOrigin,const FVector& RayDirection,int32& OutPlanetId,bool& bOutStar) const
{
    OutPlanetId=0;bOutStar=false;
    if (!IsPhysicalSystemModel()||GetFocusedSystemId()<=0||!Campaign||!Campaign->IsNetworkSynchronized()||IsHidden()) return false;
    const auto* PC=GetWorld()?GetWorld()->GetFirstPlayerController():nullptr;
    const auto* View=PC?PC->GetViewTarget():nullptr;const auto* Camera=View?View->FindComponentByClass<UCameraComponent>():nullptr;
    const double Fov=Camera?Camera->FieldOfView:90.;int32 Width=1920;
    if (GetWorld()&&GetWorld()->GetGameViewport()&&GetWorld()->GetGameViewport()->Viewport) Width=FMath::Max(1,GetWorld()->GetGameViewport()->Viewport->GetSizeXY().X);
    const FVector Direction=RayDirection.GetSafeNormal();if (Direction.IsNearlyZero()) return false;
    double BestScore=1.e30,BestDepth=1.e30;
    auto Candidate=[&](const FVector& Position,double BodyRadius,int32 PlanetId)
    {
        if(Camera&&FVector::DotProduct(Position-Camera->GetComponentLocation(),Camera->GetForwardVector())<=0.)return;
        const FVector Delta=Position-RayOrigin;const double Depth=FVector::DotProduct(Delta,Direction);if (Depth<=0.) return;
        const double MarkerRadius=2.*Depth*FMath::Tan(FMath::DegreesToRadians(Fov*.5))*12./Width;
        const double Radius=FMath::Max(BodyRadius,MarkerRadius),Distance=(Delta-Direction*Depth).Size();
        if (Distance>Radius) return;
        const double Score=Distance/Radius;
        if (Score<BestScore-.00001||(FMath::IsNearlyEqual(Score,BestScore,.00001)&&Depth<BestDepth))
        {BestScore=Score;BestDepth=Depth;OutPlanetId=PlanetId;bOutStar=PlanetId==0;}
    };
    Candidate(FindStarPositionById(ExplicitSystemId),GetSystemStarRadius(),0);
    for(const auto& Planet:Campaign->GetCampaign()->GetState().Planets)
    {
        if (Planet.SystemId!=ExplicitSystemId || Planet.bDestroyed
            || (SystemDetail && !SystemDetail->IncludesPlanetInInspection(Planet.Id))) { continue; }
        FVector Position;if(GetPlanetPosition(Planet.Id,Position)) Candidate(Position,GetPlanetDisplayRadius(Planet.Id),Planet.Id);
    }
    return BestScore<1.e29;
}
