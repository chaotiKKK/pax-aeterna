#include "PaxHoloTableActor.h"
#include "PaxGalaxyMapActor.h"
#include "PaxMapPresentation.h"
#include "PaxSystemDetail.h"
#include "PaxCampaignSubsystem.h"
#include "PaxCampaignVisualsActor.h"
#include "PaxOrbitCamera.h"
#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Engine/GameViewportClient.h"
#include "UnrealClient.h"
#include "GameFramework/PlayerController.h"
#include "Misc/PackageName.h"
#include "UObject/SoftObjectPath.h"

namespace
{
const FName Grid(TEXT("HoloGrid")),Rim(TEXT("HoloRim")),Gravity(TEXT("GravityPin")),Pins(TEXT("PlanetElevationPins")),Ships(TEXT("ShipElevationPins"));
const FName OwnFootprints(TEXT("HoloOwnFootprints")),HostileFootprints(TEXT("HoloHostileFootprints")),ContactFootprints(TEXT("HoloContactFootprints"));
const FName Gas(TEXT("GasRingBands")),Sub(TEXT("PlanetSubOrbits")),Resources(TEXT("ResourceMarks")),Sensors(TEXT("SensorRanges")),Cities(TEXT("ColonyNightLights"));
const FName Bodies(TEXT("BodySymbols")),ShipSymbols(TEXT("ShipSymbols"));
constexpr int32 AsteroidEccentricityMillionths = 10000;
constexpr double AsteroidEccentricity = AsteroidEccentricityMillionths / double(PaxPhysicalWorld::Million);
constexpr double MaxAsteroidRadiusKm = 5.;
constexpr double MaxOverviewAsteroidRadius = 42.;

UStaticMesh* LoadMeshyAsteroid()
{
    static const FSoftObjectPath AssetPath(TEXT("/Game/Pax/Generated/Meshy/SystemAssets_20261127/Meshes/SM_System_Asteroid_Meshy01.SM_System_Asteroid_Meshy01"));
    if (!FPackageName::DoesPackageExist(AssetPath.GetLongPackageName())) return nullptr;
    auto* Mesh = LoadObject<UStaticMesh>(nullptr, *AssetPath.ToString());
    if (!Mesh || Mesh->GetNumLODs() < 3 || Mesh->GetNumSections(0) != 1 ||
        Mesh->GetStaticMaterials().Num() != 1 || !Mesh->GetMaterial(0)) return nullptr;

    const int32 Triangles = Mesh->GetNumTriangles(0);
    const auto Bounds = Mesh->GetBounds();
    const double Extent = Bounds.BoxExtent.GetMax();
    return Triangles > 0 && Triangles <= 3500 && FMath::IsFinite(Extent) && Extent > 1.e-6 &&
        Bounds.Origin.Size() <= Extent*.05 ? Mesh : nullptr;
}

bool FindSharedAsteroidBeltGap(const FPaxCampaign& Domain, int32 SystemId, const FPaxSystemProjection& Projection,
    double& OutAxisAU, double& OutHalfWidthAU)
{
    FPaxSystemProjection Overview = Projection;
    Overview.Mode = EPaxSystemViewMode::TacticalOverview;
    TArray<FVector2D, TInlineAllocator<16>> OccupiedBandsAU;
    double OccupiedEndAU = 0.;
    for (const auto Mode : {EPaxSystemViewMode::TacticalOverview, EPaxSystemViewMode::PhysicalScale})
    {
        FPaxSystemProjection View = Projection;
        View.Mode = Mode;
        const auto RadiusToAU = [&View](double Radius)
        {
            return View.ToNavigation(FVector(FMath::Max(0., Radius), 0., 0.)).X / View.NavigationUnitsPerAU;
        };
        const double MaxRockRadius = Mode == EPaxSystemViewMode::PhysicalScale
            ? MaxAsteroidRadiusKm / PaxPhysicalWorld::AuKm * View.WorldUnitsPerAU : MaxOverviewAsteroidRadius;
        // Enclosing sphere and the permitted imported pivot offset extend beyond
        // the box half extent used to size each rock.
        const double RockMargin = MaxRockRadius*1.8;
        const double StarExtent = View.BodyRadius(View.StarRadiusKm, EPaxAstralBodyKind::Star);
        OccupiedEndAU = FMath::Max(OccupiedEndAU, RadiusToAU(StarExtent + RockMargin));
        for (const auto& Planet : Domain.GetState().Planets)
        {
            if (Planet.SystemId != SystemId) continue;
            const auto& Orbit = Planet.Physical.Orbit;
            const double Axis = double(Orbit.SemiMajorAxisAuMillionths) / PaxPhysicalWorld::Million;
            const double Eccentricity = double(Orbit.EccentricityMillionths) / PaxPhysicalWorld::Million;
            const bool bGas = Planet.TypeId == 2;
            const auto Kind = bGas ? EPaxAstralBodyKind::GasGiant : EPaxAstralBodyKind::RockyPlanet;
            // Keep the visible shells and gas rings clear in each view.
            const double Clearance = View.BodyRadius(Planet.Physical.RadiusKm, Kind) * (bGas ? 2.6 : 1.05) + RockMargin;
            OccupiedBandsAU.Emplace(RadiusToAU(View.RadiusForAU(Axis*(1.-Eccentricity)) - Clearance),
                RadiusToAU(View.RadiusForAU(Axis*(1.+Eccentricity)) + Clearance));
        }
    }
    // The union of the blocked AU bands leaves only gaps that are safe in both modes.
    OccupiedBandsAU.Sort([](const FVector2D& A, const FVector2D& B) { return A.X < B.X; });

    double BestWidth = 0.;
    for (const FVector2D& Band : OccupiedBandsAU)
    {
        // Constrain every orbit's periapsis and apoapsis, not just its initial pose.
        const double MinAxis = OccupiedEndAU / (1. - AsteroidEccentricity);
        const double MaxAxis = Band.X / (1. + AsteroidEccentricity);
        OccupiedEndAU = FMath::Max(OccupiedEndAU, Band.Y);
        const double Width = Overview.RadiusForAU(MaxAxis) - Overview.RadiusForAU(MinAxis);
        if (Width <= BestWidth) continue;
        BestWidth = Width;
        OutAxisAU = (MinAxis + MaxAxis)*.5;
        OutHalfWidthAU = FMath::Min((MaxAxis - MinAxis)*.25, OutAxisAU*.035);
    }
    return BestWidth > 0.;
}

bool IsStaticGuide(FName Name)
{return Name==Grid||Name==Rim||Name==Gravity;}
void Line(TArray<FTransform>& Into,const FVector& From,const FVector& To,double Width)
{const FVector Delta=To-From;if(Delta.SizeSquared()>1.e-20)Into.Emplace(Delta.Rotation(),(From+To)*.5,FVector(Delta.Size()/100.,Width/100.,Width/100.));}
void Ring(TArray<FTransform>& Into,const FVector& Center,double Radius,int32 Count,double Width,const FQuat& Tilt=FQuat::Identity)
{
    for(int32 Index=0;Index<Count;++Index)
    {
        const double A=Index*2.*UE_PI/Count,B=(Index+1)*2.*UE_PI/Count;
        const FVector From=Center+Tilt.RotateVector(FVector(FMath::Cos(A),FMath::Sin(A),0)*Radius);
        const FVector To=Center+Tilt.RotateVector(FVector(FMath::Cos(B),FMath::Sin(B),0)*Radius);
        Into.Emplace(FRotationMatrix::MakeFromXZ((To-From).GetSafeNormal(),Tilt.GetAxisZ()).ToQuat(),(From+To)*.5,FVector((To-From).Size()/100.,Width/100.,FMath::Max(.000001,Width*.05)/100.));
    }
}
}

