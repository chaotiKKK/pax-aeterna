#include "PaxTitleSceneActor.h"
#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "Engine/EngineTypes.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "UnrealClient.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RotationMatrix.h"
#include "Misc/PackageName.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "PaxAssetLibrary.h"
#include "PaxGameAudioSubsystem.h"
#include "PaxMaterialLibrary.h"
#include "PaxShipVisualCatalog.h"

namespace
{
    // Looking along +Y makes camera-right point along -X.
    const FVector PlanetCenter(-1200., 0., 350.);
    constexpr double PlanetRadius = 1850.;
    constexpr double StationRadius = 270.;
    constexpr double TrafficScale = StationRadius / 570.;
    const FVector CameraPosition(0., -6000., 900.);
    const FRotator CameraOrientation(-8., 90., 0.);
    constexpr double ReferenceAspectRatio = 16. / 9.;
    constexpr double CameraFov = 55.;
    constexpr double AmbientCycle = 64.;
    constexpr double DockApproachStart = 4.;
    constexpr double DockStart = 16.;
    constexpr double FinalApproachStart = 12.;
    constexpr double DepartureStart = 27.;
    constexpr double DepartureTurn = 31.;
    constexpr double DepartureEnd = 39.;
    constexpr double RaidCycle = 20.0;
    constexpr double RaiderStart = 3.2;
    constexpr double WingDelay = .56;
    constexpr double DefenseStart = 5.20;
    constexpr double RetreatStart = 10.03;
    constexpr double RaidEnd = 13.8;
    constexpr double LaserFlightSeconds = .28;
    constexpr double MuzzleSeconds = .16;
    constexpr double DefenseTurretRadius = 22.;
    constexpr double DefenseTurretMuzzleLength = 18.;
    constexpr double LeadBreakShot = 7.34;
    constexpr double WingBreakShot = 11.31;
    constexpr double HullBreakTimes[] = {LeadBreakShot+LaserFlightSeconds,WingBreakShot+LaserFlightSeconds};
    constexpr double HullRadii[] = {103.*TrafficScale*1.30,92.*TrafficScale*1.30};
    constexpr int32 HullFactions[] = {0,2};
    constexpr double ImpactSeconds = .34;
    constexpr double RuptureSeconds = .76;
    const FLinearColor StationBolt(.20f,.92f,1.0f);
    const FLinearColor RaiderBolt(1.0f,.26f,.075f);
    const FLinearColor RuptureColor(1.0f,.43f,.11f);
    struct FTitleShot
    {
        double FireAt;
        int32 RaiderIndex;
        bool bStation;
        bool bBreaksHull = false;
        int32 BatteryIndex = 0;
    };
    constexpr FTitleShot RaidShots[] = {
        {4.99,0,false},{5.20,0,true},{5.34,0,true,false,1},{5.66,1,false},
        {6.03,0,false},{6.04,0,true},{6.13,1,true,false,1},
        {7.18,0,true},{LeadBreakShot,0,true,true,1},
        {8.34,1,false},{9.03,1,true},{9.66,1,false},
        {10.14,1,true},{10.32,1,true,false,1},
        {11.15,1,true},{WingBreakShot,1,true,true,1}
    };
    // PMA-2's ring center and outward axis in the untouched NASA VTAD import.
    const FVector StationPma2Center(.008816857, 44.058625261, -10.851058463);
    const FVector StationPma2Outward(0., 1., 0.);
    constexpr double DockGuideClearance = 1.2;

    void SetVisible(UStaticMeshComponent& Mesh, bool bVisible)
    {
        if (Mesh.IsVisible() != bVisible) { Mesh.SetVisibility(bVisible); }
    }

    FVector FlightPoint(const FVector& From, const FVector& To, double Progress, const FVector& Arc)
    {
        const double Eased = FMath::SmoothStep(0., 1., Progress);
        return FMath::Lerp(From, To, Eased) + Arc * FMath::Sin(Eased * UE_PI);
    }

    FVector RaidOffset(double Forward,double Right,double Up)
    {
        return CameraOrientation.RotateVector(FVector(Forward,Right,Up)*TrafficScale);
    }

    FVector RaidBattery(int32 Index)
    {
        // Put the mounts on the camera-facing outer truss, clear of the central ISS modules.
        return Index==0 ? RaidOffset(-280.,300.,100.) : RaidOffset(-280.,420.,-100.);
    }

    FVector DefenseTurretMuzzle(int32 Index,const FVector& Target)
    {
        const FVector Base=RaidBattery(Index);
        return Base+(Target-Base).GetSafeNormal()*DefenseTurretMuzzleLength;
    }

    FVector RaidAttackOffset(int32 Index,double Age)
    {
        const double Wing=Index;
        return RaidOffset(-80.*FMath::Sin(Age*2.25+Wing*.42)+18.*FMath::Sin(Age*5.4+Wing*.6),
            (Wing==0. ? -115. : 132.)*FMath::Sin(Age*3.+Wing*.35)
                +(Wing==0. ? 14. : -16.)*FMath::Sin(Age*5.3+Wing*1.7),
            (Wing==0. ? 58. : 75.)*FMath::Sin(Age*3.8+Wing*1.1)+12.*FMath::Sin(Age*6.1+Wing*.4));
    }

