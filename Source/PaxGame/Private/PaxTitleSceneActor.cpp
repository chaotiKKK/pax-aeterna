#include "PaxTitleSceneActor.h"
#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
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
    const FVector PlanetCenter(-1850., 0., -660.);
    constexpr double PlanetRadius = 1850.;
    constexpr double StationRadius = 270.;
    constexpr double TrafficScale = StationRadius / 570.;
    const FVector CameraPosition(0., -6000., 900.);
    const FRotator CameraOrientation(-8., 90., 0.);
    constexpr double ReferenceAspectRatio = 16. / 9.;
    constexpr double CameraFov = 55.;
    // The title runs this authored flight and effects track at half speed.
    constexpr double RaidTimeScale = 2.;
    constexpr double RaidCycle = 16.;
    constexpr double RaiderStart = 3.2;
    constexpr double WingDelay = .56;
    constexpr double DefenseStart = 5.20;
    constexpr double RetreatStart = 10.03;
    constexpr double RaidEnd = 13.8;
    constexpr double LaserFlightSeconds = .28;
    constexpr double MuzzleSeconds = .16;
    constexpr double DefenderRadius = 38.;
    constexpr double DefenderMuzzleLength = 36.;
    constexpr double LeadBreakShot = 7.34;
    constexpr double WingBreakShot = 11.31;
    constexpr double HullBreakTimes[] = {LeadBreakShot+LaserFlightSeconds,WingBreakShot+LaserFlightSeconds};
    constexpr double HullRadii[] = {103.*TrafficScale,92.*TrafficScale};
    constexpr int32 HullFactions[] = {0,2};
    constexpr double ImpactSeconds = .34;
    constexpr double RuptureSeconds = .76;
    const FLinearColor DefenderBolt(.20f,.92f,1.0f);
    const FLinearColor RaiderBolt(1.0f,.26f,.075f);
    const FLinearColor RuptureColor(1.0f,.43f,.11f);
    const FLinearColor ShuttleWarpColor(.24f,.82f,1.0f);
    const FLinearColor FreighterWarpColor(1.0f,.62f,.24f);
    const FLinearColor BeaconRed(1.0f,.22f,.16f);
    const FLinearColor BeaconCyan(.20f,.82f,1.0f);
    const FLinearColor BeaconAmber(1.0f,.68f,.28f);
    constexpr double TitlePi = 3.14159265358979323846;

    // Station-relative title offset in camera-aligned stage units (same scaling as
    // the raid lanes). Positive Forward points away from the camera, positive
    // Right to screen-right and positive Up to screen-top.
    FVector TitleOffset(double Forward,double Right,double Up)
    {
        return CameraOrientation.RotateVector(FVector(Forward,Right,Up)*TrafficScale);
    }
    struct FTitleShot
    {
        double FireAt;
        int32 RaiderIndex;
        bool bDefender;
        bool bBreaksHull = false;
        int32 DefenderIndex = 0;
    };
    constexpr FTitleShot RaidShots[] = {
        {4.99,0,false},{5.20,0,true},{5.34,0,true,false,1},{5.66,1,false},
        {6.03,0,false},{6.04,0,true},{6.13,1,true,false,1},
        {7.18,0,true},{LeadBreakShot,0,true,true,1},
        {8.34,1,false},{9.03,1,true},{9.66,1,false},
        {10.14,1,true},{10.32,1,true,false,1},
        {11.15,1,true},{WingBreakShot,1,true,true,1}
    };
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

    FVector DefenderPosition(int32 Index, double Seconds)
    {
        const double Drift = FMath::Sin(Seconds * .42 + Index);
        return RaidOffset(920. + Index * 190., -470. + Index * 220. + 55. * Drift,
            710. + Index * 125. + 40. * Drift);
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
        // Keep the entire interception beyond the station's rear bounds and above the trusses.
        const FVector Entry=RaidOffset(1110.+Wing*220.,1360.+Wing*40.,830.-Wing*245.);
        const FVector Attack=RaidOffset(1020.+Wing*180.,565.+Wing*220.,890.-Wing*240.);
        const FVector Exit=RaidOffset(1430.,1310.+Wing*220.,765.-Wing*220.);
        const FVector Interceptor=DefenderPosition(0, Seconds);
        FVector Position=Attack;
        FVector Heading=Interceptor-Attack;
        double Bank=0.;
        if (Seconds<DefenseStart)
        {
            const double Progress=(Seconds-RaiderStart-Wing*WingDelay)/(DefenseStart-RaiderStart-Wing*WingDelay);
            Position=FlightPoint(Entry,Attack,Progress,RaidOffset(-70.,Wing*65.,35.));
            Heading=FMath::Lerp((Attack-Entry).GetSafeNormal(),(Interceptor-Attack).GetSafeNormal(),
                FMath::SmoothStep(.35,1.,Progress));
            Bank=(Wing==0. ? -18. : 18.)*FMath::Sin(FMath::Clamp(Progress,0.,1.)*UE_PI);
        }
        else if (Seconds<RetreatStart)
        {
            const double Age=Seconds-DefenseStart;
            Position+=RaidAttackOffset(Index,Age);
            Heading=Interceptor-Position;
            Bank=(Wing==0. ? -34. : 42.)*FMath::Sin(Age*2.35+Wing*.4);
        }
        else
        {
            const double Progress=(Seconds-RetreatStart)/(RaidEnd-RetreatStart);
            const double HoldAge=RetreatStart-DefenseStart;
            const FVector Departure=Attack+RaidAttackOffset(Index,HoldAge);
            Position=FlightPoint(Departure,Exit,Progress,RaidOffset(85.,45.,80.));
            Heading=FMath::Lerp((Interceptor-Departure).GetSafeNormal(),(Exit-Departure).GetSafeNormal(),FMath::SmoothStep(0.,.55,Progress));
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
    DefenseCruiser=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TitleDefenseCruiser"));DefenseCruiser->SetupAttachment(StationFrame);
    SecondDefenseCruiser=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TitleSecondDefenseCruiser"));SecondDefenseCruiser->SetupAttachment(StationFrame);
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
    const TArray<USceneComponent*> MovableComponents={Stage.Get(),StationFrame.Get(),Planet.Get(),Clouds.Get(),
        Atmosphere.Get(),Station.Get(),DefenseCruiser.Get(),SecondDefenseCruiser.Get(),Raider.Get(),WingRaider.Get(),RaiderExhaust.Get(),WingExhaust.Get(),
        DefensePulse.Get(),SecondDefensePulse.Get(),RaiderPulse.Get(),DefensePulseCore.Get(),SecondDefensePulseCore.Get(),RaiderPulseCore.Get(),
        DefenseMuzzle.Get(),SecondDefenseMuzzle.Get(),RaiderMuzzle.Get(),ImpactCore.Get(),ImpactRing.Get(),RuptureBurst.Get(),
        Stars.Get(),KeyLight.Get(),FillLight.Get()};
    for (USceneComponent* Component:MovableComponents)
    {Component->SetMobility(EComponentMobility::Movable);}
    KeyLight->SetIntensity(19.f);KeyLight->SetLightColor(FLinearColor(1.f,.96f,.9f));
    KeyLight->SetSpecularScale(.18f);
    KeyLight->SetRelativeRotation(FRotator(-32.f,52.f,0.f));KeyLight->SetCastShadows(false);
    FillLight->SetIntensity(6.f);FillLight->SetLightColor(FLinearColor(.60f,.76f,1.f));
    FillLight->SetRelativeRotation(FRotator(-8.f,112.f,0.f));FillLight->SetCastShadows(false);
    for (auto* Light:{KeyLight.Get(),FillLight.Get()})
    {Light->SetLightingChannels(false,false,true);Light->SetVisibility(false);Light->SetAtmosphereSunLight(false);}
    Stars->SetCollisionEnabled(ECollisionEnabled::NoCollision);Stars->SetCastShadow(false);Stars->SetCanEverAffectNavigation(false);
    auto ConfigureDisplayMesh=[this](UStaticMeshComponent* Mesh)
    {
        Mesh->SetupAttachment(StationFrame);
        Mesh->SetMobility(EComponentMobility::Movable);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetGenerateOverlapEvents(false);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->SetCastShadow(false);
        Mesh->SetVisibility(false);
    };
    for (int32 Index=0;Index<BeaconCount;++Index)
    {
        auto* Beacon=CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("TitleBeacon%d"),Index));
        ConfigureDisplayMesh(Beacon);
        BeaconMeshes.Add(Beacon);
    }
    for (int32 Index=0;Index<TrafficCount;++Index)
    {
        auto* Hull=CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("TitleTraffic%dHull"),Index));
        auto* Trail=CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("TitleTraffic%dTrail"),Index));
        auto* Flash=CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("TitleTraffic%dFlash"),Index));
        ConfigureDisplayMesh(Hull);ConfigureDisplayMesh(Trail);ConfigureDisplayMesh(Flash);
        TrafficHullMeshes.Add(Hull);TrafficTrailMeshes.Add(Trail);TrafficFlashMeshes.Add(Flash);
    }
    for (auto* Mesh : {Raider.Get(),WingRaider.Get(),RaiderExhaust.Get(),WingExhaust.Get(),
        DefenseCruiser.Get(),SecondDefenseCruiser.Get(),DefensePulse.Get(),SecondDefensePulse.Get(),RaiderPulse.Get(),DefensePulseCore.Get(),SecondDefensePulseCore.Get(),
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
    if (AtmosphereMaterial) {AtmosphereMaterial->SetVectorParameterValue(TEXT("Color"),FLinearColor(.16f,.56f,1.3f));AtmosphereMaterial->SetScalarParameterValue(TEXT("Density"),.82f);}
    // Keep the translucent shell facets outside the denser imported core.
    UStaticMesh* ShellMesh=ImportedEarth?Mesh:UPaxAssetLibrary::LoadPlanetMesh(1);
    SetNormalizedMesh(Atmosphere,ShellMesh,AtmosphereMaterial,PlanetRadius*1.026);
    Atmosphere->SetForcedLodModel(1);
    UMaterialInstanceDynamic* CloudMaterial=TitleLayer(this,TEXT("M_Title_Clouds"),true);
    if (CloudMaterial) {CloudMaterial->SetVectorParameterValue(TEXT("Color"),FLinearColor::White);CloudMaterial->SetScalarParameterValue(TEXT("Density"),.24f);CloudMaterial->SetScalarParameterValue(TEXT("Speed"),0.f);}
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
    Station->SetRelativeRotation(FRotator(19.,-135.,-18.));
    InitializeRaidVisuals();
    InitializeTraffic();
    InitializeBeacons();
    UpdateFraming(ReferenceAspectRatio);

    // Keep the solar wings and trusses legible independently of the Earth's terminator.
    Station->SetLightingChannels(false,true,true);
    auto* StationFill=NewObject<UPointLightComponent>(this,TEXT("TitleStationFill"));
    AddInstanceComponent(StationFill);
    StationFill->SetupAttachment(Stage);
    StationFill->SetMobility(EComponentMobility::Movable);
    StationFill->SetRelativeLocation(CameraPosition+CameraOrientation.RotateVector(FVector(230.,-220.,420.)));
    StationFill->SetIntensityUnits(ELightUnits::Lumens);
    StationFill->SetIntensity(7200.f);
    StationFill->SetAttenuationRadius(1700.f);
    StationFill->SetLightColor(FColor(196,218,255));
    StationFill->SetLightingChannels(false,true,false);
    StationFill->SetCastShadows(false);
    StationFill->SetVisibility(bPresentationActive);
    StationFill->RegisterComponent();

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
            Index==0?FLinearColor(.018f,.062f,.15f):FLinearColor(.064f,.040f,.075f),Index==0?.79f:.55f));
        const FVector Center=Index==0?FVector(-2800.,15500.,2050.):FVector(-9800.,16000.,-1900.);
        Nebula->SetRelativeTransform(FTransform(FRotator(0.,0.,90.),Center,FVector(205.,115.,1.)));
        Nebula->RegisterComponent();
    }
    UpdateScene();
}
bool APaxTitleSceneActor::HasOrbitalScene() const
{
    return Planet->GetStaticMesh() && Station->GetStaticMesh();
}

