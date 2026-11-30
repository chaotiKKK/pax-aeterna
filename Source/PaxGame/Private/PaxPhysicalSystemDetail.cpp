#include "PaxSystemDetail.h"
#include "PaxGalaxyMapActor.h"
#include "PaxCampaignSubsystem.h"
#include "PaxSolarAppearance.h"
#include "PaxAssetLibrary.h"
#include "PaxMaterialLibrary.h"
#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Engine/GameViewportClient.h"
#include "UnrealClient.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
FTransform GuideSegment(const FVector& A,const FVector& B,double Width)
{return FTransform((B-A).Rotation(),(A+B)*.5,FVector((B-A).Size()/100.,Width/100.,Width/100.));}
}

bool APaxSystemDetailActor::HasImportedPlanetRings(int32 PlanetId) const
{
    const auto* Ring=ImportedPlanetRings.Find(PlanetId);
    return bPhysicalPresentation&&!IsHidden()&&Ring&&IsValid(Ring->Get())&&Ring->Get()->IsRegistered()&&Ring->Get()->GetStaticMesh();
}

void APaxSystemDetailActor::BuildPhysicalScene(int32 SystemId)
{
    const auto& Domain=*Campaign->GetCampaign();const auto* System=Domain.FindSystem(SystemId);if(!System)return;
    const auto* Map=Cast<APaxGalaxyMapActor>(GetAttachParentActor());
    PhysicalProjection=Map?Map->GetSystemProjection(SystemId):FPaxSystemProjection();
    if(!Map)
    {
        PhysicalProjection.NavigationUnitsPerAU=double(System->Physical.NavigationUnitsPerAuMillionths)/PaxPhysicalWorld::Million;
        PhysicalProjection.StarRadiusKm=double(System->Physical.RadiusSolarMillionths)/PaxPhysicalWorld::Million*PaxPhysicalWorld::SolarRadiusKm;
    }
    const double StellarRadius=PhysicalProjection.BodyRadius(PhysicalProjection.StarRadiusKm,EPaxAstralBodyKind::Star);
    const double Spectrum=FMath::Clamp((double(System->Physical.TemperatureKelvin)-3000.)/7000.,.2,.8);
    UStaticMesh* Sphere=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    UStaticMesh* ShellMesh=UPaxAssetLibrary::LoadPlanetMesh(1);
    UStaticMesh* Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    UStaticMesh* ImportedStar=UPaxAssetLibrary::LoadPhysicalStarMesh();
    bool UseImportedStar=ImportedStar&&ImportedStar->GetStaticMaterials().Num()>0;
    if(UseImportedStar)for(const auto& Slot:ImportedStar->GetStaticMaterials())UseImportedStar&=IsValid(Slot.MaterialInterface.Get());
    UStaticMesh* StellarMesh=UseImportedStar?ImportedStar:Sphere;
    LocalPhotosphere->ClearInstances();LocalPhotosphere->EmptyOverrideMaterials();LocalPhotosphere->SetStaticMesh(StellarMesh);LocalPhotosphere->SetVisibility(true);
    LocalPhotosphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    const int32 Seed=Domain.GetState().Setup.Seed;
    LocalPhotosphere->InstancingRandomSeed=PaxSolarAppearance::NormalizeSeed(Seed);LocalPhotosphere->AdditionalRandomSeeds.Reset();
    PhotosphereMaterial=nullptr;ImportedStellarMaterials.Reset();
    if(UseImportedStar)
    {
        const double Fraction=FMath::Clamp(Campaign->GetClockRemainder()/FPaxCampaign::TickSeconds,0.,.999999);
        const float Days=float(Domain.GetAstronomicalDays(Fraction));
        const FLinearColor Tint=FLinearColor::MakeFromColorTemperature(float(System->Physical.TemperatureKelvin));
        for(int32 Slot=0;Slot<ImportedStar->GetStaticMaterials().Num();++Slot)
        {
            UMaterialInterface* Parent=ImportedStar->GetStaticMaterials()[Slot].MaterialInterface.Get();
#if WITH_EDITOR
            Parent->EnsureIsComplete();
#endif
            auto* MID=UMaterialInstanceDynamic::Create(Parent,this);
            MID->SetVectorParameterValue(TEXT("StarTint"),Tint);
            MID->SetScalarParameterValue(TEXT("Brightness"),24.f);
            MID->SetScalarParameterValue(TEXT("SimTime"),Days);
            LocalPhotosphere->SetMaterial(Slot,MID);ImportedStellarMaterials.Add(MID);
            if(Slot==0)PhotosphereMaterial=MID;
        }
    }
    else if(UMaterialInterface* Master=UPaxMaterialLibrary::LoadMaster(TEXT("M_PaxSolarSurface")))
    {
#if WITH_EDITOR
        Master->EnsureIsComplete();
#endif
        PhotosphereMaterial=UMaterialInstanceDynamic::Create(Master,this);
        PhotosphereMaterial->SetScalarParameterValue(TEXT("Spectrum"),float(.5+Spectrum-PaxSolarAppearance::Spectrum(Seed,1)));
        PhotosphereMaterial->SetScalarParameterValue(TEXT("Brightness"),24.f);
        PhotosphereMaterial->SetScalarParameterValue(TEXT("SimTime"),float(GetAnimationSeconds()));
        LocalPhotosphere->SetMaterial(0,PhotosphereMaterial);
    }
    if(StellarMesh)LocalPhotosphere->AddInstance(FTransform(FQuat::Identity,FVector::ZeroVector,FVector(StellarRadius/FMath::Max(1.e-6,double(StellarMesh->GetBounds().BoxExtent.GetMax())))));
    Corona->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Plane.Plane")));
    CoronaMaterial=nullptr;
    if(UMaterialInterface* Master=UPaxMaterialLibrary::LoadMaster(TEXT("M_PaxSolarHalo")))
    {
#if WITH_EDITOR
        Master->EnsureIsComplete();
#endif
        CoronaMaterial=UMaterialInstanceDynamic::Create(Master,this);
        CoronaMaterial->SetScalarParameterValue(TEXT("Spectrum"),float(Spectrum));
        CoronaMaterial->SetScalarParameterValue(TEXT("Brightness"),3.5f);
        CoronaMaterial->SetScalarParameterValue(TEXT("SimTime"),float(GetAnimationSeconds()));
    }
    Corona->SetMaterial(0,CoronaMaterial);
    double HaloRadius=StellarRadius*1.9;
    if(PhysicalProjection.Mode==EPaxSystemViewMode::TacticalOverview)
    {
        // The larger schematic star must not paint its annulus across the
        // independently enlarged inner planet. Its real orbit stays unchanged.
        for(const auto& Planet:Domain.GetState().Planets)if(Planet.SystemId==SystemId&&!Planet.bDestroyed)
        {
            const double Peri=double(Planet.Physical.Orbit.SemiMajorAxisAuMillionths)/PaxPhysicalWorld::Million*(1.-double(Planet.Physical.Orbit.EccentricityMillionths)/PaxPhysicalWorld::Million);
            const double Body=PhysicalProjection.BodyRadius(double(Planet.Physical.RadiusKm),Planet.TypeId==2?EPaxAstralBodyKind::GasGiant:EPaxAstralBodyKind::RockyPlanet);
            HaloRadius=FMath::Min(HaloRadius,FMath::Max(StellarRadius,PhysicalProjection.RadiusForAU(Peri)-Body-20.));
        }
    }
    Corona->AddInstance(FTransform(FQuat::Identity,FVector::ZeroVector,FVector(HaloRadius/50.,HaloRadius/50.,1.)));
    StarLight->SetSourceRadius(float(StellarRadius));StarLight->SetAttenuationRadius(float(PhysicalProjection.OuterWorldRadius()*2.));
    StarLight->SetLightColor(FLinearColor::MakeFromColorTemperature(float(System->Physical.TemperatureKelvin)));
    StarLight->SetLightingChannels(false,false,true);StarLight->SetIntensityUnits(ELightUnits::Candelas);StarLight->SetUseInverseSquaredFalloff(true);
    // Renderer normalization for fixed EV100=3: 48 reference lux at one
    // displayed AU per solar luminosity. This is deliberately not a claim of
    // real stellar surface radiance. Distances retain inverse-square falloff.
    const double OneAuMeters=PhysicalProjection.RadiusForAU(1.)*GetActorScale3D().GetAbsMax()/100.;
    StarLight->SetIntensity(float(48.*OneAuMeters*OneAuMeters*double(System->Physical.LuminositySolarMillionths)/PaxPhysicalWorld::Million));
    OrbitLines->SetStaticMesh(Cube);HabitableZone->SetStaticMesh(Cube);
    OrbitLines->SetMaterial(0,UPaxMaterialLibrary::CreateStarInstance(this,FLinearColor(.04f,.38f,.54f),2.6f));
    HabitableZone->SetMaterial(0,UPaxMaterialLibrary::CreateStarInstance(this,FLinearColor(.06f,.28f,.12f),3.f));
    HabitableZone->SetVisibility(true);
    const double Fraction=FMath::Clamp(Campaign->GetClockRemainder()/FPaxCampaign::TickSeconds,0.,.999999);
    for(const auto& Planet:Domain.GetState().Planets)
    {
        if(Planet.SystemId!=SystemId||Planet.bDestroyed)continue;
        const int32 Index=PhysicalPlanetIds.Add(Planet.Id);
        const auto Nav=Domain.PhysicalAUToNavigation(SystemId,Domain.GetPlanetPresentationPositionAU(Planet.Id,Fraction));
        const FVector Local=PhysicalProjection.ToLocalWorld(FVector(Nav.X,Nav.Y,Nav.Z));
        PlanetPositions.Add(GetActorTransform().TransformPosition(Local));
        const double A=double(Planet.Physical.Orbit.SemiMajorAxisAuMillionths)/PaxPhysicalWorld::Million;
        PlanetOrbitRadii.Add(float(PhysicalProjection.RadiusForAU(A)));
        const double SolarNormalizedOrbit=A/FMath::Sqrt(FMath::Max(1.e-12,double(System->Physical.LuminositySolarMillionths)/PaxPhysicalWorld::Million));
        const auto Appearance=UPaxAssetLibrary::LoadPhysicalPlanetAppearance(Planet.TypeId,Seed,SystemId,Planet.Id,SolarNormalizedOrbit);
        UStaticMesh* Mesh=Appearance.CoreMesh;
        UMaterialInstanceDynamic* FallbackMaterial=Appearance.bImportedCore||Appearance.SurfaceMaterial
            ?nullptr:UPaxMaterialLibrary::CreatePlanetInstance(this,Planet.TypeId);
        PlanetMaterials.Add(FallbackMaterial);
        if(Mesh)
        {
            const double Radius=PhysicalProjection.BodyRadius(double(Planet.Physical.RadiusKm),Planet.TypeId==2?EPaxAstralBodyKind::GasGiant:EPaxAstralBodyKind::RockyPlanet);
            auto AddBody=[&](const TCHAR* Prefix,UStaticMesh* Geometry,UMaterialInterface* BodyMaterial,double RadiusFactor,bool Picking)
            {
                auto* Body=NewObject<UStaticMeshComponent>(this,*FString::Printf(TEXT("%s_%d"),Prefix,Planet.Id));
                Body->SetupAttachment(Root);Body->SetMobility(EComponentMobility::Movable);Body->SetStaticMesh(Geometry);
                if(BodyMaterial)for(int32 Slot=0;Slot<FMath::Max(1,Geometry->GetStaticMaterials().Num());++Slot)Body->SetMaterial(Slot,BodyMaterial);
                Body->SetCastShadow(false);Body->SetCanEverAffectNavigation(false);Body->SetGenerateOverlapEvents(false);
                Body->SetLightingChannels(false,false,true);
                Body->SetCollisionResponseToAllChannels(ECR_Ignore);Body->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
                Body->SetCollisionEnabled(Picking?ECollisionEnabled::QueryOnly:ECollisionEnabled::NoCollision);
                Body->RegisterComponent();Body->SetRelativeLocation(Local);
                Body->SetRelativeScale3D(FVector(Radius*RadiusFactor/FMath::Max(1.e-6,double(Geometry->GetBounds().BoxExtent.GetMax()))));
                return Body;
            };
            auto* Body=AddBody(TEXT("PhysicalPlanet"),Mesh,Appearance.SurfaceMaterial?Appearance.SurfaceMaterial:FallbackMaterial,1.,true);
            SurfaceMeshes.Add(Body);SurfacePlanetIds.Add(Planet.Id);SurfaceOrbitIndices.Add(Index);
            if(Appearance.RingsMesh)
            {
                // Both imported parts share one authored core-radius scale
                // (100 cm). Never normalize this child by its outer ring bounds.
                auto* Ring=NewObject<UStaticMeshComponent>(this,*FString::Printf(TEXT("ImportedPlanetRings_%d"),Planet.Id));
                Ring->SetupAttachment(Body);Ring->SetMobility(EComponentMobility::Movable);Ring->SetStaticMesh(Appearance.RingsMesh);
                Ring->SetRelativeTransform(FTransform::Identity);Ring->SetCastShadow(false);Ring->SetCanEverAffectNavigation(false);
                Ring->SetGenerateOverlapEvents(false);Ring->SetCollisionResponseToAllChannels(ECR_Ignore);Ring->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Ring->SetLightingChannels(false,false,true);Ring->RegisterComponent();ImportedPlanetRings.Add(Planet.Id,Ring);
            }
            if(Planet.TypeId==1&&ShellMesh)
            {
                if(auto* Master=UPaxMaterialLibrary::LoadMaster(TEXT("M_PaxAtmosphere")))
                {
                    auto* MID=UMaterialInstanceDynamic::Create(Master,this);MID->SetVectorParameterValue(TEXT("Color"),FLinearColor(.12f,.42f,1.f));MID->SetScalarParameterValue(TEXT("Density"),.45f);
                    auto* Shell=AddBody(TEXT("PhysicalAtmosphere"),ShellMesh,MID,1.025,false);Shell->SetForcedLodModel(1);
                    ShellMeshes.Add(Shell);ShellOrbitIndices.Add(Index);ShellSpinMultipliers.Add(1.f);
                }
                if(auto* Master=UPaxMaterialLibrary::LoadMaster(TEXT("M_PaxClouds")))
                {
                    auto* MID=UMaterialInstanceDynamic::Create(Master,this);MID->SetScalarParameterValue(TEXT("Density"),.3f);MID->SetScalarParameterValue(TEXT("Speed"),0.f);
                    auto* Shell=AddBody(TEXT("PhysicalClouds"),ShellMesh,MID,1.006,false);Shell->SetForcedLodModel(1);
                    ShellMeshes.Add(Shell);ShellOrbitIndices.Add(Index);ShellSpinMultipliers.Add(1.f);
                }
            }
        }
        // Sample the same portable orbital evaluator as authoritative motion;
        // neither ellipse orientation nor eccentricity is reimplemented here.
        FVector Previous;
        for(int32 Segment=0;Segment<=128;++Segment)
        {
            auto Orbit=Planet.Physical.Orbit;Orbit.MeanAnomalyMicroRadians=int32(FMath::RoundToInt64(FMath::Fmod(Segment*2.*UE_PI/128.,2.*UE_PI)*1.e6));
            const auto AU=PaxPhysicalWorld::PositionAu(Orbit,0.);const auto Point=Domain.PhysicalAUToNavigation(SystemId,AU);
            const FVector Position=PhysicalProjection.ToLocalWorld(FVector(Point.X,Point.Y,Point.Z));
            if(Segment)PhysicalOrbitTransforms.Add(GuideSegment(Previous,Position,1.));Previous=Position;
        }
    }
    const auto Zone=Domain.GetHabitableZoneAU(SystemId);
    HabitableZoneRadii=FVector2D(PhysicalProjection.RadiusForAU(Zone.X),PhysicalProjection.RadiusForAU(Zone.Y));
    for(double Radius:{HabitableZoneRadii.X,HabitableZoneRadii.Y})for(int32 Segment=0;Segment<128;++Segment)
    {
        const double A=Segment*2.*UE_PI/128.,B=(Segment+1)*2.*UE_PI/128.;
        PhysicalZoneTransforms.Add(GuideSegment(FVector(FMath::Cos(A)*Radius,FMath::Sin(A)*Radius,0),FVector(FMath::Cos(B)*Radius,FMath::Sin(B)*Radius,0),1.));
    }
    OrbitLines->AddInstances(PhysicalOrbitTransforms,false,false,false);HabitableZone->AddInstances(PhysicalZoneTransforms,false,false,false);
    if (InspectedPlanetId) { RefreshPlanetInspection(); }
    RefreshAnimation();
}