    FTransform RaidPose(int32 Index,double Seconds)
    {
        const double Wing=Index;
        const FVector Entry=RaidOffset(-230.+Wing*70.,910.+Wing*70.,665.-Wing*285.);
        // Keep a readable standoff from the ISS while giving each raider room for
        // a sharp, camera-facing weave during the point-defense exchange.
        const FVector Attack=RaidOffset(-438.+Wing*60.,512.+Wing*220.,725.-Wing*180.);
        const FVector Exit=RaidOffset(85.,775.+Wing*190.,640.-Wing*240.);
        const FVector Battery=RaidBattery(0);
        FVector Position=Attack;
        FVector Heading=Battery-Attack;
        double Bank=0.;
        if (Seconds<DefenseStart)
        {
            const double Progress=(Seconds-RaiderStart-Wing*WingDelay)/(DefenseStart-RaiderStart-Wing*WingDelay);
            Position=FlightPoint(Entry,Attack,Progress,RaidOffset(-160.,Wing*80.,55.));
            Heading=FMath::Lerp((Attack-Entry).GetSafeNormal(),(Battery-Attack).GetSafeNormal(),
                FMath::SmoothStep(.35,1.,Progress));
            Bank=(Wing==0. ? -18. : 18.)*FMath::Sin(FMath::Clamp(Progress,0.,1.)*UE_PI);
        }
        else if (Seconds<RetreatStart)
        {
            const double Age=Seconds-DefenseStart;
            Position+=RaidAttackOffset(Index,Age);
            Heading=Battery-Position;
            Bank=(Wing==0. ? -34. : 42.)*FMath::Sin(Age*2.35+Wing*.4);
        }
        else
        {
            const double Progress=(Seconds-RetreatStart)/(RaidEnd-RetreatStart);
            const double HoldAge=RetreatStart-DefenseStart;
            const FVector Departure=Attack+RaidAttackOffset(Index,HoldAge);
            Position=FlightPoint(Departure,Exit,Progress,RaidOffset(-85.,45.,130.));
            Heading=FMath::Lerp((Battery-Departure).GetSafeNormal(),(Exit-Departure).GetSafeNormal(),FMath::SmoothStep(0.,.55,Progress));
            Bank=FMath::Lerp((Wing==0. ? -34. : 42.)*FMath::Sin(HoldAge*2.35+Wing*.4),-44.,FMath::SmoothStep(0.,.42,Progress));
        }
        FRotator Rotation=Heading.Rotation();Rotation.Roll=Bank;
        return FTransform(Rotation,Position);
    }
    void SetNormalizedMesh(UStaticMeshComponent* Component,UStaticMesh* Mesh,UMaterialInterface* Material,double Radius)
    {
        Component->SetStaticMesh(Mesh);
        Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Component->SetGenerateOverlapEvents(false);Component->SetCanEverAffectNavigation(false);
        Component->SetLightingChannels(false,false,true);
        if (!Mesh) {return;}
        Component->SetRelativeScale3D(FVector(Radius/FMath::Max(1.,double(Mesh->GetBounds().BoxExtent.GetMax()))));
        Component->EmptyOverrideMaterials();
        if(Material)
        {for (int32 Slot=0;Slot<FMath::Max(1,Mesh->GetStaticMaterials().Num());++Slot) {Component->SetMaterial(Slot,Material);}}
    }
    UStaticMesh* ImportedTitleMesh(const TCHAR* Name)
    {
        const FString Package=FString(TEXT("/Game/Pax/TitleAssets/NASA20261125/Meshes/"))+Name;
        return FPackageName::DoesPackageExist(Package)?LoadObject<UStaticMesh>(nullptr,*(Package+TEXT(".")+Name)):nullptr;
    }
    UMaterialInstanceDynamic* TitleLayer(AActor* Owner,const TCHAR* Name,bool bPublicTitleAsset=false)
    {
        UMaterialInterface* Parent=bPublicTitleAsset?LoadObject<UMaterialInterface>(nullptr,
            *FString::Printf(TEXT("/Game/Pax/TitleAssets/NASA20261125/Materials/%s.%s"),Name,Name)):UPaxMaterialLibrary::LoadMaster(Name);
        if (!Parent) {return nullptr;}
#if WITH_EDITOR
        Parent->EnsureIsComplete();
#endif
        return UMaterialInstanceDynamic::Create(Parent,Owner);
    }
}

APaxTitleSceneActor::APaxTitleSceneActor()
{
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.bStartWithTickEnabled=false;
    PrimaryActorTick.bTickEvenWhenPaused=true;
    Stage=CreateDefaultSubobject<USceneComponent>(TEXT("TitleStage"));SetRootComponent(Stage);
    StationFrame=CreateDefaultSubobject<USceneComponent>(TEXT("TitleStationFrame"));StationFrame->SetupAttachment(Stage);
    Camera=CreateDefaultSubobject<UCameraComponent>(TEXT("FullViewportCamera"));Camera->SetupAttachment(StationFrame);
    Planet=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TitlePlanet"));Planet->SetupAttachment(Stage);
    Clouds=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TitleClouds"));Clouds->SetupAttachment(Stage);
    Atmosphere=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TitleAtmosphere"));Atmosphere->SetupAttachment(Stage);
    Station=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TitleStation"));Station->SetupAttachment(StationFrame);
    DefenseTurret=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TitleDefenseTurret"));DefenseTurret->SetupAttachment(StationFrame);
    SecondDefenseTurret=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TitleSecondDefenseTurret"));SecondDefenseTurret->SetupAttachment(StationFrame);
    Transport=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TitleDockingTransport"));Transport->SetupAttachment(StationFrame);
    Raider=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TitleRaider"));Raider->SetupAttachment(StationFrame);
    WingRaider=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TitleWingRaider"));WingRaider->SetupAttachment(StationFrame);
    RaiderExhaust=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TitleRaiderExhaust"));RaiderExhaust->SetupAttachment(StationFrame);
    WingExhaust=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TitleWingExhaust"));WingExhaust->SetupAttachment(StationFrame);
    DefensePulse=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TitleDefensePulse"));DefensePulse->SetupAttachment(StationFrame);
    SecondDefensePulse=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TitleSecondDefensePulse"));SecondDefensePulse->SetupAttachment(StationFrame);
    RaiderPulse=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TitleRaiderPulse"));RaiderPulse->SetupAttachment(StationFrame);
    DefensePulseCore=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TitleDefensePulseCore"));DefensePulseCore->SetupAttachment(StationFrame);
    SecondDefensePulseCore=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TitleSecondDefensePulseCore"));SecondDefensePulseCore->SetupAttachment(StationFrame);
    RaiderPulseCore=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TitleRaiderPulseCore"));RaiderPulseCore->SetupAttachment(StationFrame);
    DefenseMuzzle=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TitleDefenseMuzzle"));DefenseMuzzle->SetupAttachment(StationFrame);
    SecondDefenseMuzzle=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TitleSecondDefenseMuzzle"));SecondDefenseMuzzle->SetupAttachment(StationFrame);
    RaiderMuzzle=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TitleRaiderMuzzle"));RaiderMuzzle->SetupAttachment(StationFrame);
    ImpactCore=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TitleImpactCore"));ImpactCore->SetupAttachment(StationFrame);
    ImpactRing=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TitleImpactRing"));ImpactRing->SetupAttachment(StationFrame);
    RuptureBurst=CreateDefaultSubobject<UNiagaraComponent>(TEXT("TitleHullRupture"));RuptureBurst->SetupAttachment(StationFrame);
    RuptureBurst->SetAutoActivate(false);RuptureBurst->SetVisibility(false);
    Stars=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("TitleStars"));Stars->SetupAttachment(Stage);
    KeyLight=CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("TitleKey"));KeyLight->SetupAttachment(Stage);
    FillLight=CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("TitleFill"));FillLight->SetupAttachment(Stage);
    Camera->bConstrainAspectRatio=false;Camera->FieldOfView=CameraFov;
    Camera->bOverrideAspectRatioAxisConstraint=true;
    Camera->SetAspectRatioAxisConstraint(AspectRatio_MaintainXFOV);
    Camera->SetRelativeLocation(CameraPosition);Camera->SetRelativeRotation(CameraOrientation);
    CameraBaseRelativeLocation=CameraPosition;CameraBaseRelativeRotation=CameraOrientation;
    const TArray<USceneComponent*> MovableComponents={Stage.Get(),StationFrame.Get(),Planet.Get(),Clouds.Get(),
        Atmosphere.Get(),Station.Get(),DefenseTurret.Get(),SecondDefenseTurret.Get(),Transport.Get(),Raider.Get(),WingRaider.Get(),RaiderExhaust.Get(),WingExhaust.Get(),
        DefensePulse.Get(),SecondDefensePulse.Get(),RaiderPulse.Get(),DefensePulseCore.Get(),SecondDefensePulseCore.Get(),RaiderPulseCore.Get(),
        DefenseMuzzle.Get(),SecondDefenseMuzzle.Get(),RaiderMuzzle.Get(),ImpactCore.Get(),ImpactRing.Get(),RuptureBurst.Get(),
        Stars.Get(),KeyLight.Get(),FillLight.Get()};
    for (USceneComponent* Component:MovableComponents)
    {Component->SetMobility(EComponentMobility::Movable);}
    KeyLight->SetIntensity(24.f);KeyLight->SetLightColor(FLinearColor(1.f,.96f,.9f));
    KeyLight->SetSpecularScale(.18f);
    KeyLight->SetRelativeRotation(FRotator(-25.f,30.f,0.f));KeyLight->SetCastShadows(false);
    FillLight->SetIntensity(5.f);FillLight->SetLightColor(FLinearColor(.38f,.6f,1.f));
    FillLight->SetRelativeRotation(FRotator(20.f,-120.f,0.f));FillLight->SetCastShadows(false);
    for (auto* Light:{KeyLight.Get(),FillLight.Get()})
    {Light->SetLightingChannels(false,false,true);Light->SetVisibility(false);Light->SetAtmosphereSunLight(false);}
    Stars->SetCollisionEnabled(ECollisionEnabled::NoCollision);Stars->SetCastShadow(false);Stars->SetCanEverAffectNavigation(false);
    for (auto* Mesh : {Transport.Get(),Raider.Get(),WingRaider.Get(),RaiderExhaust.Get(),WingExhaust.Get(),
        DefensePulse.Get(),SecondDefensePulse.Get(),RaiderPulse.Get(),DefensePulseCore.Get(),SecondDefensePulseCore.Get(),
        RaiderPulseCore.Get(),DefenseMuzzle.Get(),SecondDefenseMuzzle.Get(),
        RaiderMuzzle.Get(),ImpactCore.Get(),ImpactRing.Get()})
    {
        Mesh->SetVisibility(false);
        Mesh->SetCastShadow(false);
    }
    SetActorHiddenInGame(true);
}

