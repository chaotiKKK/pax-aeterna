#include "PaxHoloTableActor.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "PaxAssetLibrary.h"
#include "PaxCampaignSubsystem.h"
#include "PaxCampaignFlightHeight.h"
#include "PaxCampaignVisualsActor.h"
#include "PaxGalaxyMapActor.h"
#include "PaxMapPresentation.h"
#include "PaxMaterialLibrary.h"
#include "PaxOrbitCamera.h"
#include "PaxSystemDetail.h"

namespace
{
    const FName Grid(TEXT("HoloGrid")),Frame(TEXT("HoloRim")),Gravity(TEXT("GravityPin"));
    const FName PlanetPins(TEXT("PlanetElevationPins")),ShipPins(TEXT("ShipElevationPins"));
    const FName OwnFootprints(TEXT("HoloOwnFootprints")),HostileFootprints(TEXT("HoloHostileFootprints")),ContactFootprints(TEXT("HoloContactFootprints"));
    const FName SubOrbits(TEXT("PlanetSubOrbits")),GasRings(TEXT("GasRingBands"));
    const FName Rocks0(TEXT("AsteroidArc0")),Rocks1(TEXT("AsteroidArc1")),Rocks2(TEXT("AsteroidArc2"));
    const FName MeshyAsteroidTag(TEXT("Pax.Holo.MeshyAsteroid"));
    const FName Cities(TEXT("ColonyNightLights")),Resources(TEXT("ResourceMarks"));
    const FName Sensors(TEXT("SensorRanges")),Drones(TEXT("MiningDrones")),DroneLights(TEXT("MiningTelemetry"));
    const FName RockNames[]={Rocks0,Rocks1,Rocks2};
    constexpr double TableRadius=6500.;

    void Line(TArray<FTransform>& Into,const FVector& From,const FVector& To,double Width,double Thickness=2.)
    {
        const FVector Delta=To-From;
        if (!Delta.IsNearlyZero())
            Into.Emplace(Delta.Rotation(),(From+To)*.5,FVector(Delta.Size()/100.,Width/100.,Thickness/100.));
    }
    void Ring(TArray<FTransform>& Into,const FVector& Center,double Radius,int32 Segments,double Width,
        const FQuat& Rotation=FQuat::Identity,double Thickness=2.)
    {
        for (int32 Index=0;Index<Segments;++Index)
        {
            const double A=Index*2.*UE_PI/Segments,B=(Index+1)*2.*UE_PI/Segments;
            const FVector From=Center+Rotation.RotateVector(FVector(FMath::Cos(A)*Radius,FMath::Sin(A)*Radius,0));
            const FVector To=Center+Rotation.RotateVector(FVector(FMath::Cos(B)*Radius,FMath::Sin(B)*Radius,0));
            // Preserve the ring plane's normal for the wide gas-band cross section.
            Into.Emplace(FRotationMatrix::MakeFromXZ((To-From).GetSafeNormal(),Rotation.GetAxisZ()).ToQuat(),
                (From+To)*.5,FVector((To-From).Size()/100.,Width/100.,Thickness/100.));
        }
    }
    void Pin(TArray<FTransform>& Into,const FVector& Position,double Width)
    {
        const FVector Foot(Position.X,Position.Y,APaxHoloTableActor::GridElevation);
        Line(Into,Foot,Position,Width,Width);Ring(Into,Foot+FVector(0,0,2),42.,12,Width);
    }
    int32 VisibleCount(const TMap<FName,TObjectPtr<UInstancedStaticMeshComponent>>& Batches,FName Name,bool bActorHidden)
    {
        const auto* Found=Batches.Find(Name);
        return !bActorHidden&&Found&&Found->Get()->IsVisible()?Found->Get()->GetInstanceCount():0;
    }
}