void APaxTitleSceneActor::UpdateScene()
{
    const double T=PresentationSeconds;
    Planet->SetRelativeLocation(PlanetCenter);Clouds->SetRelativeLocation(PlanetCenter);Atmosphere->SetRelativeLocation(PlanetCenter);
    Planet->SetRelativeRotation(FRotator(12.,-28.+T*PlanetSpinDegreesPerSecond,7.));
    Clouds->SetRelativeRotation(FRotator(12.,-28.+T*CloudSpinDegreesPerSecond,7.));
    Atmosphere->SetRelativeRotation(FRotator(12.,-28.,7.));
    UpdateAmbientScene();
    UpdateTrafficScene(T);
    UpdateBeacons(T);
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
    const double CenterX = .42, CenterY = -.23;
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
    Camera->SetRelativeLocation(CameraPosition-Frame);
    Camera->SetRelativeRotation(CameraOrientation);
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
    UStaticMesh* DefenderMesh=LoadHull(TEXT("/Game/Pax/Meshy/CruisersAndRaid/SM_MeshyCruiser_Terran.SM_MeshyCruiser_Terran"));
    SetNormalizedMesh(Raider,LeadMesh?LeadMesh:UPaxAssetLibrary::LoadShipMesh(0),LeadMesh?nullptr:
        UPaxMaterialLibrary::CreateHullInstance(this,FLinearColor(.30f,.27f,.36f),RaiderBolt),HullRadii[0]);
    SetNormalizedMesh(WingRaider,WingMesh?WingMesh:UPaxAssetLibrary::LoadShipMesh(1),WingMesh?nullptr:
        UPaxMaterialLibrary::CreateHullInstance(this,FLinearColor(.37f,.34f,.61f),FLinearColor(.78f,.33f,1.f)),HullRadii[1]);
    for (auto* Hull:{Raider.Get(),WingRaider.Get()}) {Hull->SetLightingChannels(false,true,true);}
    if (!DefenderMesh) {DefenderMesh=UPaxAssetLibrary::LoadShipMesh(2);}
    for (auto* Defender:{DefenseCruiser.Get(),SecondDefenseCruiser.Get()})
    {
        SetNormalizedMesh(Defender,DefenderMesh,nullptr,DefenderRadius);
        Defender->SetVisibility(false);
        Defender->SetCastShadow(false);
    }
#if PLATFORM_ANDROID || PLATFORM_IOS
    for (auto* Component:{Raider.Get(),WingRaider.Get(),DefenseCruiser.Get(),SecondDefenseCruiser.Get()})
        if (UStaticMesh* Mesh=Component->GetStaticMesh()) {Component->SetForcedLodModel(Mesh->GetNumLODs());}
#endif

    UStaticMesh* Sphere=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    UStaticMesh* BeamCoreMesh=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    auto* DefenderGlow=UPaxMaterialLibrary::CreateStarInstance(this,DefenderBolt,7.f);
    auto* RaiderGlow=UPaxMaterialLibrary::CreateStarInstance(this,RaiderBolt,6.f);
    auto* DefenderCore=UPaxMaterialLibrary::CreateEmissiveMID(this,DefenderBolt*12.f,TEXT("Color"));
    auto* RaiderCoreMaterial=UPaxMaterialLibrary::CreateEmissiveMID(this,RaiderBolt*12.f,TEXT("Color"));
    SetNormalizedMesh(RaiderExhaust,Sphere,RaiderGlow,1.);
    SetNormalizedMesh(WingExhaust,Sphere,UPaxMaterialLibrary::CreateStarInstance(this,FLinearColor(.36f,.48f,1.f),8.f),1.);
    for (auto* Beam:{DefensePulse.Get(),SecondDefensePulse.Get(),DefenseMuzzle.Get(),SecondDefenseMuzzle.Get()})
        SetNormalizedMesh(Beam,Sphere,DefenderGlow,1.);
    for (auto* Beam:{RaiderPulse.Get(),RaiderMuzzle.Get()})
        SetNormalizedMesh(Beam,Sphere,RaiderGlow,1.);
    SetNormalizedMesh(DefensePulseCore,BeamCoreMesh,DefenderCore,1.);
    SetNormalizedMesh(SecondDefensePulseCore,BeamCoreMesh,DefenderCore,1.);
    SetNormalizedMesh(RaiderPulseCore,BeamCoreMesh,RaiderCoreMaterial,1.);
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

void APaxTitleSceneActor::InitializeTraffic()
{
    if (TrafficStates.Num()==TrafficCount || TrafficHullMeshes.Num()!=TrafficCount) {return;}
    UStaticMesh* Sphere=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    UStaticMesh* Cylinder=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    auto LoadOptionalMesh=[](const FString& Path)->UStaticMesh*
    {
        if (Path.IsEmpty() || !FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(Path))) {return nullptr;}
        return LoadObject<UStaticMesh>(nullptr,*Path);
    };
    // Existing Meshy cargo shuttle and the new Meshy title freighter; both keep
    // their imported PBR materials instead of flat override colours.
    UStaticMesh* ShuttleMesh=LoadOptionalMesh(TEXT("/Game/Pax/Meshy/TrafficAndArks/SM_MeshyTraffic_ISSCargoShuttle.SM_MeshyTraffic_ISSCargoShuttle"));
    if (!ShuttleMesh) {ShuttleMesh=UPaxAssetLibrary::LoadShipMesh(0);}
    UStaticMesh* FreighterMesh=LoadOptionalMesh(TEXT("/Game/Pax/TitleAssets/TitleTraffic/Meshes/SM_TitleFreighter.SM_TitleFreighter"));
    if (!FreighterMesh) {FreighterMesh=ShuttleMesh;}

    FTrafficState Shuttle;
    Shuttle.ShipRadius=34.;
    Shuttle.PhaseShift=0.;
    Shuttle.WarpInPoint=TitleOffset(-520.,560.,700.);
    Shuttle.ApproachStart=TitleOffset(-320.,470.,420.);
    Shuttle.DockPoint=TitleOffset(-150.,380.,60.);
    Shuttle.UndockStart=TitleOffset(-230.,430.,10.);
    Shuttle.WarpOutPoint=TitleOffset(-420.,480.,-520.);
    Shuttle.DepartEndPoint=FMath::Lerp(Shuttle.UndockStart,Shuttle.WarpOutPoint,.74);
    Shuttle.ApproachBow=TitleOffset(0.,-42.,34.);
    Shuttle.DepartBow=TitleOffset(0.,58.,-34.);
    Shuttle.DockFacing=Shuttle.DockPoint.GetSafeNormal();
    Shuttle.BankPhase=0.;

    FTrafficState Freighter;
    Freighter.Cycle=40.;
    Freighter.PhaseShift=37.; // first warp-in 3 s after title start, while the shuttle is inbound
    Freighter.WarpInEnd=1.25;Freighter.ApproachEnd=8.8;Freighter.DockedEnd=19.2;
    Freighter.UndockEnd=20.5;Freighter.DepartEnd=27.2;Freighter.WarpOutEnd=28.4;
    Freighter.ShipRadius=46.;
    Freighter.WarpInPoint=TitleOffset(-560.,-520.,380.);
    Freighter.ApproachStart=TitleOffset(-300.,-470.,260.);
    Freighter.DockPoint=TitleOffset(-140.,-400.,-140.);
    Freighter.UndockStart=TitleOffset(-210.,-450.,-190.);
    Freighter.WarpOutPoint=TitleOffset(-520.,-560.,-560.);
    Freighter.DepartEndPoint=FMath::Lerp(Freighter.UndockStart,Freighter.WarpOutPoint,.74);
    Freighter.ApproachBow=TitleOffset(0.,30.,48.);
    Freighter.DepartBow=TitleOffset(0.,-42.,46.);
    Freighter.DockFacing=Freighter.DockPoint.GetSafeNormal();
    Freighter.BankPhase=1.7;
    TrafficStates={Shuttle,Freighter};

    UStaticMesh* Hulls[TrafficCount]={ShuttleMesh,FreighterMesh};
    const FLinearColor Tints[TrafficCount]={ShuttleWarpColor,FreighterWarpColor};
    for (int32 Index=0;Index<TrafficCount;++Index)
    {
        UStaticMeshComponent* Hull=TrafficHullMeshes[Index].Get();
        SetNormalizedMesh(Hull,Hulls[Index],nullptr,TrafficStates[Index].ShipRadius);
        Hull->SetLightingChannels(false,true,true);
        Hull->SetVisibility(false);
        UStaticMeshComponent* Trail=TrafficTrailMeshes[Index].Get();
        if (Trail)
        {
            auto* TrailMaterial=UPaxMaterialLibrary::CreateEmissiveMID(this,Tints[Index]*6.f,TEXT("Color"));
            TrafficTrailMaterials.Add(TrailMaterial);
            SetNormalizedMesh(Trail,Cylinder,TrailMaterial,1.);
            Trail->SetVisibility(false);
        }
        UStaticMeshComponent* Flash=TrafficFlashMeshes[Index].Get();
        if (Flash)
        {
            auto* FlashMaterial=UPaxMaterialLibrary::CreateStarInstance(this,Tints[Index],12.f);
            TrafficFlashMaterials.Add(FlashMaterial);
            SetNormalizedMesh(Flash,Sphere,FlashMaterial,1.);
            Flash->SetVisibility(false);
        }
    }
    ClearTrafficVisuals();
}