void APaxTitleSceneActor::BeginPlay() {Super::BeginPlay();BuildScene();}
void APaxTitleSceneActor::BuildScene()
{
    if (bBuilt) {return;}bBuilt=true;
    UStaticMesh* Mesh=ImportedTitleMesh(TEXT("SM_Title_Earth"));
    const bool ImportedEarth=Mesh!=nullptr;
    if(!Mesh){Mesh=UPaxAssetLibrary::LoadPlanetMesh(1);}
    UMaterialInstanceDynamic* Surface=ImportedEarth?nullptr:UPaxMaterialLibrary::CreatePlanetInstance(this,1);
#if WITH_EDITOR
    if (Surface) {Surface->EnsureIsComplete();}
#endif
    SetNormalizedMesh(Planet,Mesh,Surface,PlanetRadius);
    UMaterialInstanceDynamic* AtmosphereMaterial=TitleLayer(this,TEXT("M_PaxAtmosphere"));
    if (AtmosphereMaterial) {AtmosphereMaterial->SetVectorParameterValue(TEXT("Color"),FLinearColor(.06f,.28f,.75f));AtmosphereMaterial->SetScalarParameterValue(TEXT("Density"),.38f);}
    // Keep the translucent shell facets outside the denser imported core.
    UStaticMesh* ShellMesh=ImportedEarth?Mesh:UPaxAssetLibrary::LoadPlanetMesh(1);
    SetNormalizedMesh(Atmosphere,ShellMesh,AtmosphereMaterial,PlanetRadius*1.026);
    Atmosphere->SetForcedLodModel(1);
    UMaterialInstanceDynamic* CloudMaterial=TitleLayer(this,TEXT("M_Title_Clouds"),true);
    if (CloudMaterial) {CloudMaterial->SetVectorParameterValue(TEXT("Color"),FLinearColor::White);CloudMaterial->SetScalarParameterValue(TEXT("Density"),.1f);CloudMaterial->SetScalarParameterValue(TEXT("Speed"),0.f);}
    SetNormalizedMesh(Clouds,ShellMesh,CloudMaterial,PlanetRadius*1.008);
    Clouds->SetVisibility(CloudMaterial!=nullptr);
    Clouds->SetForcedLodModel(1);
    Atmosphere->SetCastShadow(false);Clouds->SetCastShadow(false);
    UStaticMesh* StationMesh=ImportedTitleMesh(TEXT("SM_Title_ISS"));
    const bool ImportedStation=StationMesh!=nullptr;
    if(!StationMesh){StationMesh=UPaxAssetLibrary::LoadStationMesh();}
    SetNormalizedMesh(Station,StationMesh,ImportedStation?nullptr:
        UPaxMaterialLibrary::CreateHullInstance(this,FLinearColor(.32f,.38f,.44f),FLinearColor(.08f,.58f,.8f)),StationRadius);
#if PLATFORM_ANDROID || PLATFORM_IOS
    // Desktop retains the original 247k model; mobile uses its authored 59k LOD.
    if(ImportedStation){Station->SetForcedLodModel(3);}
#endif
    Station->SetRelativeLocation(FVector::ZeroVector);
    Station->SetRelativeRotation(FRotator(19., 21., 9.));
    const FString CargoPackage=TEXT("/Game/Pax/Meshy/TrafficAndArks/SM_MeshyTraffic_ISSCargoShuttle");
    auto* Cargo=ImportedStation&&FPackageName::DoesPackageExist(CargoPackage)
        ?LoadObject<UStaticMesh>(nullptr,*(CargoPackage+TEXT(".SM_MeshyTraffic_ISSCargoShuttle"))):nullptr;
    const auto* Collar=Cargo?Cargo->FindSocket(TEXT("DockingCollar")):nullptr;
    if (Collar && FVector::DotProduct(Collar->RelativeRotation.Vector(),-FVector::ForwardVector)>.999)
    {
        // Look at the PMA-2 side of the station so the last approach is visible.
        Station->SetRelativeRotation(FRotator(19.,-135.,-18.));
        SetNormalizedMesh(Transport,Cargo,nullptr,72.*TrafficScale);
        Transport->SetLightingChannels(false,true,true);
        const FTransform StationLocal=Station->GetRelativeTransform();
        const FVector Outward=StationLocal.TransformVectorNoScale(StationPma2Outward).GetSafeNormal();
        const FVector Up=StationLocal.TransformVectorNoScale(FVector::UpVector);
        const FQuat Rotation=FRotationMatrix::MakeFromXZ(Outward,Up).ToQuat();
        const FVector Ring=StationLocal.TransformPosition(StationPma2Center);
        const FVector CollarOffset=Rotation.RotateVector(Collar->RelativeLocation*Transport->GetRelativeScale3D());
        // The three visible guide prongs project beyond the flat contact ring.
        CargoDockPose=FTransform(Rotation,Ring+Outward*DockGuideClearance-CollarOffset);
    }
    else
    {
        SetNormalizedMesh(Transport,UPaxAssetLibrary::LoadShipMesh(2),
            UPaxMaterialLibrary::CreateHullInstance(this,FLinearColor(.44f,.55f,.62f),FLinearColor(.24f,.82f,1.f)),112.*TrafficScale);
    }
    InitializeRaidVisuals();
    UpdateFraming(ReferenceAspectRatio);
    // A local station fill preserves the Earth's day/night boundary while
    // revealing foreground trusses and modules against the planet's night side.
    Station->SetLightingChannels(false,true,true);
    auto* StationFill=NewObject<UPointLightComponent>(this,TEXT("TitleStationReadability"));
    AddInstanceComponent(StationFill);StationFill->SetupAttachment(Stage);
    StationFill->SetMobility(EComponentMobility::Movable);
    StationFill->SetRelativeLocation(CameraPosition+FVector(500,300,500));
    StationFill->SetIntensityUnits(ELightUnits::Lumens);StationFill->SetIntensity(480000.f);
    StationFill->SetAttenuationRadius(4500.f);StationFill->SetLightColor(FLinearColor(.74f,.84f,1.f));
    StationFill->SetLightingChannels(false,true,false);StationFill->SetCastShadows(false);
    StationFill->SetVisibility(bPresentationActive);StationFill->RegisterComponent();
    Stars->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere")));
    Stars->SetMaterial(0,UPaxMaterialLibrary::CreateStarInstance(this,FLinearColor(.48f,.61f,.8f),3.f));
    FRandomStream Random(714301);
    constexpr int32 StarCount = PLATFORM_ANDROID || PLATFORM_IOS ? 220 : 430;
    for (int32 Index=0;Index<StarCount;++Index)
    {
        const FVector Location(Random.FRandRange(-18000.f,18000.f),15000.,Random.FRandRange(-11000.f,11000.f));
        const float Radius=Index%31==0?18.f:Random.FRandRange(2.f,8.f);
        Stars->AddInstance(FTransform(FQuat::Identity,Location,FVector(Radius/50.f)));
    }
    UStaticMesh* Plane=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Plane.Plane"));
    for (int32 Index=0;Index<2;++Index)
    {
        UStaticMeshComponent* Nebula=NewObject<UStaticMeshComponent>(this);
        AddInstanceComponent(Nebula);Nebula->SetupAttachment(Stage);Nebula->SetMobility(EComponentMobility::Movable);
        Nebula->SetCollisionEnabled(ECollisionEnabled::NoCollision);Nebula->SetCastShadow(false);Nebula->SetCanEverAffectNavigation(false);
        Nebula->SetStaticMesh(Plane);Nebula->SetMaterial(0,UPaxMaterialLibrary::CreateNebulaInstance(this,
            Index==0?FLinearColor(.04f,.10f,.19f):FLinearColor(.095f,.075f,.14f),.32f));
        Nebula->SetRelativeTransform(FTransform(FRotator(0.,0.,90.+Index*28.),FVector(Index==0?-7500.:9000.,16000.,1500.),FVector(240.,150.,1.)));
        Nebula->RegisterComponent();
    }
    UpdateScene();
}
void APaxTitleSceneActor::UpdateScene()
{
    const double T=PresentationSeconds;
    Planet->SetRelativeLocation(PlanetCenter);Clouds->SetRelativeLocation(PlanetCenter);Atmosphere->SetRelativeLocation(PlanetCenter);
    Planet->SetRelativeRotation(FRotator(12.,-28.+T*.24,7.));
    Clouds->SetRelativeRotation(FRotator(12.,-28.+T*.32,7.));
    Atmosphere->SetRelativeRotation(FRotator(12.,-28.,7.));
    UpdateAmbientScene();
}