APaxHoloTableActor::APaxHoloTableActor()
{
    bReplicates=false;Tags.Add(TEXT("Pax.HoloTable"));
    TableRoot=CreateDefaultSubobject<USceneComponent>(TEXT("HoloTable"));
    TableRoot->SetMobility(EComponentMobility::Movable);SetRootComponent(TableRoot);
    PrimaryActorTick.bCanEverTick=true;PrimaryActorTick.bTickEvenWhenPaused=true;
    const FName Names[]={FName(TEXT("BodySymbols")),FName(TEXT("ShipSymbols")),Grid,Frame,Gravity,PlanetPins,ShipPins,
        OwnFootprints,HostileFootprints,ContactFootprints,SubOrbits,GasRings,
        Rocks0,Rocks1,Rocks2,Cities,Resources,Sensors,Drones,DroneLights};
    for (FName Name:Names)
    {
        auto* Batch=CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
        Batch->SetupAttachment(TableRoot);Batch->SetMobility(EComponentMobility::Movable);
        Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);Batch->SetGenerateOverlapEvents(false);
        Batch->SetCanEverAffectNavigation(false);Batch->SetCastShadow(false);Batch->SetVisibility(false);
        Batch->ComponentTags.Add(TEXT("Pax.Holo.Decoration"));
        if (Name==SubOrbits) Batch->ComponentTags.Add(TEXT("Pax.Holo.Orbit"));
        if (Name==Resources) Batch->ComponentTags.Add(TEXT("Pax.Holo.Resource"));
        if (Name==Sensors) Batch->ComponentTags.Add(TEXT("Pax.Holo.Sensor"));
        Batches.Add(Name,Batch);
    }
}

void APaxHoloTableActor::BindCampaign(UPaxCampaignSubsystem* InCampaign,APaxGalaxyMapActor* InMap,
    APaxCampaignVisualsActor* InVisuals,UPaxOrbitCameraComponent* InOrbit)
{
    if (Campaign==InCampaign&&Map==InMap&&Visuals==InVisuals&&Orbit==InOrbit) return;
    if (Campaign) {Campaign->OnCampaignChanged.RemoveAll(this);Campaign->OnCampaignReplaced.RemoveAll(this);}
    if (Map) RemoveTickPrerequisiteActor(Map);
    if (Visuals) RemoveTickPrerequisiteActor(Visuals);
    Campaign=InCampaign;Map=InMap;Visuals=InVisuals;Orbit=InOrbit;
    if (Map) AddTickPrerequisiteActor(Map);
    if (Visuals) AddTickPrerequisiteActor(Visuals);
    if (Campaign)
    {
        Campaign->OnCampaignChanged.AddUObject(this,&APaxHoloTableActor::HandleCampaignChanged);
        Campaign->OnCampaignReplaced.AddUObject(this,&APaxHoloTableActor::HandleCampaignReplaced);
    }
    ClearPresentation();RefreshPresentation();
}