void APaxTitleSceneActor::InitializeBeacons()
{
    if (BeaconStates.Num()==BeaconMeshes.Num()) {return;}
    if (!Station || !Station->GetStaticMesh()) {return;}
    UStaticMesh* Sphere=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    if (!Sphere) {return;}
    const FBoxSphereBounds Bounds=Station->GetStaticMesh()->GetBounds();
    const FVector Extent=Bounds.BoxExtent;
    int32 LongAxis=0;
    if (Extent.Y>Extent.X && Extent.Y>=Extent.Z) {LongAxis=1;}
    else if (Extent.Z>Extent.X && Extent.Z>Extent.Y) {LongAxis=2;}
    const FTransform StationLocal=Station->GetRelativeTransform();
    const auto StagePoint=[&](double LongFrac,double SideFrac,double UpFrac)
    {
        FVector Point=Bounds.Origin;
        const int32 Axis1=(LongAxis+1)%3,Axis2=(LongAxis+2)%3;
        Point[LongAxis]+=LongFrac*Extent[LongAxis];
        Point[Axis1]+=SideFrac*Extent[Axis1];
        Point[Axis2]+=UpFrac*Extent[Axis2];
        return StationLocal.TransformPosition(Point);
    };
    struct FBeaconSpawn {double LongFrac,SideFrac,UpFrac;float Radius,Phase,Speed;int32 Tone;};
    const FBeaconSpawn Spawns[10]={
        {-0.93,0.06,0.08,2.9f,0.00f,1.05f,0}, {0.93,0.06,0.08,2.9f,0.47f,1.15f,0},
        {-0.62,0.72,0.22,2.3f,0.22f,1.55f,1}, {0.62,0.72,0.22,2.3f,0.71f,1.40f,1},
        {-0.62,-0.72,-0.22,2.3f,0.38f,1.70f,2}, {0.62,-0.72,-0.22,2.3f,0.84f,1.60f,2},
        {-0.30,0.42,0.55,2.1f,0.13f,2.00f,1}, {0.30,0.42,0.55,2.1f,0.59f,1.85f,1},
        {-0.05,-0.25,0.65,2.2f,0.31f,1.25f,2}, {0.08,0.25,-0.65,2.2f,0.78f,1.35f,0}
    };
    const FLinearColor Tones[3]={BeaconRed,BeaconCyan,BeaconAmber};
    BeaconStates.Reset();
    BeaconPulses.Init(0.f,BeaconMeshes.Num());
    for (int32 Index=0;Index<BeaconMeshes.Num();++Index)
    {
        UStaticMeshComponent* Beacon=BeaconMeshes[Index];
        FBeaconState State;
        FLinearColor Color=BeaconCyan;
        FVector Location=FVector::ZeroVector;
        if (Index<10)
        {
            const FBeaconSpawn& Spawn=Spawns[Index];
            State.Radius=Spawn.Radius;State.Phase=Spawn.Phase;State.Speed=Spawn.Speed;State.BaseIntensity=8.f;
            Color=Tones[Spawn.Tone];
            Location=StagePoint(Spawn.LongFrac,Spawn.SideFrac,Spawn.UpFrac);
        }
        else
        {
            // Two docking-bay beacons follow real traffic state instead of a fixed cycle.
            const int32 Bay=Index-10;
            State.Radius=2.6f;State.Phase=Bay*.37f;State.Speed=1.8f;State.BaseIntensity=10.f;
            State.bBay=true;State.BayIndex=Bay;
            Color=Bay==0?BeaconCyan:BeaconAmber;
            if (TrafficStates.IsValidIndex(Bay))
            {
                Location=TrafficStates[Bay].DockPoint+TitleOffset(-40.,Bay==0?26.:-26.,Bay==0?18.:-16.);
            }
        }
        auto* Material=UPaxMaterialLibrary::CreateStarInstance(this,Color,State.BaseIntensity);
        SetNormalizedMesh(Beacon,Sphere,Material,State.Radius);
        Beacon->SetRelativeLocation(Location);
        Beacon->SetVisibility(false);
        BeaconMaterials.Add(Material);
        BeaconStates.Add(State);
    }
}