void APaxSystemDetailActor::RefreshPhysicalAnimation()
{
    if(!Campaign||!Campaign->HasActiveGame())return;
    SetOrbitLinesVisible(bOrbitLinesRequestedVisible);
    // A planet close-up tracks a moving body continuously, but neither guide
    // layer is visible there. Keep its last displayed width until it reappears.
    if(OrbitLines->IsVisible()||HabitableZone->IsVisible())
    {
        const auto* PC=GetWorld()->GetFirstPlayerController();
        const auto* View=PC?PC->GetViewTarget():nullptr;
        const auto* Camera=View?View->FindComponentByClass<UCameraComponent>():nullptr;
        const auto* ViewportClient=GetWorld()->GetGameViewport();
        const int32 ViewWidth=ViewportClient&&ViewportClient->Viewport
            ?FMath::Max(1,ViewportClient->Viewport->GetSizeXY().X):1920;
        if(Camera&&(!bPhysicalCameraValid||!Camera->GetComponentTransform().Equals(LastPhysicalCameraTransform,.001)
            ||LastPhysicalFov!=Camera->FieldOfView||LastPhysicalViewportWidth!=ViewWidth))
        {
            LastPhysicalCameraTransform=Camera->GetComponentTransform();bPhysicalCameraValid=true;
            LastPhysicalFov=Camera->FieldOfView;LastPhysicalViewportWidth=ViewWidth;
            const FTransform& DetailTransform=GetActorTransform();
            const FVector CameraLocation=Camera->GetComponentLocation();
            const FVector CameraForward=Camera->GetForwardVector();
            const double WidthPerDepth=2.*FMath::Tan(FMath::DegreesToRadians(Camera->FieldOfView*.5))/ViewWidth;
            const double MaxWidth=PhysicalProjection.OuterWorldRadius()*.004;
            auto PublishWidth=[&](UInstancedStaticMeshComponent* Component,TArray<FTransform>& Lines)
            {
                for(FTransform& Line:Lines)
                {
                    const FVector Center=DetailTransform.TransformPosition(Line.GetLocation());
                    const double Depth=FMath::Max(1.,FVector::DotProduct(Center-CameraLocation,CameraForward));
                    const double Width=FMath::Clamp(Depth*WidthPerDepth,.005,MaxWidth)/100.;
                    Line.SetScale3D(FVector(Line.GetScale3D().X,Width,Width));
                }
                if(!Lines.IsEmpty())Component->BatchUpdateInstancesTransforms(0,Lines,false,true,true);
            };
            PublishWidth(OrbitLines,PhysicalOrbitTransforms);
            PublishWidth(HabitableZone,PhysicalZoneTransforms);
        }
    }
    const double Seconds=GetAnimationSeconds();if(FMath::IsNearlyEqual(Seconds,LastAnimationSeconds,1.e-10))return;
    LastAnimationSeconds=Seconds;const auto& Domain=*Campaign->GetCampaign();
    const double Fraction=FMath::Clamp(Campaign->GetClockRemainder()/FPaxCampaign::TickSeconds,0.,.999999);
    if(ImportedStellarMaterials.IsEmpty())
    {
        if(PhotosphereMaterial)PhotosphereMaterial->SetScalarParameterValue(TEXT("SimTime"),float(Seconds));
    }
    else
    {
        const float Days=float(Domain.GetAstronomicalDays(Fraction));
        for(UMaterialInstanceDynamic* MID:ImportedStellarMaterials)if(MID)MID->SetScalarParameterValue(TEXT("SimTime"),Days);
    }
    if(CoronaMaterial) {CoronaMaterial->SetScalarParameterValue(TEXT("SimTime"),float(Seconds));CoronaMaterial->SetScalarParameterValue(TEXT("Brightness"),float(3.5*(.96+.04*FMath::Sin(Seconds*.6+CurrentSystemId))));}
    struct FPlanetPose
    {
        FVector Center=FVector::ZeroVector;
        FQuat Rotation=FQuat::Identity;
        bool bValid=false;
    };
    TArray<FPlanetPose,TInlineAllocator<8>> Poses;
    Poses.SetNum(PhysicalPlanetIds.Num());
    for(int32 Index=0;Index<PhysicalPlanetIds.Num();++Index)
    {
        const int32 Id=PhysicalPlanetIds[Index];
        const auto* Planet=Domain.FindPlanet(Id);
        if(!Planet)continue;
        auto& Pose=Poses[Index];
        const auto Nav=Domain.PhysicalAUToNavigation(CurrentSystemId,Domain.GetPlanetPresentationPositionAU(Id,Fraction));
        Pose.Center=PhysicalProjection.ToLocalWorld(FVector(Nav.X,Nav.Y,Nav.Z));
        PlanetPositions[Index]=GetActorTransform().TransformPosition(Pose.Center);
        const auto& Orbit=Planet->Physical.Orbit;
        const FQuat OrbitPlane=FQuat(FVector::UpVector,double(Orbit.AscendingNodeMicroRadians)*1.e-6)
            *FQuat(FVector::XAxisVector,FMath::DegreesToRadians(double(Orbit.InclinationMilliDegrees)*.001));
        Pose.Rotation=OrbitPlane*FQuat(FVector::YAxisVector,FMath::DegreesToRadians(double(Planet->Physical.AxialTiltMilliDegrees)*.001))
            *FQuat(FVector::UpVector,Domain.GetPlanetSpinRadians(Id,Fraction));
        Pose.bValid=true;
    }
    auto SetPose=[&](UStaticMeshComponent* Mesh,int32 Index)
    {
        if(!Poses.IsValidIndex(Index)||!Poses[Index].bValid)return;
        const auto& Pose=Poses[Index];
        Mesh->SetRelativeLocationAndRotation(Pose.Center,Pose.Rotation);
    };
    for(int32 Index=0;Index<SurfaceMeshes.Num();++Index)SetPose(SurfaceMeshes[Index],SurfaceOrbitIndices[Index]);
    for(int32 Index=0;Index<ShellMeshes.Num();++Index)SetPose(ShellMeshes[Index],ShellOrbitIndices[Index]);
}

bool APaxSystemDetailActor::GetHabitableZoneRenderRadii(FVector2D& OutRadii) const
{OutRadii=HabitableZoneRadii;return bPhysicalPresentation&&!IsHidden()&&HabitableZone&&HabitableZone->GetInstanceCount()>=256;}