void APaxHoloTableActor::ConfigureResources()
{
    // The physical stage uses a quiet cartographic floor. Restore the existing
    // palette when this pooled actor is rebound to an older campaign model.
    auto RefreshGridPalette=[this]()
    {
        if(!bResourcesReady)return;
        const bool Physical=Map&&Map->IsPhysicalSystemModel();
        for(FName Name:{GasRings,Rocks0,Rocks1,Rocks2,Drones})
        {
            auto* Batch=Batches.FindChecked(Name).Get();
            if(bool(Batch->LightingChannels.bChannel0)==Physical||Batch->LightingChannels.bChannel1||bool(Batch->LightingChannels.bChannel2)!=Physical)
                Batch->SetLightingChannels(!Physical,false,Physical);
        }
        auto* Material=Cast<UMaterialInstanceDynamic>(Batches.FindChecked(Grid)->GetMaterial(0));
        if(!Material)return;
        const float Intensity=Physical?1.5f:4.f;
        if(!FMath::IsNearlyEqual(Material->K2_GetScalarParameterValue(TEXT("Intensity")),Intensity))
        {
            Material->SetVectorParameterValue(TEXT("Color"),Physical?FLinearColor(.015f,.10f,.14f):FLinearColor(.025f,.30f,.40f));
            Material->SetScalarParameterValue(TEXT("Intensity"),Intensity);
        }
    };
    if (bResourcesReady) {RefreshGridPalette();return;}
    auto* Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Sphere=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    auto* StarMaster=UPaxMaterialLibrary::LoadMaster(TEXT("M_PaxStar"));
    auto* HullMaster=UPaxMaterialLibrary::LoadMaster(TEXT("M_PaxHull"));
    auto* RockMaster=UPaxMaterialLibrary::LoadMaster(TEXT("M_PaxPlanet"));
#if WITH_EDITOR
    // Submit cold on-demand shaders before constructing MIDs, as in ship presentation.
    if (StarMaster) StarMaster->EnsureIsComplete();
    if (HullMaster) HullMaster->EnsureIsComplete();
    if (RockMaster) RockMaster->EnsureIsComplete();
#endif
    // Calibrated for the shared EV100=3 pipeline; geometry must survive subpixel AA.
    auto* GridMaterial=UPaxMaterialLibrary::CreateStarInstance(this,FLinearColor(.025f,.30f,.40f),4.f);
    auto* CyanMaterial=UPaxMaterialLibrary::CreateStarInstance(this,FLinearColor(.035f,.60f,.80f),5.f);
    auto* PinMaterial=UPaxMaterialLibrary::CreateStarInstance(this,FLinearColor(.04f,.65f,.85f),4.5f);
    auto* AmberMaterial=UPaxMaterialLibrary::CreateStarInstance(this,FLinearColor(.88f,.39f,.085f),1.5f);
    // Rocks were authored with the terrain material. Keep their crater/roughness
    // textures and a restrained holographic fill instead of dark metal panels.
    auto* RingMaterial=UPaxMaterialLibrary::CreatePlanetInstance(this,0);
    AsteroidFallbackMaterial=UPaxMaterialLibrary::CreatePlanetInstance(this,0);
    if (RingMaterial)
    {
        RingMaterial->SetVectorParameterValue(TEXT("ColorA"),FLinearColor(.70f,.61f,.45f));
        RingMaterial->SetVectorParameterValue(TEXT("ColorB"),FLinearColor(.95f,.88f,.72f));
        RingMaterial->SetScalarParameterValue(TEXT("Glow"),2.2f);
    }
    if (AsteroidFallbackMaterial)
    {
        AsteroidFallbackMaterial->SetVectorParameterValue(TEXT("ColorA"),FLinearColor(.38f,.34f,.29f));
        AsteroidFallbackMaterial->SetVectorParameterValue(TEXT("ColorB"),FLinearColor(.72f,.65f,.53f));
        AsteroidFallbackMaterial->SetScalarParameterValue(TEXT("Glow"),1.4f);
    }
    auto* DroneHull=UPaxMaterialLibrary::CreateHullInstance(this,FLinearColor(.38f,.43f,.47f),FLinearColor(.08f,.5f,.64f));
    DroneMaterial=UPaxMaterialLibrary::CreateStarInstance(this,FLinearColor(.15f,.8f,.94f),1.8f);
    for (const auto& Pair:Batches)
    {
        Pair.Value->SetStaticMesh(Cube);Pair.Value->SetMaterial(0,PinMaterial);
        WorkingTransforms.FindOrAdd(Pair.Key).Reserve(Pair.Key==GasRings?1536:Pair.Key==Sensors?1024:512);
    }
    Batches.FindChecked(Grid)->SetMaterial(0,GridMaterial);
    Batches.FindChecked(Frame)->SetMaterial(0,CyanMaterial);
    Batches.FindChecked(Gravity)->SetMaterial(0,CyanMaterial);
    const auto SetFootprintColor=[this](FName Name,PaxMapPresentation::ERelation Relation)
    {
        const auto Tint=PaxMapPresentation::ColorFor(Relation);
        Batches.FindChecked(Name)->SetMaterial(0,UPaxMaterialLibrary::CreateStarInstance(this,
            FLinearColor::FromSRGBColor(FColor(Tint.Red,Tint.Green,Tint.Blue)),2.6f));
    };
    SetFootprintColor(OwnFootprints,PaxMapPresentation::ERelation::Own);
    SetFootprintColor(HostileFootprints,PaxMapPresentation::ERelation::Hostile);
    SetFootprintColor(ContactFootprints,PaxMapPresentation::ERelation::Contact);
    Batches.FindChecked(SubOrbits)->SetMaterial(0,CyanMaterial);
    Batches.FindChecked(GasRings)->SetMaterial(0,RingMaterial);
    Batches.FindChecked(Resources)->SetMaterial(0,AmberMaterial);
    Batches.FindChecked(Sensors)->SetMaterial(0,GridMaterial);
    Batches.FindChecked(Cities)->SetStaticMesh(Sphere);Batches.FindChecked(Cities)->SetMaterial(0,AmberMaterial);
    Batches.FindChecked(DroneLights)->SetStaticMesh(Sphere);Batches.FindChecked(DroneLights)->SetMaterial(0,DroneMaterial);
    auto* DroneMesh=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Pax/Ships/Modules/Industrial/SM_mod_sensor.SM_mod_sensor"));
    Batches.FindChecked(Drones)->SetStaticMesh(DroneMesh);
    if (DroneMesh) for (int32 Slot=0;Slot<FMath::Max(1,DroneMesh->GetStaticMaterials().Num());++Slot)
        Batches.FindChecked(Drones)->SetMaterial(Slot,DroneHull);
    for (int32 Kind=0;Kind<3;++Kind)
    {
        auto* Mesh=UPaxAssetLibrary::LoadAsteroidMesh(Kind);auto* Batch=Batches.FindChecked(RockNames[Kind]).Get();
        Batch->SetStaticMesh(Mesh);
        if (Mesh) for (int32 Slot=0;Slot<FMath::Max(1,Mesh->GetStaticMaterials().Num());++Slot) Batch->SetMaterial(Slot,AsteroidFallbackMaterial);
    }
    PinFeet.Reserve(3);bResourcesReady=true;RefreshGridPalette();
}