void APaxTitleSceneActor::EvaluateTraffic(int32 Index,double Seconds,ETrafficPhase& OutPhase,double& OutProgress,
    FVector& OutPosition,FVector& OutDirection,double& OutStretch,double& OutHullLength) const
{
    OutPhase=ETrafficPhase::Hidden;OutProgress=0.;OutStretch=0.;OutHullLength=0.;
    if (!TrafficStates.IsValidIndex(Index))
    {
        OutPosition=FVector::ZeroVector;OutDirection=FVector::ForwardVector;return;
    }
    const FTrafficState& State=TrafficStates[Index];
    double Local=FMath::Fmod(Seconds+State.PhaseShift,State.Cycle);
    if (Local<0.) {Local+=State.Cycle;}
    const auto Segment=[&](double Start,double End,ETrafficPhase Phase,const FVector& From,const FVector& To,const FVector& Bow)
    {
        if (Local<Start || Local>=End) {return false;}
        OutPhase=Phase;
        OutProgress=FMath::Clamp((Local-Start)/(End-Start),0.,1.);
        const double Eased=FMath::SmoothStep(0.,1.,OutProgress);
        OutPosition=FMath::Lerp(From,To,Eased)+Bow*FMath::Sin(Eased*TitlePi);
        const double NextT=FMath::Min(1.,OutProgress+.015);
        const double NextEased=FMath::SmoothStep(0.,1.,NextT);
        const FVector Next=FMath::Lerp(From,To,NextEased)+Bow*FMath::Sin(NextEased*TitlePi);
        OutDirection=(Next-OutPosition).GetSafeNormal();
        if (OutDirection.IsNearlyZero()) {OutDirection=(To-From).GetSafeNormal();}
        OutHullLength=FVector::Dist(From,To);
        return true;
    };
    if (Local<State.WarpInEnd)
    {
        OutPhase=ETrafficPhase::WarpIn;
        OutProgress=FMath::Clamp(Local/State.WarpInEnd,0.,1.);
        const double Eased=FMath::SmoothStep(0.,1.,OutProgress);
        OutPosition=FMath::Lerp(State.WarpInPoint,State.ApproachStart,Eased);
        OutDirection=(State.ApproachStart-State.WarpInPoint).GetSafeNormal();
        OutStretch=FMath::Square(1.-OutProgress);
        OutHullLength=FVector::Dist(State.WarpInPoint,State.ApproachStart);
    }
    else if (Local<State.ApproachEnd)
    {
        Segment(State.WarpInEnd,State.ApproachEnd,ETrafficPhase::Approach,State.ApproachStart,State.DockPoint,State.ApproachBow);
    }
    else if (Local<State.DockedEnd)
    {
        OutPhase=ETrafficPhase::Docked;
        OutProgress=FMath::Clamp((Local-State.ApproachEnd)/(State.DockedEnd-State.ApproachEnd),0.,1.);
        OutPosition=State.DockPoint;
        OutDirection=State.DockFacing;
    }
    else if (Local<State.UndockEnd)
    {
        Segment(State.DockedEnd,State.UndockEnd,ETrafficPhase::Undock,State.DockPoint,State.UndockStart,FVector::ZeroVector);
    }
    else if (Local<State.DepartEnd)
    {
        Segment(State.UndockEnd,State.DepartEnd,ETrafficPhase::Depart,State.UndockStart,State.DepartEndPoint,State.DepartBow);
    }
    else if (Local<State.WarpOutEnd)
    {
        OutPhase=ETrafficPhase::WarpOut;
        OutProgress=FMath::Clamp((Local-State.DepartEnd)/(State.WarpOutEnd-State.DepartEnd),0.,1.);
        OutPosition=FMath::Lerp(State.DepartEndPoint,State.WarpOutPoint,FMath::Pow(OutProgress,1.7));
        OutDirection=(State.WarpOutPoint-State.DepartEndPoint).GetSafeNormal();
        OutStretch=FMath::Square(OutProgress)*1.8;
        OutHullLength=FVector::Dist(State.DepartEndPoint,State.WarpOutPoint);
    }
    else
    {
        OutPosition=State.WarpOutPoint;
        OutDirection=(State.WarpOutPoint-State.DepartEndPoint).GetSafeNormal();
    }
}

