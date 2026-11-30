#include "PaxSystemDetail.h"
#include "PaxSolarAppearance.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Camera/CameraComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PaxAssetLibrary.h"
#include "PaxCampaignSubsystem.h"
#include "PaxMaterialLibrary.h"
#include "PaxGalaxyMapActor.h"

namespace
{
    uint64 PlanetSignature(const UPaxCampaignSubsystem* Session,int32 SystemId)
    {
        uint64 Value=1469598103934665603ull;
        if (!Session||!Session->HasActiveGame()) {return Value;}
        for (const auto& System:Session->GetCampaign()->GetState().Systems) {if (System.Id==SystemId) {Value^=uint64(System.NebulaDensity);Value*=1099511628211ull;break;}}
        for (const auto& Planet:Session->GetCampaign()->GetState().Planets)
        {
            if (Planet.SystemId!=SystemId) {continue;}
            for (uint64 Part:{uint64(Planet.Id),uint64(Planet.TypeId),uint64(Planet.bDestroyed)}) {Value^=Part;Value*=1099511628211ull;}
        }
        return Value;
    }
}

APaxSystemDetailActor::APaxSystemDetailActor()
{
    Root=CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    Root->SetMobility(EComponentMobility::Movable); SetRootComponent(Root);
    PlanetsComponent=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("PlanetsLegacy"));
    PlanetsComponent->SetupAttachment(Root); PlanetsComponent->SetVisibility(false);
    PlanetsComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    OrbitLines=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("OrbitLines"));
    OrbitLines->SetupAttachment(Root); OrbitLines->SetMobility(EComponentMobility::Movable);
    OrbitLines->SetCollisionEnabled(ECollisionEnabled::NoCollision); OrbitLines->SetCastShadow(false);
    HabitableZone=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("HabitableZone"));
    HabitableZone->SetupAttachment(Root);HabitableZone->SetMobility(EComponentMobility::Movable);
    HabitableZone->SetCollisionEnabled(ECollisionEnabled::NoCollision);HabitableZone->SetGenerateOverlapEvents(false);
    HabitableZone->SetCastShadow(false);HabitableZone->SetCanEverAffectNavigation(false);
    Corona=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("StarCorona"));
    Corona->SetupAttachment(Root); Corona->SetMobility(EComponentMobility::Movable);
    Corona->SetCollisionEnabled(ECollisionEnabled::NoCollision); Corona->SetCastShadow(false);
    Corona->SetCanEverAffectNavigation(false);
    LocalPhotosphere=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("LocalPhotosphere"));
    LocalPhotosphere->SetupAttachment(Root);LocalPhotosphere->SetMobility(EComponentMobility::Movable);
    LocalPhotosphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);LocalPhotosphere->SetGenerateOverlapEvents(false);
    LocalPhotosphere->SetCollisionResponseToAllChannels(ECR_Ignore);LocalPhotosphere->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
    LocalPhotosphere->SetCastShadow(false);LocalPhotosphere->SetCanEverAffectNavigation(false);LocalPhotosphere->SetVisibility(false);
    StarLight=CreateDefaultSubobject<UPointLightComponent>(TEXT("LocalStarLight"));
    OriginalStarLightUnits=uint8(StarLight->IntensityUnits);bOriginalStarInverseSquare=StarLight->bUseInverseSquaredFalloff;
    StarLight->SetupAttachment(Root); StarLight->SetMobility(EComponentMobility::Movable);
    StarLight->SetLightColor(FLinearColor(1.f,.64f,.34f)); StarLight->SetIntensity(12000.f);
    StarLight->SetAttenuationRadius(6500.f); StarLight->SetSourceRadius(400.f);
    StarLight->SetCastShadows(false); StarLight->SetVolumetricScatteringIntensity(0.f);
    PrimaryActorTick.bCanEverTick=true; PrimaryActorTick.bTickEvenWhenPaused=true;
}