void APaxHoloTableActor::SetBeltAsteroidMesh(UStaticMesh* MeshyMesh)
{
    auto* Batch = Batches.FindChecked(Rocks0).Get();
    if (MeshyMesh)
    {
        if (Batch->GetStaticMesh() == MeshyMesh && Batch->ComponentHasTag(MeshyAsteroidTag)) return;
        Batch->EmptyOverrideMaterials();
        Batch->SetStaticMesh(MeshyMesh);
        Batch->ComponentTags.AddUnique(MeshyAsteroidTag);
        return;
    }
    if (Batch->ComponentTags.Remove(MeshyAsteroidTag) == 0) return;

    auto* FallbackMesh = UPaxAssetLibrary::LoadAsteroidMesh(0);
    Batch->SetStaticMesh(FallbackMesh);
    if (FallbackMesh)
    {
        for (int32 Slot = 0; Slot < FallbackMesh->GetStaticMaterials().Num(); ++Slot)
        {
            Batch->SetMaterial(Slot, AsteroidFallbackMaterial);
        }
    }
}

void APaxHoloTableActor::Publish(FName Name,const TArray<FTransform>& Transforms)
{
    auto* Batch=Batches.FindChecked(Name).Get();
    if (Batch->GetInstanceCount()!=Transforms.Num())
    {
        // Only structural changes resize an existing component's instance storage.
        Batch->ClearInstances();if (!Transforms.IsEmpty()) Batch->AddInstances(Transforms,false,false,false);
    }
    else if (!Transforms.IsEmpty()) Batch->BatchUpdateInstancesTransforms(0,Transforms,false,true,true);
}

void APaxHoloTableActor::ClearPresentation()
{
    if (CurrentSystemId>0) ++StructureRevision;
    for (const auto& Pair:Batches) if (Pair.Value->IsVisible()) Pair.Value->SetVisibility(false);
    for (auto& Pair:WorkingTransforms) Pair.Value.Reset();
    AsteroidOrbits.Reset();
    PinFeet.Reset();bHasAsteroidAnchor=false;CurrentSystemId=0;
    PlanetPinCount=ShipPinCount=GasRingCount=SubOrbitCount=0;LastSeconds=-1.;bStateDirty=true;
}