APaxTitleSceneActor::ETrafficPhase APaxTitleSceneActor::GetTrafficPhase(int32 Index) const
{
    ETrafficPhase Phase=ETrafficPhase::Hidden;double Progress=0.,Stretch=0.,Length=0.;
    FVector Position=FVector::ZeroVector,Direction=FVector::ForwardVector;
    EvaluateTraffic(Index,PresentationSeconds,Phase,Progress,Position,Direction,Stretch,Length);
    return Phase;
}

double APaxTitleSceneActor::GetTrafficLocalTime(int32 Index) const
{
    if (!TrafficStates.IsValidIndex(Index)) {return 0.;}
    const FTrafficState& State=TrafficStates[Index];
    double Local=FMath::Fmod(PresentationSeconds+State.PhaseShift,State.Cycle);
    if (Local<0.) {Local+=State.Cycle;}
    return Local;
}

float APaxTitleSceneActor::GetTrafficBayActivity(int32 Index) const
{
    if (!TrafficStates.IsValidIndex(Index)) {return 0.f;}
    ETrafficPhase Phase=ETrafficPhase::Hidden;double Progress=0.,Stretch=0.,Length=0.;
    FVector Position=FVector::ZeroVector,Direction=FVector::ForwardVector;
    EvaluateTraffic(Index,PresentationSeconds,Phase,Progress,Position,Direction,Stretch,Length);
    if (Phase==ETrafficPhase::Docked) {return 1.f;}
    if (Phase==ETrafficPhase::Approach && Progress>.78) {return static_cast<float>((Progress-.78)/.22*.65);}
    if (Phase==ETrafficPhase::Undock) {return .9f;}
    if (Phase==ETrafficPhase::Depart && Progress<.22) {return static_cast<float>((1.-Progress/.22)*.55);}
    return 0.f;
}