void APaxTitleSceneActor::UpdateFraming(double AspectRatio)
{
    if (FMath::IsNearlyEqual(FramedAspectRatio, AspectRatio, .0001)) { return; }
    FramedAspectRatio = AspectRatio;
    Camera->AspectRatio = static_cast<float>(AspectRatio);
    const UStaticMesh* Mesh = Station->GetStaticMesh();
    if (!Mesh) { return; }

    const FBoxSphereBounds Bounds = Mesh->GetBounds();
    const FTransform StationLocal = Station->GetRelativeTransform();
    const FVector Center = StationLocal.TransformPosition(Bounds.Origin);
    const FQuat ViewRotation = CameraOrientation.Quaternion();
    const double TanX = FMath::Tan(FMath::DegreesToRadians(CameraFov * .5));
    const double TanY = TanX / AspectRatio;
    const double CenterX = .46, CenterY = -.26;
    const double HalfWidth = .40, HalfHeight = .46;
    double Distance = 750.;
    for (int32 Corner = 0; Corner < 8; ++Corner)
    {
        const FVector Delta((Corner & 1) ? Bounds.BoxExtent.X : -Bounds.BoxExtent.X,
            (Corner & 2) ? Bounds.BoxExtent.Y : -Bounds.BoxExtent.Y,
            (Corner & 4) ? Bounds.BoxExtent.Z : -Bounds.BoxExtent.Z);
        const FVector Offset = ViewRotation.UnrotateVector(StationLocal.TransformVector(Delta));
        // Perspective may make near corners wider than the back of the station.
        Distance = FMath::Max3(Distance,
            FMath::Abs(Offset.Y / TanX - CenterX * Offset.X) / HalfWidth - Offset.X,
            FMath::Abs(Offset.Z / TanY - CenterY * Offset.X) / HalfHeight - Offset.X);
    }
    const FVector Frame = CameraPosition + ViewRotation.RotateVector(
        FVector(Distance, CenterX * Distance * TanX, CenterY * Distance * TanY)) - Center;
    StationFrame->SetRelativeLocation(Frame);
    CameraBaseRelativeLocation=CameraPosition-Frame;
    Camera->SetRelativeLocation(CameraBaseRelativeLocation);
    Camera->SetRelativeRotation(CameraBaseRelativeRotation);
    UpdateCameraImpact(FMath::Fmod(PresentationSeconds,RaidCycle));
}