void APaxHoloTableActor::RefreshPresentation()
{
    const int32 Focused=IsValid(Map)?Map->GetFocusedSystemId():0;
    if (IsHidden()||!Campaign||!Campaign->HasActiveGame()||!Campaign->IsNetworkSynchronized()
        ||!Campaign->GetCampaign()->GetState().Setup.bExpandedCatalog||Focused<=0)
    {if (CurrentSystemId>0) ClearPresentation();return;}
    auto* Detail=Map->GetSystemDetail();if (!IsValid(Detail)) {ClearPresentation();return;}
    Detail->SetOrbitLinesVisible(bShowOrbits);
    if (Visuals) Visuals->SetMovementVectorsVisible(bShowVectors);
    ConfigureResources();Detail->RefreshAnimation();ApplyLayerVisibility();
    if(Map->IsPhysicalSystemModel()) {RefreshPhysicalPresentation();return;}
    SetBeltAsteroidMesh(nullptr);
    const auto& Domain=*Campaign->GetCampaign();const auto& State=Domain.GetState();
    FTransform Space=Map->GetActorTransform();Space.SetLocation(Map->FindStarPositionById(Focused));
    const double Seconds=Detail->GetAnimationSeconds();
    const bool bChangedSystem=CurrentSystemId!=Focused;
    const bool bChangedSpace=!Space.Equals(LastMapTransform,.0001);
    if (!bChangedSystem&&!bChangedSpace&&!bStateDirty&&FMath::IsNearlyEqual(Seconds,LastSeconds,1.e-10)) return;
    SetActorTransform(Space);LastMapTransform=Space;LastSeconds=Seconds;
    if (bChangedSystem)
    {
        CurrentSystemId=Focused;++StructureRevision;
        auto& Lines=WorkingTransforms.FindChecked(Grid);Lines.Reset();
        for (int32 Coordinate=-6000;Coordinate<=6000;Coordinate+=400)
        {
            const double Edge=FMath::Sqrt(TableRadius*TableRadius-double(Coordinate)*Coordinate);
            Line(Lines,FVector(Coordinate,-Edge,GridElevation),FVector(Coordinate,Edge,GridElevation),Coordinate==0?18.:12.);
            Line(Lines,FVector(-Edge,Coordinate,GridElevation),FVector(Edge,Coordinate,GridElevation),Coordinate==0?18.:12.);
        }
        Publish(Grid,Lines);
        auto& Rim=WorkingTransforms.FindChecked(Frame);Rim.Reset();
        Ring(Rim,FVector(0,0,GridElevation),TableRadius,128,14.);
        Ring(Rim,FVector(0,0,GridElevation+2),200.,32,10.);
        Publish(Frame,Rim);
        auto& Beam=WorkingTransforms.FindChecked(Gravity);Beam.Reset();
        Line(Beam,FVector(0,0,GridElevation),FVector(0,0,-980.),12.,12.);
        Ring(Beam,FVector(0,0,GridElevation+3),50.,16,10.);Ring(Beam,FVector(0,0,GridElevation+3),90.,24,8.);
        Publish(Gravity,Beam);
    }
    for (const FName Name:{PlanetPins,ShipPins,OwnFootprints,HostileFootprints,ContactFootprints,SubOrbits,GasRings,Cities,Resources,Sensors,Drones,DroneLights,Rocks0,Rocks1,Rocks2})
        WorkingTransforms.FindChecked(Name).Reset();
    auto& PlanetLines=WorkingTransforms.FindChecked(PlanetPins);auto& ShipLines=WorkingTransforms.FindChecked(ShipPins);
    auto& SubLines=WorkingTransforms.FindChecked(SubOrbits);auto& GasLines=WorkingTransforms.FindChecked(GasRings);
    auto& CityPoints=WorkingTransforms.FindChecked(Cities);auto& Marks=WorkingTransforms.FindChecked(Resources);
    auto& SensorLines=WorkingTransforms.FindChecked(Sensors);
    PlanetPinCount=ShipPinCount=GasRingCount=SubOrbitCount=0;PinFeet.Reset();
    const double WorldScale=Space.GetScale3D().GetMax();
    int32 MiningInstallations=0;
    for (const auto& Planet:State.Planets)
    {
        if (Planet.SystemId!=Focused||Planet.bDestroyed) continue;
        FTransform Surface;double WorldRadius=0.;
        if (!Detail->GetPlanetSurfaceFrame(Planet.Id,Surface,WorldRadius)) continue;
        const FVector Position=Space.InverseTransformPosition(Surface.GetLocation());
        const double Radius=WorldRadius/FMath::Max(WorldScale,.0001);
        ++PlanetPinCount;Pin(PlanetLines,Position,10.);
        PinFeet.Add(Planet.Id,Space.TransformPosition(FVector(Position.X,Position.Y,GridElevation)));
        if (Planet.OreReserve>0)
        {
            const FVector Mark(Position.X+65.,Position.Y,GridElevation+5.);
            for (int32 Edge=0;Edge<3;++Edge)
            {
                const double A=Edge*2.*UE_PI/3.,B=(Edge+1)*2.*UE_PI/3.;
                Line(Marks,Mark+FVector(FMath::Cos(A),FMath::Sin(A),0)*24.,Mark+FVector(FMath::Cos(B),FMath::Sin(B),0)*24.,8.);
            }
        }
        if (Planet.TypeId==2)
        {
            ++GasRingCount;
            const FQuat Tilt=FRotator(0.,Focused*17.+Planet.OrbitIndex*29.,24.).Quaternion();
            for (int32 Band=0;Band<4;++Band)
                Ring(GasLines,Position,Radius*(1.22+Band*.15),128,Radius*(Band==2?.055:.105),Tilt,1.8);
        }
        bool bSubOrbit=false;double SubRadius=Radius+126.;
        for (const auto& Building:Planet.Buildings)
        {
            const auto* Definition=FPaxResearchCatalog::Building(Building.TypeId);
            if (!Definition||Building.Level<=0) continue;
            if (Definition->Scope==EPaxResearchBuildingScope::Orbital) bSubOrbit=true;
            if (Definition->Key!="sb_bergbau_2"&&Definition->Key.find("bergbau")!=std::string::npos&&Definition->Scope!=EPaxResearchBuildingScope::Planet)
                MiningInstallations+=FMath::Clamp(Building.Level,0,6);
        }
        // One readable secondary guide per planet, never a marker for an unfinished job.
        if (bSubOrbit)
        {
            const double StarGap=Position.Size2D()-990.;SubRadius=FMath::Max(Radius+40.,FMath::Min(SubRadius,StarGap));
            Ring(SubLines,Position,SubRadius,72,8.);++SubOrbitCount;
        }
        bool bFleetOrbit=false;
        for (const auto& Ship:State.Ships)
        {
            if (Ship.SystemId!=Focused||Ship.Hull<=0||Ship.TransitTicks>0||Ship.BattleId>0) continue;
            if (Ship.NavigationPlanetId!=Planet.Id||!Ship.bNavigationArrived) continue;
            bFleetOrbit=true;break;
        }
        if (bFleetOrbit)
        {
            for (int32 Segment=0;Segment<96;++Segment)
            {
                const double A=Segment*2.*UE_PI/96.,B=(Segment+1)*2.*UE_PI/96.;
                FVector From=Position+FVector(FMath::Cos(A)*900.,FMath::Sin(A)*900.,0.);
                FVector To=Position+FVector(FMath::Cos(B)*900.,FMath::Sin(B)*900.,0.);
                From.Z=PaxCampaignFlightHeight::ForExpanded(From.X,From.Y);
                To.Z=PaxCampaignFlightHeight::ForExpanded(To.X,To.Y);
                Line(SubLines,From,To,8.);
            }
            ++SubOrbitCount;
        }
        if (Planet.OwnerEmpireId<0||Planet.Population<=0||Planet.TypeId==2) continue;
        const FVector SunDirection=(Space.GetLocation()-Surface.GetLocation()).GetSafeNormal();
        const int32 Clusters=FMath::Clamp(4+Planet.Population/4,4,12);
        for (int32 Cluster=0;Cluster<Clusters;++Cluster)
        {
            const double Z=-.75+1.5*FMath::Frac((Cluster+Planet.Id*.07)*.61803398875);
            const double Angle=Cluster*2.399963229728653+Planet.Id*.31;
            const double R=FMath::Sqrt(FMath::Max(0.,1.-Z*Z));
            const FVector Center(R*FMath::Cos(Angle),R*FMath::Sin(Angle),Z);
            for (int32 Point=0;Point<4;++Point)
            {
                const FVector Normal=(Center+FVector(FMath::Sin(Point*2.7)*.035,FMath::Cos(Point*1.8)*.035,(Point-1.5)*.019)).GetSafeNormal();
                const FVector WorldNormal=Surface.GetRotation().RotateVector(Normal);
                if (FVector::DotProduct(WorldNormal,SunDirection)>=-.12) continue;
                const FVector WorldPoint=Surface.GetLocation()+WorldNormal*(WorldRadius+1.8*WorldScale);
                const double DotRadius=2.2+(Point%2)*1.1;
                CityPoints.Emplace(FQuat::Identity,Space.InverseTransformPosition(WorldPoint),FVector(DotRadius/50.));
            }
        }
    }
    int32 VisibleShips=0,SensorCount=0;
    for (const auto& Ship:State.Ships)
    {
        if (Ship.SystemId!=Focused||Ship.Hull<=0||Ship.TransitTicks>0||Ship.BattleId>0||VisibleShips>=64) continue;
        FVector WorldPosition;if (!Visuals||!Visuals->GetShipWorldPosition(Ship.Id,WorldPosition)) continue;
        ++VisibleShips;++ShipPinCount;const FVector Local=Space.InverseTransformPosition(WorldPosition);Pin(ShipLines,Local,10.);
        if (bShowSensors&&Ship.OwnerEmpireId==Campaign->GetPlayerEmpireId()&&SensorCount<16)
        {
            const double Range=double(Domain.GetShipSensorRange(Ship.Id));
            if (Range>0) {Ring(SensorLines,FVector(Local.X,Local.Y,GridElevation+4.),Range,64,8.);++SensorCount;}
        }
    }
    const double ArcAngle=Focused*.31+Seconds*.006;
    AsteroidAnchor=Space.TransformPosition(FVector(FMath::Cos(ArcAngle)*5200.,FMath::Sin(ArcAngle)*5200.,110.));
    bHasAsteroidAnchor=true;Pin(PlanetLines,Space.InverseTransformPosition(AsteroidAnchor),10.);
    for (int32 Kind=0;Kind<3;++Kind)
    {
        const UStaticMesh* Mesh=Batches.FindChecked(RockNames[Kind])->GetStaticMesh();if (!Mesh) continue;
        auto& Rocks=WorkingTransforms.FindChecked(RockNames[Kind]);
        const double BaseScale=1./FMath::Max(1.,double(Mesh->GetBounds().BoxExtent.GetMax()));
        for (int32 Index=0;Index<AsteroidCapacity/3;++Index)
        {
            const int32 Ordinal=Index*3+Kind;
            const double Jitter=FMath::Frac((Ordinal+1)*.61803398875),A=ArcAngle+(double(Ordinal)/(AsteroidCapacity-1)-.5)*1.65;
            const double Radius=5050.+Jitter*340.;
            Rocks.Emplace(FRotator(Ordinal*31.+Seconds*1.7,Kind*47.+Seconds*2.1,Ordinal*19.),
                FVector(FMath::Cos(A)*Radius,FMath::Sin(A)*Radius,45.+130.*FMath::Sin(Ordinal*2.4)),FVector(BaseScale*(24.+Jitter*43.)));
        }
    }
    const int32 DroneCount=FMath::Min(12,MiningInstallations*2);
    auto& DronePoses=WorkingTransforms.FindChecked(Drones);auto& Lights=WorkingTransforms.FindChecked(DroneLights);
    const UStaticMesh* DroneMesh=Batches.FindChecked(Drones)->GetStaticMesh();
    const double DroneScale=DroneMesh?30./FMath::Max(1.,double(DroneMesh->GetBounds().BoxExtent.GetMax()*2.)):0.;
    if (DroneMesh) for (int32 Index=0;Index<DroneCount;++Index)
    {
        const double A=ArcAngle-.65+(Index+.5)/FMath::Max(1,DroneCount)*1.3+.015*FMath::Sin(Seconds*.3+Index);
        const FVector Position(FMath::Cos(A)*5230.,FMath::Sin(A)*5230.,220.+25.*FMath::Sin(Seconds*.8+Index));
        DronePoses.Emplace(FRotator(0,FMath::RadiansToDegrees(A)+90.,0),Position,FVector(DroneScale));
        if (FMath::Sin(Seconds*2.3+Index*1.7)>-.3) Lights.Emplace(FQuat::Identity,Position+FVector(0,0,13),FVector(.07));
    }
    if (DroneMaterial) DroneMaterial->SetScalarParameterValue(TEXT("Intensity"),1.4f+.5f*float(FMath::Sin(Seconds*2.3)));
    for (const FName Name:{PlanetPins,ShipPins,OwnFootprints,HostileFootprints,ContactFootprints,SubOrbits,GasRings,Cities,Resources,Sensors,Drones,DroneLights,Rocks0,Rocks1,Rocks2})
        Publish(Name,WorkingTransforms.FindChecked(Name));
    bStateDirty=false;ApplyLayerVisibility();
}