void APaxTitleSceneActor::UpdateTrafficScene(double Seconds)
{
    if (!bPresentationActive || bReduceMotion || TrafficStates.Num()!=TrafficHullMeshes.Num())
    {
        ClearTrafficVisuals();
        return;
    }
    const auto PlayWarp=[](APaxTitleSceneActor* Scene,int32 Index)
    {
        if (auto* Audio=UPaxGameAudioSubsystem::Get(Scene))
        { Audio->PlayCue(EPaxAudioCue::JumpTransit,TEXT("TitleTrafficWarp"),Index); }
    };
    // Warp cues are edge-triggered on the cycle index so a jump of several
    // seconds never fires a burst of stacked cues.
    int64 WarpInCycle[TrafficCount]={0,0},WarpOutCycle[TrafficCount]={0,0};
    for (int32 Index=0;Index<TrafficCount;++Index)
    {
        const FTrafficState& State=TrafficStates[Index];
        WarpInCycle[Index]=static_cast<int64>(FMath::FloorToDouble((Seconds+State.PhaseShift)/State.Cycle));
        WarpOutCycle[Index]=static_cast<int64>(FMath::FloorToDouble((Seconds+State.PhaseShift-State.DepartEnd)/State.Cycle));
    }
    if (!bTrafficAudioPrimed)
    {
        for (int32 Index=0;Index<TrafficCount;++Index)
        { LastWarpInCycle[Index]=WarpInCycle[Index];LastWarpOutCycle[Index]=WarpOutCycle[Index]; }
        bTrafficAudioPrimed=true;
    }
    else
    {
        for (int32 Index=0;Index<TrafficCount;++Index)
        {
            if (WarpInCycle[Index]>LastWarpInCycle[Index]) {PlayWarp(this,Index);}
            else if (WarpOutCycle[Index]>LastWarpOutCycle[Index]) {PlayWarp(this,Index);}
            LastWarpInCycle[Index]=WarpInCycle[Index];
            LastWarpOutCycle[Index]=WarpOutCycle[Index];
        }
    }

    for (int32 Index=0;Index<TrafficCount;++Index)
    {
        UStaticMeshComponent* Hull=TrafficHullMeshes[Index];
        UStaticMeshComponent* Trail=TrafficTrailMeshes.IsValidIndex(Index)?TrafficTrailMeshes[Index].Get():nullptr;
        UStaticMeshComponent* Flash=TrafficFlashMeshes.IsValidIndex(Index)?TrafficFlashMeshes[Index].Get():nullptr;
        if (!Hull) {continue;}
        ETrafficPhase Phase=ETrafficPhase::Hidden;double Progress=0.,Stretch=0.,HullLength=0.;
        FVector Position=FVector::ZeroVector,Direction=FVector::ForwardVector;
        EvaluateTraffic(Index,Seconds,Phase,Progress,Position,Direction,Stretch,HullLength);
        const bool bHullVisible=Phase!=ETrafficPhase::Hidden && !(Phase==ETrafficPhase::WarpOut && Progress>=.78);
        SetVisible(*Hull,bHullVisible);
        if (bHullVisible)
        {
            const double MeshExtent=Hull->GetStaticMesh()?FMath::Max(1.,double(Hull->GetStaticMesh()->GetBounds().BoxExtent.GetMax())):50.;
            const double BaseScale=TrafficStates[Index].ShipRadius/MeshExtent;
            FRotator Rotation;
            if (Phase==ETrafficPhase::Docked)
            {
                Rotation=FRotationMatrix::MakeFromX(TrafficStates[Index].DockFacing).Rotator();
                Rotation.Yaw+=1.6*FMath::Sin(Seconds*.55+TrafficStates[Index].BankPhase);
                Rotation.Roll+=1.1*FMath::Sin(Seconds*.42+TrafficStates[Index].BankPhase*1.7);
            }
            else
            {
                Rotation=FRotationMatrix::MakeFromX(Direction).Rotator();
                if (Phase==ETrafficPhase::Approach || Phase==ETrafficPhase::Undock || Phase==ETrafficPhase::Depart)
                {
                    Rotation.Roll+=(Index==0?-1.:1.)*7.*FMath::Sin(Progress*TitlePi);
                }
            }
            Hull->SetRelativeLocationAndRotation(Position,Rotation);
            Hull->SetRelativeScale3D(FVector(BaseScale*(1.+1.5*Stretch),BaseScale,BaseScale));
        }

        bool bTrailVisible=false;double TrailLength=0.,TrailThickness=TrafficStates[Index].ShipRadius*.13;
        switch (Phase)
        {
        case ETrafficPhase::WarpIn: bTrailVisible=bHullVisible;TrailLength=FMath::Lerp(260.,64.,Progress);break;
        case ETrafficPhase::Approach: bTrailVisible=bHullVisible;TrailLength=44.+14.*FMath::Sin(Progress*TitlePi);break;
        case ETrafficPhase::Undock: bTrailVisible=bHullVisible;TrailLength=34.;break;
        case ETrafficPhase::Depart: bTrailVisible=bHullVisible;TrailLength=46.+110.*Progress*Progress;break;
        case ETrafficPhase::WarpOut: bTrailVisible=bHullVisible;TrailLength=110.+190.*Progress;break;
        default: break;
        }
        if (Trail)
        {
            SetVisible(*Trail,bTrailVisible&&Trail->GetStaticMesh()!=nullptr);
            if (bTrailVisible && Trail->GetStaticMesh())
            {
                const FVector Behind=Position-Direction*(TrafficStates[Index].ShipRadius*.62+TrailLength*.5+4.);
                const FBoxSphereBounds Bounds=Trail->GetStaticMesh()->GetBounds();
                const double Radius=FMath::Max(1.,double(FMath::Min(Bounds.BoxExtent.X,Bounds.BoxExtent.Y)));
                const double HalfLength=FMath::Max(1.,double(Bounds.BoxExtent.Z));
                Trail->SetRelativeLocationAndRotation(Behind,FRotationMatrix::MakeFromZ(Direction).Rotator());
                Trail->SetRelativeScale3D(FVector(TrailThickness/Radius,TrailThickness/Radius,TrailLength/(2.*HalfLength)));
            }
        }

        bool bFlashVisible=false;double FlashRadius=0.,FlashIntensity=0.;
        if (Phase==ETrafficPhase::WarpIn)
        {
            const double Age=Progress*TrafficStates[Index].WarpInEnd;
            const double Ft=Age/.46;
            if (Ft<1.)
            {
                bFlashVisible=true;
                const double Grow=FMath::SmoothStep(0.,.4,Ft);
                const double Fade=FMath::Pow(1.-Ft,1.6);
                FlashRadius=FMath::Lerp(7.,40.,Grow)*(.75+.25*Fade);
                FlashIntensity=2.+Fade*18.;
            }
        }
        else if (Phase==ETrafficPhase::WarpOut && Progress>=.08)
        {
            bFlashVisible=true;
            const double Ft=FMath::Clamp((Progress-.08)/.92,0.,1.);
            const double Grow=FMath::SmoothStep(0.,.62,Ft);
            const double Fade=1.-FMath::SmoothStep(.62,1.,Ft);
            FlashRadius=FMath::Lerp(10.,62.,Grow);
            FlashIntensity=1.5+Fade*22.;
        }
        if (Flash)
        {
            SetVisible(*Flash,bFlashVisible&&Flash->GetStaticMesh()!=nullptr);
            if (bFlashVisible)
            {
                const double FlashExtent=Flash->GetStaticMesh()?FMath::Max(1.,double(Flash->GetStaticMesh()->GetBounds().BoxExtent.GetMax())):50.;
                Flash->SetRelativeLocation(Phase==ETrafficPhase::WarpIn?TrafficStates[Index].WarpInPoint:TrafficStates[Index].WarpOutPoint);
                Flash->SetRelativeScale3D(FVector(FlashRadius/FlashExtent));
                if (TrafficFlashMaterials.IsValidIndex(Index) && TrafficFlashMaterials[Index])
                { TrafficFlashMaterials[Index]->SetScalarParameterValue(TEXT("Intensity"),static_cast<float>(FlashIntensity)); }
            }
        }
    }
}