void APaxTitleSceneActor::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
    if (bPresentationActive && GetWorld())
    {
        if (const auto* Client = GetWorld()->GetGameViewport(); Client && Client->Viewport)
        {
            const FIntPoint Size = Client->Viewport->GetSizeXY();
            if (Size.X > 0 && Size.Y > 0) { UpdateFraming(static_cast<double>(Size.X) / Size.Y); }
        }
    }
    Camera->GetCameraView(DeltaTime, OutResult);
}

void APaxTitleSceneActor::AnimateDockedCargo(double T)
{
    const FTransform& DockPose=CargoDockPose.GetValue();
    const FQuat DockFacing=DockPose.GetRotation();
    const FVector Dock=DockPose.GetLocation();
    const FVector Outward=DockFacing.GetForwardVector();
    const FVector Up=DockFacing.GetUpVector();
    const FVector Side=DockFacing.GetRightVector();
    const FVector ApproachSpace=Dock+Outward*(250.*TrafficScale);
    FVector Position=Dock;
    FQuat Facing=DockFacing;
    if (T<DockStart)
    {
        AmbientPhase=EAmbientPhase::TransportApproach;
        if (T<FinalApproachStart)
        {
            const FVector Entry=ApproachSpace+(Outward*240.+Side*460.-Up*80.)*TrafficScale;
            const double Progress=(T-DockApproachStart)/(FinalApproachStart-DockApproachStart);
            Position=FlightPoint(Entry,ApproachSpace,Progress,Up*(110.*TrafficScale));
            const FQuat TransitFacing=FRotationMatrix::MakeFromXZ(ApproachSpace-Entry,Up).ToQuat();
            Facing=FQuat::Slerp(TransitFacing,DockFacing,FMath::SmoothStep(.35,1.,Progress));
        }
        else
        {
            const double Progress=(T-FinalApproachStart)/(DockStart-FinalApproachStart);
            Position=FMath::Lerp(ApproachSpace,Dock,FMath::SmoothStep(0.,1.,Progress));
        }
    }
    else if (T<DepartureStart)
    {
        AmbientPhase=EAmbientPhase::TransportDocked;
    }
    else
    {
        AmbientPhase=EAmbientPhase::TransportDeparture;
        if (T<DepartureTurn)
        {
            const double Progress=(T-DepartureStart)/(DepartureTurn-DepartureStart);
            Position=FMath::Lerp(Dock,ApproachSpace,FMath::SmoothStep(0.,1.,Progress));
        }
        else
        {
            const FVector Exit=ApproachSpace+(Outward*350.-Side*580.+Up*110.)*TrafficScale;
            const double Progress=(T-DepartureTurn)/(DepartureEnd-DepartureTurn);
            Position=FlightPoint(ApproachSpace,Exit,Progress,Up*(90.*TrafficScale));
            const FQuat TransitFacing=FRotationMatrix::MakeFromXZ(Exit-ApproachSpace,Up).ToQuat();
            Facing=FQuat::Slerp(DockFacing,TransitFacing,FMath::SmoothStep(0.,.7,Progress));
        }
    }
    Transport->SetRelativeLocationAndRotation(Position,Facing);
}

void APaxTitleSceneActor::InitializeRaidVisuals()
{
    const auto LoadHull=[](const FString& Path)->UStaticMesh*
    {
        if (Path.IsEmpty() || !FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(Path))) {return nullptr;}
        return LoadObject<UStaticMesh>(nullptr,*Path);
    };
    UStaticMesh* LeadMesh=LoadHull(TEXT("/Game/Pax/Meshy/CruisersAndRaid/SM_MeshyRaidCutlass.SM_MeshyRaidCutlass"));
    if (!LeadMesh) {LeadMesh=LoadHull(FPaxShipVisualCatalog::OptionalHullAssetPath(3009));}
    UStaticMesh* WingMesh=LoadHull(FPaxShipVisualCatalog::OptionalHullAssetPath(3034));
    UStaticMesh* TurretMesh=LoadHull(TEXT("/Game/Pax/TitleAssets/Meshy20261128/SM_ISSPointDefenseTurret.SM_ISSPointDefenseTurret"));
    SetNormalizedMesh(Raider,LeadMesh?LeadMesh:UPaxAssetLibrary::LoadShipMesh(0),LeadMesh?nullptr:
        UPaxMaterialLibrary::CreateHullInstance(this,FLinearColor(.30f,.27f,.36f),RaiderBolt),HullRadii[0]);
    SetNormalizedMesh(WingRaider,WingMesh?WingMesh:UPaxAssetLibrary::LoadShipMesh(1),WingMesh?nullptr:
        UPaxMaterialLibrary::CreateHullInstance(this,FLinearColor(.37f,.34f,.61f),FLinearColor(.78f,.33f,1.f)),HullRadii[1]);
    for (auto* Hull:{Raider.Get(),WingRaider.Get()}) {Hull->SetLightingChannels(false,true,true);}
    SetNormalizedMesh(DefenseTurret,TurretMesh,nullptr,DefenseTurretRadius);
    SetNormalizedMesh(SecondDefenseTurret,TurretMesh,nullptr,DefenseTurretRadius);
    for (int32 Index=0;Index<2;++Index)
    {
        auto* Turret=Index==0?DefenseTurret.Get():SecondDefenseTurret.Get();
        Turret->SetRelativeLocation(RaidBattery(Index));
        Turret->SetRelativeRotation(FRotator::ZeroRotator);
        Turret->SetLightingChannels(false,true,true);
        Turret->SetCastShadow(false);
    }
#if PLATFORM_ANDROID || PLATFORM_IOS
    for (auto* Component:{Transport.Get(),Raider.Get(),WingRaider.Get()})
        if (UStaticMesh* Mesh=Component->GetStaticMesh()) {Component->SetForcedLodModel(Mesh->GetNumLODs());}