void APaxSystemDetailActor::BuildPlanets(int32 SystemId,const FVector& StarPosition)
{
    for(const auto& Pair:ImportedPlanetRings)if(Pair.Value)Pair.Value->DestroyComponent();
    ImportedPlanetRings.Reset();ImportedStellarMaterials.Reset();
    LocalPhotosphere->EmptyOverrideMaterials();
    for (UStaticMeshComponent* Mesh:SurfaceMeshes) { if (Mesh) { Mesh->DestroyComponent(); } }
    for (UStaticMeshComponent* Mesh:ShellMeshes) { if (Mesh) { Mesh->DestroyComponent(); } }
    for (UInstancedStaticMeshComponent* Belt:AsteroidBelts) { if (Belt) { Belt->DestroyComponent(); } }
    if (Station) { Station->DestroyComponent(); Station=nullptr; }
    if (NebulaPlane) {NebulaPlane->DestroyComponent();NebulaPlane=nullptr;}
    SurfaceMeshes.Reset(); ShellMeshes.Reset(); PlanetMaterials.Reset(); SurfacePlanetIds.Reset();
    SurfaceOrbitIndices.Reset(); ShellOrbitIndices.Reset(); ShellSpinMultipliers.Reset(); AsteroidBelts.Reset();
    PlanetPositions.Reset(); PlanetOrbitRadii.Reset(); OrbitLines->ClearInstances(); Corona->ClearInstances();
    CurrentSystemId=SystemId; LastAnimationSeconds=-1.; SetActorLocation(StarPosition);
    PlanetStructureSignature=PlanetSignature(Campaign,SystemId);
    bPhysicalPresentation=Campaign&&Campaign->HasActiveGame()&&Campaign->GetCampaign()->HasPhysicalSystem(SystemId);
    HabitableZone->ClearInstances();HabitableZoneRadii=FVector2D::ZeroVector;PhysicalPlanetIds.Reset();
    PhysicalOrbitTransforms.Reset();PhysicalZoneTransforms.Reset();bPhysicalCameraValid=false;
    if(bPhysicalPresentation) {BuildPhysicalScene(SystemId);return;}
    StarLight->SetLightingChannels(true,false,false);StarLight->SetIntensityUnits(ELightUnits(OriginalStarLightUnits));
    StarLight->SetUseInverseSquaredFalloff(bOriginalStarInverseSquare);StarLight->SetAttenuationRadius(6500.f);StarLight->SetSourceRadius(400.f);
    const bool Expanded=Campaign&&Campaign->HasActiveGame()&&Campaign->GetCampaign()->GetState().Setup.bExpandedCatalog;
    LocalPhotosphere->ClearInstances();PhotosphereMaterial=nullptr;
    LocalPhotosphere->SetVisibility(Expanded);LocalPhotosphere->SetCollisionEnabled(Expanded?ECollisionEnabled::QueryOnly:ECollisionEnabled::NoCollision);
    if (Expanded)
    {
        UStaticMesh* Sphere=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
        LocalPhotosphere->SetStaticMesh(Sphere);
        const int32 Seed=Campaign->GetCampaign()->GetState().Setup.Seed;
        LocalPhotosphere->InstancingRandomSeed=PaxSolarAppearance::NormalizeSeed(Seed);LocalPhotosphere->AdditionalRandomSeeds.Reset();
        if (UMaterialInterface* Master=UPaxMaterialLibrary::LoadMaster(TEXT("M_PaxSolarSurface")))
        {
#if WITH_EDITOR
            Master->EnsureIsComplete();
#endif
            PhotosphereMaterial=UMaterialInstanceDynamic::Create(Master,this);
            // The isolated pool has one instance, whose random stream starts at
            // index zero. Offset its scalar so it keeps this system's spectrum.
            PhotosphereMaterial->SetScalarParameterValue(TEXT("Spectrum"),.5f+PaxSolarAppearance::Spectrum(Seed,SystemId)-PaxSolarAppearance::Spectrum(Seed,1));
            PhotosphereMaterial->SetScalarParameterValue(TEXT("Brightness"),24.f);
            PhotosphereMaterial->SetScalarParameterValue(TEXT("SimTime"),float(GetAnimationSeconds()));
            LocalPhotosphere->SetMaterial(0,PhotosphereMaterial);
        }
        if (Sphere) {LocalPhotosphere->AddInstance(FTransform(FQuat::Identity,FVector::ZeroVector,FVector(950./FMath::Max(1.,double(Sphere->GetBounds().BoxExtent.GetMax())))));}
    }
    StarLight->SetSourceRadius(Expanded?950.f:400.f);
    UStaticMesh* Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    OrbitLines->SetStaticMesh(Cube);
    OrbitLines->SetMaterial(0,UPaxMaterialLibrary::CreateStarInstance(this,Expanded?FLinearColor(.035f,.50f,.70f):FLinearColor(.06f,.18f,.24f),Expanded?5.f:1.6f));
    Corona->SetStaticMesh(Expanded ? LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Plane.Plane")):Cube);
    CoronaMaterial=nullptr;
    if (Expanded)
    {
        if (UMaterialInterface* Master=UPaxMaterialLibrary::LoadMaster(TEXT("M_PaxSolarHalo")))
        {
#if WITH_EDITOR
            Master->EnsureIsComplete();
#endif
            CoronaMaterial=UMaterialInstanceDynamic::Create(Master,this);
            // Match the map's seeded PerInstanceRandom stream (system IDs are
            // stable and 1-based), rather than inventing a second star palette.
            const int32 Seed=Campaign->GetCampaign()->GetState().Setup.Seed;
            if (CoronaMaterial)
            {
                CoronaMaterial->SetScalarParameterValue(TEXT("Spectrum"),PaxSolarAppearance::Spectrum(Seed,SystemId));
                CoronaMaterial->SetScalarParameterValue(TEXT("Brightness"),3.5f);
                CoronaMaterial->SetScalarParameterValue(TEXT("SimTime"),float(GetAnimationSeconds()));
            }
        }
    }
    else {CoronaMaterial=UPaxMaterialLibrary::CreateStarInstance(this,FLinearColor(1.f,.39f,.08f),2.5f);}
    Corona->SetMaterial(0,CoronaMaterial);
    auto AddMesh=[&](const FString& Name,UStaticMesh* Mesh,UMaterialInterface* Material,float Scale)
    {
        UStaticMeshComponent* Component=NewObject<UStaticMeshComponent>(this,*Name);
        Component->SetupAttachment(Root); Component->SetMobility(EComponentMobility::Movable);
        Component->SetCollisionEnabled(ECollisionEnabled::NoCollision); Component->SetGenerateOverlapEvents(false);
        Component->SetStaticMesh(Mesh); Component->SetCanEverAffectNavigation(false);
        const int32 Slots=Mesh ? FMath::Max(1,Mesh->GetStaticMaterials().Num()):1;
        for (int32 Slot=0;Slot<Slots;++Slot) { Component->SetMaterial(Slot,Material); }
        Component->RegisterComponent(); Component->SetRelativeScale3D(FVector(Scale)); return Component;
    };
    for (int32 Index=0;Index<PlanetCount;++Index)
    {
        const float Radius=BaseOrbitRadius*(Index+1);
        PlanetOrbitRadii.Add(Radius); PlanetPositions.Add(FVector::ZeroVector);
        const int32 PlanetId=SystemId*10+Index+1;
        const FPaxCampaignPlanet* Planet=Campaign && Campaign->HasActiveGame() ? Campaign->GetCampaign()->FindPlanet(PlanetId):nullptr;
        if (Planet&&Planet->bDestroyed) {continue;}
        const int32 Type=Planet ? Planet->TypeId:FMath::Abs(SystemId+Index)%3;
        UStaticMesh* Mesh=UPaxAssetLibrary::LoadPlanetMesh(Type);
        UMaterialInstanceDynamic* Material=UPaxMaterialLibrary::CreatePlanetInstance(this,Type);
        PlanetMaterials.Add(Material);
        if (Mesh)
        {
            const float Scale=(Type==2 ? 430.f:260.f)/FMath::Max(1.f,Mesh->GetBounds().BoxExtent.GetMax());
            UStaticMeshComponent* Surface=AddMesh(FString::Printf(TEXT("Planet%d"),Index),Mesh,Material,Scale);
            SurfaceMeshes.Add(Surface); SurfacePlanetIds.Add(PlanetId); SurfaceOrbitIndices.Add(Index);
            if (Planet)
            {
                Surface->SetCollisionResponseToAllChannels(ECR_Ignore);
                Surface->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
                Surface->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
            }
            if (Type==1)
            {
                if (UMaterialInterface* Atmosphere=UPaxMaterialLibrary::LoadMaster(TEXT("M_PaxAtmosphere")))
                {
                    UMaterialInstanceDynamic* MID=UMaterialInstanceDynamic::Create(Atmosphere,this);
                    MID->SetVectorParameterValue(TEXT("Color"),FLinearColor(.12f,.42f,1.f)); MID->SetScalarParameterValue(TEXT("Density"),.65f);
                    UStaticMeshComponent* Shell=AddMesh(FString::Printf(TEXT("Atmosphere%d"),Index),Mesh,MID,Scale*1.04f);
                    Shell->SetCastShadow(false); ShellMeshes.Add(Shell); ShellOrbitIndices.Add(Index); ShellSpinMultipliers.Add(1.f);
                }
                if (UMaterialInterface* Clouds=UPaxMaterialLibrary::LoadMaster(TEXT("M_PaxClouds")))
                {
                    UMaterialInstanceDynamic* MID=UMaterialInstanceDynamic::Create(Clouds,this);
                    MID->SetScalarParameterValue(TEXT("Density"),.38f);
                    // Shader wall-time is disabled; differential cloud rotation follows the campaign clock.
                    MID->SetScalarParameterValue(TEXT("Speed"),0.f);
                    UStaticMeshComponent* Shell=AddMesh(FString::Printf(TEXT("Clouds%d"),Index),Mesh,MID,Scale*1.012f);
                    Shell->SetCastShadow(false); ShellMeshes.Add(Shell); ShellOrbitIndices.Add(Index); ShellSpinMultipliers.Add(1.23f);
                }
            }
        }
        for (int32 Segment=0;Segment<96;++Segment)
        {
            const double A=2.*UE_PI*Segment/96.,B=2.*UE_PI*(Segment+1)/96.;
            const FVector From(Radius*FMath::Cos(A),Radius*FMath::Sin(A),-20.);
            const FVector To(Radius*FMath::Cos(B),Radius*FMath::Sin(B),-20.);
            OrbitLines->AddInstance(FTransform((To-From).Rotation(),(From+To)*.5,FVector((To-From).Size()/100.,Expanded?.11:.065,.04)));
        }
    }
    // Existing project-authored decoration, bounded to one station, twelve rocks and one shadowless light.
    if (!Expanded)
    {
        if (UStaticMesh* Mesh=UPaxAssetLibrary::LoadStationMesh())
        {
            const float Scale=900.f/FMath::Max(1.f,Mesh->GetBounds().BoxExtent.GetMax()*2.f);
            Station=AddMesh(TEXT("SystemStation"),Mesh,UPaxMaterialLibrary::CreateHullInstance(this,
                FLinearColor(.62f,.67f,.74f),FLinearColor(.15f,.65f,1.f)),Scale);
        }
    }
    for (int32 Kind=0;Kind<3;++Kind)
    {
        UStaticMesh* Mesh=UPaxAssetLibrary::LoadAsteroidMesh(Kind); if (!Mesh) { continue; }
        UInstancedStaticMeshComponent* Belt=NewObject<UInstancedStaticMeshComponent>(this);
        Belt->SetupAttachment(Root); Belt->SetMobility(EComponentMobility::Movable); Belt->SetStaticMesh(Mesh);
        Belt->SetCollisionEnabled(ECollisionEnabled::NoCollision); Belt->SetCastShadow(false); Belt->SetCanEverAffectNavigation(false);
        UMaterialInstanceDynamic* MID=UPaxMaterialLibrary::CreateHullInstance(this,FLinearColor(.28f,.24f,.21f),FLinearColor::Black);
        for (int32 Slot=0;Slot<FMath::Max(1,Mesh->GetStaticMaterials().Num());++Slot) { Belt->SetMaterial(Slot,MID); }
        Belt->RegisterComponent(); for (int32 Index=0;Index<4;++Index) { Belt->AddInstance(FTransform::Identity); }
        AsteroidBelts.Add(Belt);
    }
    if (Expanded)
    {
        // One view-facing soft annulus avoids cross-shaped additive bands.
        Corona->AddInstance(FTransform(FRotator::ZeroRotator,FVector::ZeroVector,FVector(36.,36.,1.)));
    }
    else for (int32 Ray=0;Ray<18;++Ray)
    {
        const double A=Ray*2.*UE_PI/18.;
        const FVector Direction(FMath::Cos(A),FMath::Sin(A),.12*FMath::Sin(A*3.));
        Corona->AddInstance(FTransform(Direction.Rotation(),Direction*470.,FVector(2.1+.55*FMath::Sin(Ray*2.3),.12,.12)));
    }
    if (Expanded)
    {
        int32 Density=0;
        for (const auto& System:Campaign->GetCampaign()->GetState().Systems) {if (System.Id==SystemId) {Density=FMath::Clamp(System.NebulaDensity,0,100);break;}}
        if (Density>0)
        {
            UStaticMesh* Plane=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Plane.Plane"));
            UMaterialInstanceDynamic* Mist=UPaxMaterialLibrary::CreateNebulaInstance(this,FLinearColor(.035f,.10f,.18f),Density*.003f);
            if (Plane&&Mist)
            {
                Mist->SetScalarParameterValue(TEXT("Speed"),0.f);
                NebulaPlane=NewObject<UStaticMeshComponent>(this,TEXT("LocalSystemNebula"));
                NebulaPlane->SetupAttachment(Root);NebulaPlane->SetMobility(EComponentMobility::Movable);
                NebulaPlane->SetStaticMesh(Plane);NebulaPlane->SetMaterial(0,Mist);
                NebulaPlane->SetCollisionEnabled(ECollisionEnabled::NoCollision);NebulaPlane->SetCastShadow(false);NebulaPlane->SetCanEverAffectNavigation(false);
                NebulaPlane->ComponentTags.Add(TEXT("Pax.SystemNebula"));NebulaPlane->SetTranslucentSortPriority(-10);
                NebulaPlane->RegisterComponent();NebulaPlane->SetRelativeLocation(FVector(0,0,-520));NebulaPlane->SetRelativeScale3D(FVector(150,150,1));
            }
        }
    }
    RefreshAnimation();
}

double APaxSystemDetailActor::GetAnimationSeconds() const
{
    return Campaign && Campaign->HasActiveGame()
        ? Campaign->GetCampaign()->GetState().Tick*FPaxCampaign::TickSeconds+Campaign->GetClockRemainder():0.;
}
void APaxSystemDetailActor::RefreshAnimation()
{
    const bool Expanded=Campaign&&Campaign->HasActiveGame()&&Campaign->GetCampaign()->GetState().Setup.bExpandedCatalog;
    if (Expanded&&GetWorld())
    {
        if (const auto* PC=GetWorld()->GetFirstPlayerController())
        {
            FVector ViewLocation;FRotator ViewRotation;
            const auto* ViewTarget=PC->GetViewTarget();
            const auto* Camera=ViewTarget?ViewTarget->FindComponentByClass<UCameraComponent>():nullptr;
            if (Camera) {ViewRotation=Camera->GetComponentRotation();}
            else {PC->GetPlayerViewPoint(ViewLocation,ViewRotation);}
            const FQuat Facing=FRotationMatrix::MakeFromZ(-ViewRotation.Vector()).ToQuat();
            if (!Corona->GetComponentQuat().Equals(Facing,1.e-5f)) {Corona->SetWorldRotation(Facing);}
        }
    }
    if(bPhysicalPresentation) {RefreshPhysicalAnimation();return;}
    const double Seconds=GetAnimationSeconds();
    if (FMath::IsNearlyEqual(Seconds,LastAnimationSeconds,1.e-10)) { return; }
    LastAnimationSeconds=Seconds;
    if (PhotosphereMaterial) {PhotosphereMaterial->SetScalarParameterValue(TEXT("SimTime"),float(Seconds));}
    const double Fraction=Campaign ? FMath::Clamp(Campaign->GetClockRemainder()/FPaxCampaign::TickSeconds,0.,.999999):0.;
    TArray<FVector> Locals; Locals.Reserve(PlanetCount);
    for (int32 Index=0;Index<PlanetCount;++Index)
    {
        FVector Local;
        if (Campaign && Campaign->HasActiveGame())
        {
            const FPaxCampaignPoint Point=Campaign->GetCampaign()->GetPlanetLocalPosition(CurrentSystemId*10+Index+1,Fraction);
            Local=FVector(Point.X,Point.Y,0.);
        }
        else
        {
            const double Angle=.7*(CurrentSystemId%16)+Index*2.1;
            Local=FVector(FMath::Cos(Angle),FMath::Sin(Angle),0.)*BaseOrbitRadius*(Index+1);
        }
        Locals.Add(Local);
        if (PlanetPositions.IsValidIndex(Index)) { PlanetPositions[Index]=GetActorTransform().TransformPosition(Local); }
    }
    for (int32 Index=0;Index<SurfaceMeshes.Num();++Index)
    {
        const int32 Orbit=SurfaceOrbitIndices[Index]; SurfaceMeshes[Index]->SetRelativeLocation(Locals[Orbit]);
        const FQuat Tilt(FVector::YAxisVector,FMath::DegreesToRadians(12.+Orbit*5.));
        const FQuat Spin(FVector::UpVector,FMath::DegreesToRadians(FMath::Fmod(Seconds*(6.5-Orbit*1.2)+CurrentSystemId*17.,360.)));
        SurfaceMeshes[Index]->SetRelativeRotation(Tilt*Spin);
    }
    for (int32 Index=0;Index<ShellMeshes.Num();++Index)
    {
        const int32 Orbit=ShellOrbitIndices[Index]; ShellMeshes[Index]->SetRelativeLocation(Locals[Orbit]);
        const FQuat Tilt(FVector::YAxisVector,FMath::DegreesToRadians(12.+Orbit*5.));
        const FQuat Spin(FVector::UpVector,FMath::DegreesToRadians(FMath::Fmod(Seconds*(6.5-Orbit*1.2)*ShellSpinMultipliers[Index]+CurrentSystemId*17.,360.)));
        ShellMeshes[Index]->SetRelativeRotation(Tilt*Spin);
    }
    if (!Expanded) {Corona->SetRelativeRotation(FRotator(0.,FMath::Fmod(Seconds*4.,360.),0.));}
    const float Pulse=float(.96+.04*FMath::Sin(Seconds*.6+CurrentSystemId));
    if (CoronaMaterial)
    {
        if (Expanded)
        {
            CoronaMaterial->SetScalarParameterValue(TEXT("SimTime"),float(Seconds));
            CoronaMaterial->SetScalarParameterValue(TEXT("Brightness"),3.5f*Pulse);
        }
        else {CoronaMaterial->SetScalarParameterValue(TEXT("Intensity"),2.5f*Pulse);}
    }
    StarLight->SetIntensity(12000.f*Pulse);
    if (Station)
    {
        const double A=CurrentSystemId*.4+Seconds*.008;
        Station->SetRelativeLocation(FVector(5600.*FMath::Cos(A),5600.*FMath::Sin(A),400.));
        Station->SetRelativeRotation(FRotator(6.,FMath::Fmod(Seconds*2.5,360.),0.));
    }
    for (int32 Kind=0;Kind<AsteroidBelts.Num();++Kind)
    {
        UInstancedStaticMeshComponent* Belt=AsteroidBelts[Kind];
        const double Scale=160./FMath::Max(1.,double(Belt->GetStaticMesh()->GetBounds().BoxExtent.GetMax()));
        for (int32 Index=0;Index<4;++Index)
        {
            const double A=(Kind*4+Index)*2.*UE_PI/12.+CurrentSystemId*.31+Seconds*.006;
            const double Radius=5000.+Kind*130.;
            Belt->UpdateInstanceTransform(Index,FTransform(FRotator(Seconds*1.7+Index*31.,Seconds*2.1+Kind*40.,Index*22.),
                FVector(FMath::Cos(A)*Radius,FMath::Sin(A)*Radius,130.*FMath::Sin(A*2.)),FVector(Scale*(.65+Index*.12))),false,false,true);
        }
        Belt->MarkRenderStateDirty();
    }
}
void APaxSystemDetailActor::Tick(float DeltaSeconds) { Super::Tick(DeltaSeconds); if (!IsHidden()) { RefreshAnimation(); } }
void APaxSystemDetailActor::SetOrbitLinesVisible(bool bVisible)
{
    bOrbitLinesRequestedVisible=bVisible;
    const auto* Map=Cast<APaxGalaxyMapActor>(GetAttachParentActor());
    const bool Show=bVisible&&(!bPhysicalPresentation||!Map||Map->ShouldShowSystemGuides());
    if(OrbitLines)OrbitLines->SetVisibility(Show);if(HabitableZone)HabitableZone->SetVisibility(Show&&bPhysicalPresentation);
}
void APaxSystemDetailActor::SetPlanetInspection(int32 PlanetId)
{
    if (InspectedPlanetId==PlanetId) { return; }
    InspectedPlanetId=PlanetId;
    RefreshPlanetInspection();
}
bool APaxSystemDetailActor::IncludesPlanetInInspection(int32 PlanetId) const
{
    return !bPhysicalPresentation || InspectedPlanetId==0 || PlanetId==InspectedPlanetId || !SurfacePlanetIds.Contains(InspectedPlanetId);
}
void APaxSystemDetailActor::RefreshPlanetInspection()
{
    if (!bPhysicalPresentation) { return; }
    for (int32 Index=0;Index<SurfaceMeshes.Num();++Index)
    {
        auto* Surface=SurfaceMeshes[Index].Get();
        const bool bShow=IncludesPlanetInInspection(SurfacePlanetIds[Index]);
        if (Surface->IsVisible()!=bShow) { Surface->SetVisibility(bShow,true); }
        const auto Collision=bShow?ECollisionEnabled::QueryOnly:ECollisionEnabled::NoCollision;
        if (Surface->GetCollisionEnabled()!=Collision) { Surface->SetCollisionEnabled(Collision); }
    }
    for (int32 Index=0;Index<ShellMeshes.Num();++Index)
    {
        auto* Shell=ShellMeshes[Index].Get();
        const bool bShow=IncludesPlanetInInspection(PhysicalPlanetIds[ShellOrbitIndices[Index]]);
        if (Shell->IsVisible()!=bShow) { Shell->SetVisibility(bShow); }
    }
}
UMaterialInstanceDynamic* APaxSystemDetailActor::GetPlanetMaterial(int32 Index)
{ return PlanetMaterials.IsValidIndex(Index) ? PlanetMaterials[Index]:nullptr; }
void APaxSystemDetailActor::BindCampaign(UPaxCampaignSubsystem* InCampaign)
{
    if (Campaign) {Campaign->OnCampaignChanged.RemoveAll(this);Campaign->OnCampaignReplaced.RemoveAll(this);}
    Campaign=InCampaign;PlanetStructureSignature=0;LastAnimationSeconds=-1.;
    if (Campaign)
    {
        Campaign->OnCampaignChanged.AddUObject(this,&APaxSystemDetailActor::RefreshPlanetState);
        Campaign->OnCampaignReplaced.AddUObject(this,&APaxSystemDetailActor::RefreshPlanetState);
    }
}
void APaxSystemDetailActor::RefreshPlanetState()
{
    if (CurrentSystemId>0&&PlanetSignature(Campaign,CurrentSystemId)!=PlanetStructureSignature) {BuildPlanets(CurrentSystemId,GetActorLocation());}
    else {LastAnimationSeconds=-1.;}
}
void APaxSystemDetailActor::EndPlay(const EEndPlayReason::Type Reason)
{
    if (Campaign) {Campaign->OnCampaignChanged.RemoveAll(this);Campaign->OnCampaignReplaced.RemoveAll(this);}
    Super::EndPlay(Reason);
}
int32 APaxSystemDetailActor::GetPlanetIdForComponent(const UPrimitiveComponent* Component) const
{
    if (!Campaign || !Campaign->HasActiveGame() || !Campaign->IsNetworkSynchronized() || IsHidden() || !Component) { return 0; }
    for (int32 Index=0;Index<SurfaceMeshes.Num();++Index)
    {
        if (SurfaceMeshes[Index]==Component && SurfacePlanetIds.IsValidIndex(Index))
        {
            const int32 PlanetId=SurfacePlanetIds[Index];
            return IncludesPlanetInInspection(PlanetId)?PlanetId:0;
        }
    }
    return 0;
}
bool APaxSystemDetailActor::GetPlanetPosition(int32 PlanetId,FVector& OutWorld) const
{
    const int32 SurfaceIndex=SurfacePlanetIds.IndexOfByKey(PlanetId);
    if (IsHidden() || !SurfaceOrbitIndices.IsValidIndex(SurfaceIndex) || !PlanetPositions.IsValidIndex(SurfaceOrbitIndices[SurfaceIndex]))
    { OutWorld=FVector::ZeroVector; return false; }
    OutWorld=PlanetPositions[SurfaceOrbitIndices[SurfaceIndex]]; return true;
}

bool APaxSystemDetailActor::GetPlanetSurfaceFrame(int32 PlanetId,FTransform& OutFrame,double& OutRadius) const
{
    const int32 Index=SurfacePlanetIds.IndexOfByKey(PlanetId);
    if (IsHidden()||!SurfaceMeshes.IsValidIndex(Index)||!IsValid(SurfaceMeshes[Index])||!SurfaceMeshes[Index]->GetStaticMesh()) {return false;}
    const auto* Mesh=SurfaceMeshes[Index].Get();
    OutFrame=FTransform(Mesh->GetComponentQuat(),Mesh->GetComponentLocation());
    OutRadius=Mesh->GetStaticMesh()->GetBounds().BoxExtent.GetMax()*Mesh->GetComponentScale().GetMax();
    return true;
}