void APaxTitleSceneActor::ClearTrafficVisuals()
{
    for (const TObjectPtr<UStaticMeshComponent>& Component : TrafficHullMeshes) {if (Component) {SetVisible(*Component,false);}}
    for (const TObjectPtr<UStaticMeshComponent>& Component : TrafficTrailMeshes) {if (Component) {SetVisible(*Component,false);}}
    for (const TObjectPtr<UStaticMeshComponent>& Component : TrafficFlashMeshes) {if (Component) {SetVisible(*Component,false);}}
}

void APaxTitleSceneActor::UpdateBeacons(double Seconds)
{
    if (!bPresentationActive) {return;}
    for (int32 Index=0;Index<BeaconMeshes.Num() && Index<BeaconStates.Num();++Index)
    {
        UStaticMeshComponent* Beacon=BeaconMeshes[Index];
        if (!Beacon || !Beacon->GetStaticMesh()) {continue;}
        const FBeaconState& State=BeaconStates[Index];
        const double Sine=FMath::Sin(2.*TitlePi*(Seconds*State.Speed+State.Phase));
        const double Wave=.5+.5*Sine;
        double Brightness;
        if (State.bBay)
        {
            const double Activity=GetTrafficBayActivity(State.BayIndex);
            const double Idle=.35+.25*Wave;
            const double Active=.72+.56*(.5+.5*FMath::Sin(2.*TitlePi*(Seconds*2.6+State.Phase)));
            Brightness=FMath::Lerp(Idle,Active,Activity);
        }
        else
        {
            Brightness=.08+.92*FMath::Pow(Wave,4.);
        }
        if (bReduceMotion) {Brightness=State.bBay?.55:.72;}
        if (BeaconPulses.IsValidIndex(Index)) {BeaconPulses[Index]=static_cast<float>(Brightness);}
        const double Extent=FMath::Max(1.,double(Beacon->GetStaticMesh()->GetBounds().BoxExtent.GetMax()));
        Beacon->SetRelativeScale3D(FVector(State.Radius*(.8+.55*Brightness)/Extent));
        SetVisible(*Beacon,true);
        if (BeaconMaterials.IsValidIndex(Index) && BeaconMaterials[Index])
        { BeaconMaterials[Index]->SetScalarParameterValue(TEXT("Intensity"),static_cast<float>(State.BaseIntensity*Brightness)); }
    }
}