#endif

    UStaticMesh* Sphere=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    UStaticMesh* BeamCoreMesh=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    auto* StationGlow=UPaxMaterialLibrary::CreateStarInstance(this,StationBolt,7.f);
    auto* RaiderGlow=UPaxMaterialLibrary::CreateStarInstance(this,RaiderBolt,6.f);
    auto* StationCore=UPaxMaterialLibrary::CreateEmissiveMID(this,StationBolt*12.f,TEXT("Color"));
    auto* RaiderCoreMaterial=UPaxMaterialLibrary::CreateEmissiveMID(this,RaiderBolt*12.f,TEXT("Color"));
    SetNormalizedMesh(RaiderExhaust,Sphere,RaiderGlow,1.);
    SetNormalizedMesh(WingExhaust,Sphere,UPaxMaterialLibrary::CreateStarInstance(this,FLinearColor(.36f,.48f,1.f),8.f),1.);
    for (auto* Beam:{DefensePulse.Get(),SecondDefensePulse.Get(),DefenseMuzzle.Get(),SecondDefenseMuzzle.Get()})
        SetNormalizedMesh(Beam,Sphere,StationGlow,1.);
    for (auto* Beam:{RaiderPulse.Get(),RaiderMuzzle.Get()})
        SetNormalizedMesh(Beam,Sphere,RaiderGlow,1.);
    SetNormalizedMesh(DefensePulseCore,BeamCoreMesh,StationCore,1.);
    SetNormalizedMesh(SecondDefensePulseCore,BeamCoreMesh,StationCore,1.);
    SetNormalizedMesh(RaiderPulseCore,BeamCoreMesh,RaiderCoreMaterial,1.);
    for (auto* Core:{DefensePulseCore.Get(),SecondDefensePulseCore.Get(),RaiderPulseCore.Get()})
        Core->SetDepthPriorityGroup(SDPG_Foreground);
    SetNormalizedMesh(ImpactCore,Sphere,UPaxMaterialLibrary::CreateStarInstance(this,FLinearColor(1.f,.57f,.26f),6.f),1.);
    if (auto* Ring=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Pax/VFX/M_PaxRippleRing.M_PaxRippleRing")))
    {
        SetNormalizedMesh(ImpactRing,LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Plane.Plane")),
            UMaterialInstanceDynamic::Create(Ring,this),1.);
    }
    RuptureBurst->SetAsset(LoadObject<UNiagaraSystem>(nullptr,
        TEXT("/Game/Pax/VFX/NS_Title_HullRupture.NS_Title_HullRupture")));

    RaidDebris.LoadOptionalMeshes(*this);
    UStaticMesh* FallbackFragment=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    for (const int32 Faction:HullFactions)
        if (auto* Batch=RaidDebris.SetFactionMesh(*this,Faction,FallbackFragment))
            Batch->SetLightingChannels(false,true,true);
}

void APaxTitleSceneActor::ClearRaidVisuals()
{
    for (auto* Mesh:{Raider.Get(),WingRaider.Get(),RaiderExhaust.Get(),WingExhaust.Get(),
        DefensePulse.Get(),SecondDefensePulse.Get(),RaiderPulse.Get(),DefensePulseCore.Get(),SecondDefensePulseCore.Get(),
        RaiderPulseCore.Get(),DefenseMuzzle.Get(),SecondDefenseMuzzle.Get(),
        RaiderMuzzle.Get(),ImpactCore.Get(),ImpactRing.Get()})
        SetVisible(*Mesh,false);
    if (RaidDebris.NumActive()>0) {RaidDebris.Clear();}
    if (RuptureBurst->IsVisible())
    {
        RuptureBurst->DeactivateImmediate();
        RuptureBurst->SetVisibility(false);
    }
}