int32 APaxHoloTableActor::GetBodySymbolCount() const
{const auto* Batch=Batches.Find(Bodies);return !IsHidden()&&Batch&&Batch->Get()->IsVisible()?Batch->Get()->GetInstanceCount()/4:0;}
int32 APaxHoloTableActor::GetShipSymbolCount() const
{const auto* Batch=Batches.Find(ShipSymbols);return !IsHidden()&&Batch&&Batch->Get()->IsVisible()?Batch->Get()->GetInstanceCount()/3:0;}

void APaxHoloTableActor::RefreshPhysicalPresentation()
{
    const int32 Focused=Map->GetFocusedSystemId();auto* Detail=Map->GetSystemDetail();if(!Detail)return;
    const auto& Domain=*Campaign->GetCampaign();const auto& State=Domain.GetState();
    const auto Projection=Map->GetSystemProjection(Focused);
    FTransform Space=Map->GetActorTransform();Space.SetLocation(Map->FindStarPositionById(Focused));
    const auto* PC=GetWorld()?GetWorld()->GetFirstPlayerController():nullptr;
    const auto* View=PC?PC->GetViewTarget():nullptr;const auto* Camera=View?View->FindComponentByClass<UCameraComponent>():nullptr;
    if(!Camera&&Orbit&&Orbit->GetOwner())Camera=Orbit->GetOwner()->FindComponentByClass<UCameraComponent>();
    const FTransform CameraFrame=Camera?Camera->GetComponentTransform():FTransform::Identity;
    int32 ViewWidth=1920;
    if(GetWorld()&&GetWorld()->GetGameViewport()&&GetWorld()->GetGameViewport()->Viewport)ViewWidth=FMath::Max(1,GetWorld()->GetGameViewport()->Viewport->GetSizeXY().X);
    const double Seconds=Detail->GetAnimationSeconds();
    const bool Structural=CurrentSystemId!=Focused||LastProjectionRevision!=Map->GetProjectionRevision();
    const float Fov=Camera?Camera->FieldOfView:90.f;
    const bool SpaceChanged=!Space.Equals(LastMapTransform,.0001);
    const bool ViewChanged=!CameraFrame.Equals(LastPhysicalView,.001)||LastPhysicalFov!=Fov||LastPhysicalViewportWidth!=ViewWidth;
    const bool RebuildGuides=Structural||SpaceChanged||ViewChanged;
    if(!RebuildGuides&&!bStateDirty&&FMath::IsNearlyEqual(Seconds,LastSeconds,1.e-10))return;
    if(Structural)++StructureRevision;
    if(SpaceChanged||Structural)SetActorTransform(Space);
    CurrentSystemId=Focused;LastProjectionRevision=Map->GetProjectionRevision();LastSeconds=Seconds;LastMapTransform=Space;LastPhysicalView=CameraFrame;
    LastPhysicalFov=Fov;LastPhysicalViewportWidth=ViewWidth;
    for(auto& Pair:WorkingTransforms)if(RebuildGuides||!IsStaticGuide(Pair.Key))Pair.Value.Reset();
    PinFeet.Reset();bHasAsteroidAnchor=false;
    PlanetPinCount=ShipPinCount=GasRingCount=SubOrbitCount=0;
    const double WorldScale=FMath::Max(.0001,Space.GetScale3D().GetAbsMax()),Radius=Projection.OuterWorldRadius();
    const double StarRadius=Projection.BodyRadius(Projection.StarRadiusKm,EPaxAstralBodyKind::Star);
    const double Floor=-FMath::Max(StarRadius*1.25,Radius*.25);
    const double FrustumFactor=2.*FMath::Tan(FMath::DegreesToRadians(Fov*.5))/ViewWidth/WorldScale;
    const FVector Eye=CameraFrame.GetLocation(),Forward=CameraFrame.GetRotation().GetForwardVector();
    auto WidthAt=[&](const FVector& Local,double Pixels)
    {
        if(!Camera)return FMath::Max(.005,Radius*.0006);
        const double Depth=FMath::Max(.01,FVector::DotProduct(Space.TransformPosition(Local)-Eye,Forward));
        return FMath::Max(.00001,Depth*FrustumFactor*Pixels);
    };
    const int32 Viewer=Campaign->GetPlayerEmpireId();
    auto Pin=[&](TArray<FTransform>& Lines,const FVector& Position,double BodyRadius,int32 EmpireId)
    {
        const FVector Foot(Position.X,Position.Y,Floor);
        const FVector Tip(Position.X,Position.Y,PaxMapPresentation::ElevationTip(Floor,Position.Z,BodyRadius));
        const double Width=WidthAt(Foot,1.05);
        Line(Lines,Foot,Tip,WidthAt(Position,.72));

        FName Footprints;
        int32 Sides=12;
        switch (PaxMapPresentation::Relation(EmpireId,Viewer,EmpireId>=0&&Domain.IsHostile(Viewer,EmpireId)))
        {
        case PaxMapPresentation::ERelation::Own: Footprints=OwnFootprints;break;
        case PaxMapPresentation::ERelation::Hostile: Footprints=HostileFootprints;Sides=4;break;
        case PaxMapPresentation::ERelation::Contact: Footprints=ContactFootprints;Sides=6;break;
        default: break;
        }
        const FVector RingCenter=Foot+FVector(0.,0.,Width*.2);
        auto& FootLines=Footprints.IsNone()?Lines:WorkingTransforms.FindChecked(Footprints);
        Ring(FootLines,RingCenter,Width*(Footprints.IsNone()?3.4:4.8),Sides,Width);
    };
    auto Symbol=[&](TArray<FTransform>& Lines,const FVector& Local,int32 Sides,double Pixels)
    {
        if(!Camera)return;
        const double Depth=FVector::DotProduct(Space.TransformPosition(Local)-Eye,Forward);if(Depth<=0.)return;
        const FVector Right=Space.InverseTransformVectorNoScale(Camera->GetRightVector()),Up=Space.InverseTransformVectorNoScale(Camera->GetUpVector());
        const double Unit=WidthAt(Local,1.);
        for(int32 Index=0;Index<Sides;++Index)
        {
            const double A=Index*2.*UE_PI/Sides+UE_PI*.5,B=(Index+1)*2.*UE_PI/Sides+UE_PI*.5;
            Line(Lines,Local+(Right*FMath::Cos(A)+Up*FMath::Sin(A))*(Pixels*Unit),Local+(Right*FMath::Cos(B)+Up*FMath::Sin(B))*(Pixels*Unit),Unit);
        }
    };
    if(RebuildGuides)
    {
        const FVector FloorCenter(0,0,Floor);
        const double GridWidth=WidthAt(FloorCenter,.5),AxisWidth=WidthAt(FloorCenter,.8);
        auto& GridLines=WorkingTransforms.FindChecked(Grid);
        for(int32 Index=-15;Index<=15;++Index)
        {
            const double Coordinate=Index*Radius/16.,Edge=FMath::Sqrt(FMath::Max(0.,Radius*Radius-Coordinate*Coordinate));
            const double Width=Index==0?AxisWidth:GridWidth;
            Line(GridLines,FVector(Coordinate,-Edge,Floor),FVector(Coordinate,Edge,Floor),Width);
            Line(GridLines,FVector(-Edge,Coordinate,Floor),FVector(Edge,Coordinate,Floor),Width);
        }
        Ring(WorkingTransforms.FindChecked(Rim),FloorCenter,Radius,128,WidthAt(FloorCenter,1.));
        Line(WorkingTransforms.FindChecked(Gravity),FloorCenter,FVector(0,0,-StarRadius*1.03),WidthAt(FVector::ZeroVector,1.));
        ++StaticGuideRevision;
    }
    if(StarRadius<WidthAt(FVector::ZeroVector,7.))Symbol(WorkingTransforms.FindChecked(Bodies),FVector::ZeroVector,4,8.);
    for(const auto& Planet:State.Planets)
    {
        if(Planet.SystemId!=Focused||Planet.bDestroyed)continue;
        FTransform Surface;double WorldRadius=0.;if(!Detail->GetPlanetSurfaceFrame(Planet.Id,Surface,WorldRadius))continue;
        const FVector Position=Space.InverseTransformPosition(Surface.GetLocation());const double BodyRadius=WorldRadius/WorldScale;
        ++PlanetPinCount;
        Pin(WorkingTransforms.FindChecked(Pins),Position,BodyRadius,Planet.OwnerEmpireId);
        PinFeet.Add(Planet.Id,Space.TransformPosition(FVector(Position.X,Position.Y,Floor)));
        if(BodyRadius<WidthAt(Position,7.))Symbol(WorkingTransforms.FindChecked(Bodies),Position,4,8.);
        if(Planet.TypeId==2)
        {
            ++GasRingCount;
            if(!Detail->HasImportedPlanetRings(Planet.Id))
            {
                const FQuat Tilt=FRotator(0.,Planet.Id*17.,24.).Quaternion();
                for(int32 Band=0;Band<4;++Band)Ring(WorkingTransforms.FindChecked(Gas),Position,BodyRadius*(1.22+Band*.15),128,BodyRadius*(Band==2?.055:.105),Tilt);
            }
        }
        bool HasOrbital=false;
        for(const auto& Building:Planet.Buildings)if(const auto* Def=FPaxResearchCatalog::Building(Building.TypeId))
            HasOrbital|=Building.Level>0&&Def->Scope==EPaxResearchBuildingScope::Orbital;
        if(HasOrbital) {Ring(WorkingTransforms.FindChecked(Sub),Position,BodyRadius*1.35,72,WidthAt(Position,.7));++SubOrbitCount;}
        bool HasFleet=false;for(const auto& Ship:State.Ships)HasFleet|=Ship.SystemId==Focused&&Ship.Hull>0&&!Ship.TransitTicks&&!Ship.BattleId&&Ship.NavigationPlanetId==Planet.Id&&Ship.bNavigationArrived;
        if(HasFleet)
        {
            const bool bTactical = Projection.Mode == EPaxSystemViewMode::TacticalOverview;
            FVector Center, AxisX, AxisY;
            if (bTactical)
            {
                FVector WorldCenter = Surface.GetLocation();
                Map->GetPlanetPosition(Planet.Id, WorldCenter);
                Center = Space.InverseTransformPosition(WorldCenter);
                AxisX = Space.InverseTransformPosition(Map->GetSchematicPlanetOrbitPosition(Planet.Id, FVector::XAxisVector)) - Center;
                AxisY = Space.InverseTransformPosition(Map->GetSchematicPlanetOrbitPosition(Planet.Id, FVector::YAxisVector)) - Center;
            }
            else
            {
                const double Fraction = FMath::Clamp(Campaign->GetClockRemainder() / FPaxCampaign::TickSeconds, 0., .999999);
                const auto Nav = Domain.PhysicalAUToNavigation(Focused, Domain.GetPlanetPresentationPositionAU(Planet.Id, Fraction));
                Center = FVector(Nav.X, Nav.Y, Nav.Z);
                const double RadiusNavigation = Domain.GetPlanetApproachRadiusNavigation(Planet.Id);
                AxisX = FVector(RadiusNavigation, 0, 0);
                AxisY = FVector(0, RadiusNavigation, 0);
            }
            auto OrbitPoint = [&](double Angle)
            {
                const FVector Point = Center + FMath::Cos(Angle) * AxisX + FMath::Sin(Angle) * AxisY;
                return bTactical ? Point : Projection.ToLocalWorld(Point);
            };
            const double RingWidth = WidthAt(Position, .7);
            auto& Lines = WorkingTransforms.FindChecked(Sub);
            FVector Start = OrbitPoint(0.);
            for(int32 Index=0;Index<96;++Index)
            {
                const FVector End = OrbitPoint((Index + 1) * 2. * UE_PI / 96.);
                Line(Lines, Start, End, RingWidth);
                Start = End;
            }
            ++SubOrbitCount;
        }
        if(Planet.OwnerEmpireId>=0&&Planet.Population>0&&Planet.TypeId!=2)
        {
            const FVector SunDirection=(Space.GetLocation()-Surface.GetLocation()).GetSafeNormal();
            for(int32 Index=0;Index<24;++Index)
            {
                const double Z=-.9+1.8*(Index+.5)/24.,A=Index*2.399963229728653+Planet.Id;
                const FVector Normal=Surface.GetRotation().RotateVector(FVector(FMath::Sqrt(1.-Z*Z)*FMath::Cos(A),FMath::Sqrt(1.-Z*Z)*FMath::Sin(A),Z));
                if(FVector::DotProduct(Normal,SunDirection)>-.12)continue;
                const FVector Local=Space.InverseTransformPosition(Surface.GetLocation()+Normal*WorldRadius*1.0005);
                WorkingTransforms.FindChecked(Cities).Emplace(FQuat::Identity,Local,FVector(BodyRadius*.001/50.));
            }
        }
    }
    TSet<int32> InFleet;
    if (Projection.Mode==EPaxSystemViewMode::TacticalOverview)
        for (const auto& Fleet:State.Fleets)
            for (const int32 ShipId:Fleet.ShipIds) {InFleet.Add(ShipId);}
    for(const auto& Ship:State.Ships)
    {
        if(Ship.SystemId!=Focused||Ship.Hull<=0||Ship.TransitTicks||Ship.BattleId||ShipPinCount>=64)continue;
        FVector World;if(!Visuals||!Visuals->GetShipWorldPosition(Ship.Id,World))continue;
        const FVector Local=Space.InverseTransformPosition(World);
        ++ShipPinCount;
        Pin(WorkingTransforms.FindChecked(Ships),Local,0.,Ship.OwnerEmpireId);
        if(!InFleet.Contains(Ship.Id))Symbol(WorkingTransforms.FindChecked(ShipSymbols),Local,3,8.);
        if(bShowSensors&&Ship.OwnerEmpireId==Campaign->GetPlayerEmpireId())
        {
            FVector Nav;
            const double Range = Domain.GetShipSensorRange(Ship.Id);
            if (Range > 0. && Map->WorldToNavigation(Ship.SystemId, World, Nav))
            {
                auto& Ring = WorkingTransforms.FindChecked(Sensors);
                for (int32 Index = 0; Index < 64; ++Index)
                {
                    const double A = Index * 2. * UE_PI / 64.;
                    const double B = (Index + 1) * 2. * UE_PI / 64.;
                    Line(Ring, Projection.ToLocalWorld(FVector(Nav.X + FMath::Cos(A) * Range, Nav.Y + FMath::Sin(A) * Range, 0.)),
                        Projection.ToLocalWorld(FVector(Nav.X + FMath::Cos(B) * Range, Nav.Y + FMath::Sin(B) * Range, 0.)), WidthAt(Local, .6));
                }
            }
        }
    }
    // A deterministic, visual belt in an actual gap between the recorded
    // planetary orbits. It is authored decoration, never a fabricated resource
    // deposit or an additional N-body simulation.
    if(Structural)
    {
        AsteroidOrbits.Reset(AsteroidCapacity);
        UStaticMesh* MeshyMesh = nullptr;
        double BeltAU = 0., BeltHalfWidthAU = 0.;
        const auto* System = Domain.FindSystem(Focused);
        if (System && FindSharedAsteroidBeltGap(Domain, Focused, Projection, BeltAU, BeltHalfWidthAU))
        {
            // Both mesh sources use the same safe layout and stable instance budget.
            MeshyMesh = LoadMeshyAsteroid();
            for(int32 Ordinal=0;Ordinal<AsteroidCapacity;++Ordinal)
            {
                const double Jitter=FMath::Frac((Ordinal+1)*.61803398875);
                auto& OrbitData=AsteroidOrbits.AddDefaulted_GetRef();
                OrbitData.SemiMajorAxisAuMillionths=FMath::RoundToInt64((BeltAU+(Jitter-.5)*2.*BeltHalfWidthAU)*PaxPhysicalWorld::Million);
                OrbitData.PeriodMilliDays=PaxPhysicalWorld::KeplerPeriodMilliDays(OrbitData.SemiMajorAxisAuMillionths,System->Physical.MassSolarMillionths);
                OrbitData.EccentricityMillionths=AsteroidEccentricityMillionths;
                OrbitData.InclinationMilliDegrees=int32(1200+Jitter*1800.);
                const double Initial=Focused*.31+(double(Ordinal)/(AsteroidCapacity-1)-.5)*1.65;
                OrbitData.MeanAnomalyMicroRadians=int32(FMath::RoundToInt64(FMath::Fmod(Initial+2.*UE_PI,2.*UE_PI)*1.e6));
            }
        }
        SetBeltAsteroidMesh(MeshyMesh);
    }
    const double AstronomicalDays=Domain.GetAstronomicalDays(FMath::Clamp(Campaign->GetClockRemainder()/FPaxCampaign::TickSeconds,0.,.999999));
    if(AsteroidOrbits.Num()==AsteroidCapacity)for(int32 Kind=0;Kind<3;++Kind)
    {
        const FName Name(*FString::Printf(TEXT("AsteroidArc%d"),Kind));auto* Batch=Batches.FindChecked(Name).Get();
        const UStaticMesh* Mesh=Batch->GetStaticMesh();if(!Mesh)continue;
        const double MeshRadius=FMath::Max(1.,double(Mesh->GetBounds().BoxExtent.GetMax()));
        auto& Poses=WorkingTransforms.FindChecked(Name);
        for(int32 Index=0;Index<AsteroidCapacity/3;++Index)
        {
            const int32 Ordinal=Index*3+Kind;const double Jitter=FMath::Frac((Ordinal+1)*.61803398875);
            const auto AU=PaxPhysicalWorld::PositionAu(AsteroidOrbits[Ordinal],AstronomicalDays);
            const FVector Navigation=FVector(AU.X,AU.Y,AU.Z)*Projection.NavigationUnitsPerAU;
            const FVector Position=Projection.ToLocalWorld(Navigation);
            // Fictional rock radii in kilometres in strict mode; separate
            // overview decoration is deliberately enlarged for readability.
            const double RockRadius=Projection.Mode==EPaxSystemViewMode::PhysicalScale
                ? (1.+Jitter*(MaxAsteroidRadiusKm-1.))/PaxPhysicalWorld::AuKm*Projection.WorldUnitsPerAU
                : 17.+Jitter*(MaxOverviewAsteroidRadius-17.);
            const double Spin=1.1+Jitter*1.55;
            const double Tilt=Ordinal*19.+FMath::Sin(Seconds*.15+Ordinal)*6.;
            Poses.Emplace(FRotator(Ordinal*31.+Seconds*Spin,Kind*47.+Seconds*(2.6-Spin*.5),Tilt),Position,FVector(RockRadius/MeshRadius));
            if(Ordinal==AsteroidCapacity/2)
            {
                AsteroidAnchor=Space.TransformPosition(Position);bHasAsteroidAnchor=true;
                Pin(WorkingTransforms.FindChecked(Pins),Position,RockRadius,-1);
            }
        }
    }
    for(const auto& Pair:WorkingTransforms)
        if(RebuildGuides||!IsStaticGuide(Pair.Key))Publish(Pair.Key,Pair.Value);
    bStateDirty=false;ApplyLayerVisibility();
}