void APaxTitleSceneActor::ClearRaidVisuals()
{
    for (auto* Mesh:{Raider.Get(),WingRaider.Get(),RaiderExhaust.Get(),WingExhaust.Get(),
        DefenseCruiser.Get(),SecondDefenseCruiser.Get(),DefensePulse.Get(),SecondDefensePulse.Get(),RaiderPulse.Get(),DefensePulseCore.Get(),SecondDefensePulseCore.Get(),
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
        const FVector Defender=DefenderPosition(Shot.DefenderIndex, Shot.FireAt+(Shot.bDefender?0.:LaserFlightSeconds));
        const FVector Craft=RaidPose(Shot.RaiderIndex,Shot.FireAt+(Shot.bDefender?LaserFlightSeconds:0.)).GetLocation();
        const FVector LineOfFire=(Craft-Defender).GetSafeNormal();
        const FVector DefenderBow=Defender+LineOfFire*DefenderMuzzleLength;
        const FVector RaiderBow=Craft-LineOfFire*HullRadii[Shot.RaiderIndex]*.65;
        return Shot.bDefender?TPair<FVector,FVector>(DefenderBow,Shot.bBreaksHull?Craft:RaiderBow)
                            :TPair<FVector,FVector>(RaiderBow,DefenderBow);
    };
    const FTitleShot* DefenderShots[2]={};
    const FTitleShot* AttackerShot=nullptr;
    const FTitleShot* Impact=nullptr;
    double DebrisClock=Previous;
    for (int32 Index=0;Index<UE_ARRAY_COUNT(RaidShots);++Index)
    {
        const auto& Shot=RaidShots[Index];
        const double HitAt=Shot.FireAt+LaserFlightSeconds;
        if (!Hulls[Shot.RaiderIndex]->GetStaticMesh()) {continue;}
        if (T>=Shot.FireAt && T<HitAt) { (Shot.bDefender?DefenderShots[Shot.DefenderIndex]:AttackerShot)=&Shot; }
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
            const uint64 Cycle=uint64(FMath::FloorToDouble(PresentationSeconds/(RaidTimeScale*RaidCycle)));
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
                if (bFired) {Audio->PlayCue(Shot.bDefender?EPaxAudioCue::TitleDefenseLaser:EPaxAudioCue::TitleRaiderLaser,TEXT("TitleRaidFire"),Index);}
                if (bHit && T-HitAt<.24)
                {
                    Audio->PlayCue(Shot.bBreaksHull?EPaxAudioCue::TitleHullRupture:EPaxAudioCue::ShieldImpact,TEXT("TitleRaidImpact"),Index);
                }
            }
        }
    }
    RaidDebris.Advance(float(T-DebrisClock));

    for (int32 Index=0;Index<2;++Index)
    {
        auto& Defender=*(Index==0?DefenseCruiser:SecondDefenseCruiser);
        const auto* Shot=DefenderShots[Index];
        const double Time=Shot?Shot->FireAt:T;
        const double Entry=FMath::SmoothStep(0.,1.,(T-RaiderStart)/1.2);
        const double Exit=FMath::SmoothStep(0.,1.,(T-HullBreakTimes[1])/(RaidEnd-HullBreakTimes[1]));
        const FVector Position=DefenderPosition(Index,Time)+RaidOffset(0.,-3020.*(1.-Entry)-2850.*Exit,85.*Exit);
        const int32 TargetIndex=Hulls[Index]->IsVisible()?Index:1-Index;
        const FVector Direction=Shot?(Endpoints(*Shot).Value-Position):RaidPose(TargetIndex,T).GetLocation()-Position;
        Defender.SetRelativeLocationAndRotation(Position,FRotationMatrix::MakeFromXZ(Direction,FVector::UpVector).Rotator());
        SetVisible(Defender,Defender.GetStaticMesh()!=nullptr);
    }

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
        const double Thickness=Shot->bDefender?5.4:4.7;
        Beam.SetRelativeScale3D(FVector(FMath::Max(1.,FVector::Dist(Tip,Tail)*.5),Thickness,Thickness)/MeshRadius);
        const FVector CoreExtent=Core.GetStaticMesh()->GetBounds().BoxExtent;
        const double CoreRadius=FMath::Max(1.,double(FMath::Min(CoreExtent.X,CoreExtent.Y)));
        const double CoreHalfLength=FMath::Max(1.,double(CoreExtent.Z));
        const double CoreThickness=Shot->bDefender?2.45:2.;
        Core.SetRelativeLocationAndRotation((Tip+Tail)*.5,FRotationMatrix::MakeFromZ(Direction).Rotator());
        Core.SetRelativeScale3D(FVector(CoreThickness/CoreRadius,CoreThickness/CoreRadius,
            FVector::Dist(Tip,Tail)/(2.*CoreHalfLength)));
        if (Muzzle.IsVisible())
        {
            Muzzle.SetRelativeLocation(Path.Key);
            Muzzle.SetRelativeScale3D(FVector(FMath::Lerp(12.,3.,Age/MuzzleSeconds)/MeshRadius));
        }
    };
    DrawBeam(*DefensePulse,*DefensePulseCore,*DefenseMuzzle,DefenderShots[0]);
    DrawBeam(*SecondDefensePulse,*SecondDefensePulseCore,*SecondDefenseMuzzle,DefenderShots[1]);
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
                const FLinearColor Color=bRupture?RuptureColor:(Impact->bDefender?DefenderBolt:RaiderBolt);
                Material->SetVectorParameterValue(TEXT("Color"),Color*float(1.-FMath::SmoothStep(.23,1.,Progress)));
            }
        }
    }
}

void APaxTitleSceneActor::UpdateAmbientScene()
{
    const double RaidTime=FMath::Fmod(PresentationSeconds/RaidTimeScale,RaidCycle);
    const double Previous=RaidTime-(PresentationSeconds-LastRaidUpdateSeconds)/RaidTimeScale;
    LastRaidUpdateSeconds=PresentationSeconds;
    AmbientPhase=EAmbientPhase::Quiet;
    if (bPresentationActive && !bReduceMotion && RaidTime>=RaiderStart && RaidTime<RaidEnd)
    {
        AnimateRaid(RaidTime,Previous);
    }
    else
    {
        ClearRaidVisuals();
    }
}

void APaxTitleSceneActor::SetPresentationActive(bool bActive,bool bReducedMotion)
{
    if (bPresentationActive==bActive&&bReduceMotion==bReducedMotion&&(!bActive||bBuilt)) {return;}
    bPresentationActive=bActive;bReduceMotion=bReducedMotion;
    if (bActive&&!bBuilt) {BuildScene();}
    SetActorHiddenInGame(!bActive);SetActorTickEnabled(bActive&&!bReducedMotion);
    KeyLight->SetVisibility(bActive);FillLight->SetVisibility(bActive);
    for (auto* LocalLight:TInlineComponentArray<UPointLightComponent*>(this)) {LocalLight->SetVisibility(bActive);}
    for (const TObjectPtr<UStaticMeshComponent>& Beacon : BeaconMeshes) {if (Beacon) {Beacon->SetVisibility(bActive);}}
    if (bActive) {bTrafficAudioPrimed=false;UpdateScene();}
    else {UpdateAmbientScene();}
    if (!bActive || bReduceMotion) {ClearTrafficVisuals();}
}
void APaxTitleSceneActor::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    if (!bPresentationActive||bReduceMotion||!FMath::IsFinite(DeltaTime)||DeltaTime<=0.f) {return;}
    PresentationSeconds+=FMath::Min(double(DeltaTime),2.);UpdateScene();
}