void APaxTitleSceneActor::AnimateRaid(double T,double Previous)
{
    UStaticMeshComponent* Hulls[]={Raider.Get(),WingRaider.Get()};
    UStaticMeshComponent* Exhausts[]={RaiderExhaust.Get(),WingExhaust.Get()};
    for (int32 Index=0;Index<UE_ARRAY_COUNT(Hulls);++Index)
    {
        auto& Hull=*Hulls[Index];
        auto& Exhaust=*Exhausts[Index];
        const bool Visible=Hull.GetStaticMesh()&&T>=RaiderStart+Index*WingDelay&&T<HullBreakTimes[Index];
        SetVisible(Hull,Visible);
        SetVisible(Exhaust,Visible&&Exhaust.GetStaticMesh());
        if (Visible)
        {
            const FTransform Pose=RaidPose(Index,T);
            Hull.SetRelativeLocationAndRotation(Pose.GetLocation(),Pose.GetRotation());
            if (Exhaust.IsVisible())
            {
                const double Thrust=(T<DefenseStart||T>=RetreatStart?1.:.52)+.10*FMath::Sin(T*31.+Index);
                const double Length=HullRadii[Index]*Thrust;
                const FVector Trail=Pose.GetLocation()-Pose.GetUnitAxis(EAxis::X)*(HullRadii[Index]*.67+Length*.5);
                const double Radius=Exhaust.GetStaticMesh()->GetBounds().BoxExtent.GetMax();
                Exhaust.SetRelativeLocationAndRotation(Trail,Pose.GetRotation());
                Exhaust.SetRelativeScale3D(FVector(Length*.5,3.1,3.1)/Radius);
            }
        }
    }
    if (T<DefenseStart) {AmbientPhase=EAmbientPhase::RaiderApproach;}
    else if (T<RetreatStart) {AmbientPhase=EAmbientPhase::Defense;}
    else if (T<HullBreakTimes[1]) {AmbientPhase=EAmbientPhase::RaiderRetreat;}

    const auto Endpoints=[](const FTitleShot& Shot)
    {
        const FVector Battery=RaidBattery(Shot.BatteryIndex);
        const FVector Craft=RaidPose(Shot.RaiderIndex,Shot.FireAt+(Shot.bStation?LaserFlightSeconds:0.)).GetLocation();
        const FVector Rim=Craft+(Battery-Craft).GetSafeNormal()*HullRadii[Shot.RaiderIndex]*.65;
        const FVector Target=Shot.bBreaksHull?Craft:Rim;
        const FVector Muzzle=Shot.bStation?DefenseTurretMuzzle(Shot.BatteryIndex,Target):Battery;
        return Shot.bStation?TPair<FVector,FVector>(Muzzle,Target)
                            :TPair<FVector,FVector>(Rim,Battery);
    };
    const FTitleShot* StationShots[2]={};
    const FTitleShot* AttackerShot=nullptr;
    const FTitleShot* Impact=nullptr;
    double DebrisClock=Previous;
    for (int32 Index=0;Index<UE_ARRAY_COUNT(RaidShots);++Index)
    {
        const auto& Shot=RaidShots[Index];
        const double HitAt=Shot.FireAt+LaserFlightSeconds;
        if (!Hulls[Shot.RaiderIndex]->GetStaticMesh()) {continue;}
        if (T>=Shot.FireAt && T<HitAt) { (Shot.bStation?StationShots[Shot.BatteryIndex]:AttackerShot)=&Shot; }
        if (T>=HitAt && T-HitAt<(Shot.bBreaksHull?RuptureSeconds:ImpactSeconds)
            && (!Impact||!Impact->bBreaksHull||Shot.bBreaksHull)) {Impact=&Shot;}
        const bool bFired=Previous<Shot.FireAt && T>=Shot.FireAt && T-Shot.FireAt<.24;
        const bool bHit=Previous<HitAt && T>=HitAt;
        if (bHit && Shot.bBreaksHull)
        {
            RaidDebris.Advance(float(HitAt-DebrisClock));DebrisClock=HitAt;
            const auto ShotPath=Endpoints(Shot);
            const FVector Position=ShotPath.Value;
            const FVector ImpulseDirection=StationFrame->GetComponentTransform()
                .TransformVectorNoScale((ShotPath.Value-ShotPath.Key).GetSafeNormal()).GetSafeNormal();
            const uint64 Cycle=uint64(FMath::FloorToDouble(PresentationSeconds/RaidCycle));
            RaidDebris.Burst(HullFactions[Shot.RaiderIndex],StationFrame->GetComponentTransform().TransformPosition(Position),
                HullRadii[Shot.RaiderIndex]*2.35,(Cycle<<32)|uint64(Index+1),12,ImpulseDirection);
            if (RuptureBurst->GetAsset() && T-HitAt<.24)
            {
                RuptureBurst->SetRelativeLocation(Position);
                RuptureBurst->SetVisibility(true);
                RuptureBurst->Activate(true);
            }
        }
        if (bFired || (bHit && T-HitAt<.24))
        {
            if (auto* Audio=UPaxGameAudioSubsystem::Get(this))
            {
                if (bFired) {Audio->PlayCue(Shot.bStation?EPaxAudioCue::TitleDefenseLaser:EPaxAudioCue::TitleRaiderLaser,TEXT("TitleRaidFire"),Index);}
                if (bHit && T-HitAt<.24)
                {
                    Audio->PlayCue(Shot.bBreaksHull?EPaxAudioCue::TitleHullRupture:EPaxAudioCue::ShieldImpact,TEXT("TitleRaidImpact"),Index);
                }
            }
        }
    }
    RaidDebris.Advance(float(T-DebrisClock));

    const auto AimTurret=[&](int32 Index,const FTitleShot* ActiveShot)
    {
        auto* Turret=Index==0?DefenseTurret.Get():SecondDefenseTurret.Get();
        if (!Turret||!Turret->GetStaticMesh()) {return;}
        int32 TargetIndex=ActiveShot?ActiveShot->RaiderIndex:Index;
        if (!Hulls[TargetIndex]->IsVisible()) {TargetIndex=1-TargetIndex;}
        if (!Hulls[TargetIndex]->IsVisible()) {return;}
        const FVector Target=ActiveShot
            ?RaidPose(TargetIndex,ActiveShot->FireAt+LaserFlightSeconds).GetLocation()
            :Hulls[TargetIndex]->GetRelativeLocation();
        const FVector Direction=(Target-Turret->GetRelativeLocation()).GetSafeNormal();
        if (!Direction.IsNearlyZero())
        {
            Turret->SetRelativeRotation(FRotationMatrix::MakeFromXZ(Direction,FVector::UpVector).Rotator());
        }
    };
    AimTurret(0,StationShots[0]);
    AimTurret(1,StationShots[1]);

    const auto DrawBeam=[&](UStaticMeshComponent& Beam,UStaticMeshComponent& Core,UStaticMeshComponent& Muzzle,const FTitleShot* Shot)
    {
        SetVisible(Beam,Shot&&Beam.GetStaticMesh());
        SetVisible(Core,Shot&&Core.GetStaticMesh());
        const double Age=Shot?T-Shot->FireAt:MuzzleSeconds;
        SetVisible(Muzzle,Shot&&Muzzle.GetStaticMesh()&&Age<MuzzleSeconds);
        if (!Shot || !Beam.IsVisible() || !Core.IsVisible()) {return;}
        const auto Path=Endpoints(*Shot);
        const double Progress=Age/LaserFlightSeconds;
        const FVector Tip=FMath::Lerp(Path.Key,Path.Value,Progress);
        const FVector Tail=FMath::Lerp(Path.Key,Path.Value,FMath::Max(0.,Progress-.78));
        const FVector Direction=(Path.Value-Path.Key).GetSafeNormal();
        const double MeshRadius=FMath::Max(1.,double(Beam.GetStaticMesh()->GetBounds().BoxExtent.GetMax()));
        Beam.SetRelativeLocationAndRotation((Tip+Tail)*.5,Direction.Rotation());
        const double Thickness=Shot->bStation?13.:10.;
        Beam.SetRelativeScale3D(FVector(FMath::Max(1.,FVector::Dist(Tip,Tail)*.5),Thickness,Thickness)/MeshRadius);
        const FVector CoreExtent=Core.GetStaticMesh()->GetBounds().BoxExtent;
        const double CoreRadius=FMath::Max(1.,double(FMath::Min(CoreExtent.X,CoreExtent.Y)));
        const double CoreHalfLength=FMath::Max(1.,double(CoreExtent.Z));
        const double CoreThickness=Shot->bStation?7.:5.5;
        Core.SetRelativeLocationAndRotation((Tip+Tail)*.5,FRotationMatrix::MakeFromZ(Direction).Rotator());
        Core.SetRelativeScale3D(FVector(CoreThickness/CoreRadius,CoreThickness/CoreRadius,
            FVector::Dist(Tip,Tail)/(2.*CoreHalfLength)));
        if (Muzzle.IsVisible())
        {
            Muzzle.SetRelativeLocation(Path.Key);
            Muzzle.SetRelativeScale3D(FVector(FMath::Lerp(18.,5.,Age/MuzzleSeconds)/MeshRadius));
        }
    };
    DrawBeam(*DefensePulse,*DefensePulseCore,*DefenseMuzzle,StationShots[0]);
    DrawBeam(*SecondDefensePulse,*SecondDefensePulseCore,*SecondDefenseMuzzle,StationShots[1]);
    DrawBeam(*RaiderPulse,*RaiderPulseCore,*RaiderMuzzle,AttackerShot);

    SetVisible(*ImpactRing,Impact&&ImpactRing->GetStaticMesh());
    const double Age=Impact?T-Impact->FireAt-LaserFlightSeconds:RuptureSeconds;
    const bool bRupture=Impact&&Impact->bBreaksHull;
    SetVisible(*ImpactCore,Impact&&ImpactCore->GetStaticMesh()&&Age<(bRupture?.24:.12));
    if (Impact)
    {
        const FVector Position=Endpoints(*Impact).Value-CameraOrientation.Vector()*8.;
        if (ImpactCore->IsVisible())
        {
            ImpactCore->SetRelativeLocation(Position);
            ImpactCore->SetRelativeScale3D(FVector(FMath::Lerp(bRupture?.43:.24,.06,Age/(bRupture?.24:.12))));
        }
        if (ImpactRing->IsVisible())
        {
            const double Life=bRupture?RuptureSeconds:ImpactSeconds;
            const double Progress=FMath::Clamp(Age/Life,0.,1.);
            ImpactRing->SetRelativeLocationAndRotation(Position,FQuat::FindBetweenNormals(FVector::UpVector,-CameraOrientation.Vector()));
            ImpactRing->SetRelativeScale3D(FVector(FMath::Lerp(bRupture?.51:.24,bRupture?2.35:1.02,Progress)));
            if (auto* Material=Cast<UMaterialInstanceDynamic>(ImpactRing->GetMaterial(0)))
            {
                const FLinearColor Color=bRupture?RuptureColor:(Impact->bStation?StationBolt:RaiderBolt);
                Material->SetVectorParameterValue(TEXT("Color"),Color*float(1.-FMath::SmoothStep(.23,1.,Progress)));
            }
        }
    }
}