void APaxHoloTableActor::ApplyLayerVisibility()
{
    const bool ShowGuides=!Map||Map->ShouldShowSystemGuides();
    for (const auto& Pair:Batches)
    {
        const auto* Transforms=WorkingTransforms.Find(Pair.Key);
        // A retained instance buffer can belong to the previous campaign model.
        bool bVisible=CurrentSystemId>0&&Transforms&&!Transforms->IsEmpty()
            &&Pair.Value->GetInstanceCount()>0&&Pair.Value->GetStaticMesh()!=nullptr;
        if (Pair.Key==SubOrbits) bVisible&=bShowOrbits;
        if (Pair.Key==Resources) bVisible&=bShowResources;
        if (Pair.Key==Sensors) bVisible&=bShowSensors;
        if(!ShowGuides&&(Pair.Key==Grid||Pair.Key==Frame||Pair.Key==Gravity||Pair.Key==PlanetPins||Pair.Key==ShipPins
            ||Pair.Key==OwnFootprints||Pair.Key==HostileFootprints||Pair.Key==ContactFootprints
            ||Pair.Key==SubOrbits||Pair.Key==Sensors||Pair.Key==Resources))bVisible=false;
        if (Pair.Value->IsVisible()!=bVisible) Pair.Value->SetVisibility(bVisible);
    }
}
void APaxHoloTableActor::SetLayers(bool bOrbits,bool bResources,bool bSensors,bool bVectors)
{
    const bool bSensorsChanged=bShowSensors!=bSensors;
    bShowOrbits=bOrbits;bShowResources=bResources;bShowSensors=bSensors;bShowVectors=bVectors;
    if (bSensorsChanged) bStateDirty=true;
    if (Map&&Map->GetSystemDetail()) Map->GetSystemDetail()->SetOrbitLinesVisible(bShowOrbits);
    if (Visuals) Visuals->SetMovementVectorsVisible(bShowVectors);
    ApplyLayerVisibility();
}
int32 APaxHoloTableActor::GetGridLineCount() const {return VisibleCount(Batches,Grid,IsHidden());}
int32 APaxHoloTableActor::GetAsteroidCount() const
{int32 Count=0;for (FName Name:RockNames) Count+=VisibleCount(Batches,Name,IsHidden());return Count;}
int32 APaxHoloTableActor::GetCityLightCount() const {return VisibleCount(Batches,Cities,IsHidden());}
bool APaxHoloTableActor::GetPlanetPinFoot(int32 PlanetId,FVector& OutWorld) const
{OutWorld=FVector::ZeroVector;const auto* Found=PinFeet.Find(PlanetId);if (IsHidden()||CurrentSystemId<=0||!Found) return false;OutWorld=*Found;return true;}
bool APaxHoloTableActor::GetAsteroidAnchor(FVector& OutWorld) const
{OutWorld=FVector::ZeroVector;if (IsHidden()||CurrentSystemId<=0||!bHasAsteroidAnchor) return false;OutWorld=AsteroidAnchor;return true;}
void APaxHoloTableActor::HandleCampaignChanged() {bStateDirty=true;}
void APaxHoloTableActor::HandleCampaignReplaced() {ClearPresentation();}
void APaxHoloTableActor::Tick(float DeltaSeconds) {Super::Tick(DeltaSeconds);if (!IsHidden()) RefreshPresentation();}
void APaxHoloTableActor::EndPlay(const EEndPlayReason::Type Reason)
{
    if (Campaign) {Campaign->OnCampaignChanged.RemoveAll(this);Campaign->OnCampaignReplaced.RemoveAll(this);}
    Super::EndPlay(Reason);
}