void APaxTitleSceneActor::UpdateAmbientScene()
{
    const double T = FMath::Fmod(PresentationSeconds, AmbientCycle);
    const bool bActive = bPresentationActive && !bReduceMotion;
    const bool bTransport = bActive && Transport->GetStaticMesh() && T >= DockApproachStart && T < DepartureEnd;
    const double RaidTime=FMath::Fmod(PresentationSeconds,RaidCycle);
    const double Previous=RaidTime-(PresentationSeconds-LastRaidUpdateSeconds);
    LastRaidUpdateSeconds=PresentationSeconds;
    SetVisible(*Transport, bTransport);
    AmbientPhase = EAmbientPhase::Quiet;
    const FQuat ViewRotation = CameraOrientation.Quaternion();
    const auto TrafficOffset = [&ViewRotation](double Forward, double Right, double Up)
    {
        return ViewRotation.RotateVector(FVector(Forward, Right, Up) * TrafficScale);
    };

    if (bTransport && CargoDockPose.IsSet())
    {
        AnimateDockedCargo(T);
    }
    else if (bTransport)
    {
        const FVector Entry = TrafficOffset(-330., 950., -310.);
        const FVector Dock = TrafficOffset(-140., 45., -135.);
        const FVector Exit = TrafficOffset(370., 1150., -380.);
        const FQuat DockFacing = (Dock - Entry).Rotation().Quaternion();
        FVector Position = Dock;
        FQuat Facing = DockFacing;
        if (T < DockStart)
        {
            AmbientPhase = EAmbientPhase::TransportApproach;
            Position = FlightPoint(Entry, Dock, (T - DockApproachStart) / (DockStart - DockApproachStart),
                TrafficOffset(-150., 0., -85.));
        }
        else if (T < DepartureStart)
        {
            AmbientPhase = EAmbientPhase::TransportDocked;
        }
        else
        {
            AmbientPhase = EAmbientPhase::TransportDeparture;
            const double Alpha = (T - DepartureStart) / (DepartureEnd - DepartureStart);
            Position = FlightPoint(Dock, Exit, Alpha, TrafficOffset(-180., 0., -110.));
            Facing = FQuat::Slerp(DockFacing, (Exit - Dock).Rotation().Quaternion(), FMath::SmoothStep(0., .7, Alpha));
        }
        Transport->SetRelativeLocationAndRotation(Position, Facing);
    }

    TrafficPhase=AmbientPhase;
    if (bActive && RaidTime>=RaiderStart && RaidTime<RaidEnd) {AnimateRaid(RaidTime,Previous);}
    else {ClearRaidVisuals();}
    UpdateCameraImpact(RaidTime);
}

void APaxTitleSceneActor::UpdateCameraImpact(double RaidSeconds)
{
    FVector LocationImpulse=FVector::ZeroVector;
    FRotator RotationImpulse=FRotator::ZeroRotator;
    if (bPresentationActive&&!bReduceMotion)
    {
        constexpr double ImpulseLife=.72;
        for (const FTitleShot& Shot:RaidShots)
        {
            const double Age=RaidSeconds-(Shot.FireAt+LaserFlightSeconds);
            if (Age<0.||Age>=ImpulseLife) {continue;}
            const double Envelope=FMath::Exp(-Age*4.5)*(Shot.bBreaksHull?1.:(Shot.bStation?.26:.18));
            const double Phase=Age*2.*UE_PI*4.0;
            const double Wave=FMath::Cos(Phase);
            LocationImpulse+=FVector(-6.4*Envelope*Wave,
                2.6*Envelope*FMath::Sin(Phase),1.4*Envelope*FMath::Cos(Phase*.72));
            RotationImpulse.Pitch+=.25*Envelope*FMath::Sin(Phase);
            RotationImpulse.Yaw+=.35*Envelope*Wave;
            RotationImpulse.Roll+=1.2*Envelope*Wave;
        }
    }
    LocationImpulse=LocationImpulse.GetClampedToMaxSize(8.);
    RotationImpulse.Pitch=FMath::Clamp(RotationImpulse.Pitch,-.25,.25);
    RotationImpulse.Yaw=FMath::Clamp(RotationImpulse.Yaw,-.25,.25);
    RotationImpulse.Roll=FMath::Clamp(RotationImpulse.Roll,-.82,.82);
    Camera->SetRelativeLocation(CameraBaseRelativeLocation+LocationImpulse);
    Camera->SetRelativeRotation(CameraBaseRelativeRotation+RotationImpulse);
}
void APaxTitleSceneActor::SetPresentationActive(bool bActive,bool bReducedMotion)
{
    if (bPresentationActive==bActive&&bReduceMotion==bReducedMotion&&(!bActive||bBuilt)) {return;}
    bPresentationActive=bActive;bReduceMotion=bReducedMotion;
    if (bActive&&!bBuilt) {BuildScene();}
    SetActorHiddenInGame(!bActive);SetActorTickEnabled(bActive&&!bReducedMotion);
    KeyLight->SetVisibility(bActive);FillLight->SetVisibility(bActive);
    for(UPointLightComponent* Light:TInlineComponentArray<UPointLightComponent*>(this))Light->SetVisibility(bActive);
    if (bActive) {UpdateScene();}
    else {UpdateAmbientScene();}
}
void APaxTitleSceneActor::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    if (!bPresentationActive||bReduceMotion||!FMath::IsFinite(DeltaTime)||DeltaTime<=0.f) {return;}
    PresentationSeconds+=FMath::Min(double(DeltaTime),2.);UpdateScene();
}
