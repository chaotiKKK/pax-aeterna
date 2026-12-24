#include "PaxCampaignVisualsActor.h"
#include "PaxBattleScreenLayout.h"

#include "Blueprint/UserWidget.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/PlayerController.h"
#include "PaxDamageDirectionWidget.h"
#include "PaxUiTheme.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PaxCampaignSubsystem.h"
#include "PaxAssetLibrary.h"
#include "PaxCampaignFlightHeight.h"
#include "PaxGameAudioSubsystem.h"
#include "PaxGalaxyMapActor.h"
#include "PaxMaterialLibrary.h"
#include "PaxShipVisualComponent.h"
#include "PaxSharedCombatPresentation.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	FLinearColor FactionAccent(int32 EmpireId)
	{
		return FPaxSharedCombatPresentation::FactionAccent(EmpireId);
	}

	float DisplayLength(int32 HullId)
	{
		switch (HullId)
		{
		case 1: return 2000.0f;
		case 2: return 1400.0f;
		case 3: return 2200.0f;
		case 4: return 2800.0f;
		case 5: return 3200.0f;
		default: return 1400.0f;
		}
	}
}

APaxCampaignVisualsActor::APaxCampaignVisualsActor()
{
	bReplicates = false;
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	VisualRoot = CreateDefaultSubobject<USceneComponent>(TEXT("CampaignVisualRoot"));
	SetRootComponent(VisualRoot);
	BattleFocus = CreateDefaultSubobject<USceneComponent>(TEXT("BattleFocus"));
	BattleFocus->SetupAttachment(VisualRoot);
	BattleCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("LiveBattleCamera"));
	BattleCamera->SetupAttachment(BattleFocus);
	BattleCamera->SetRelativeLocation(FVector(-9000.0, -13000.0, 11500.0));
	BattleCamera->SetRelativeRotation((-BattleCamera->GetRelativeLocation()).Rotation());
	BattleCamera->SetFieldOfView(BattleFieldOfViewDegrees);
	BattleCamera->SetAutoActivate(false);
	BattleBackdropPlanet = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BattleBackdropPlanet"));
	BattleBackdropPlanet->SetupAttachment(VisualRoot);
	BattleBackdropPlanet->SetMobility(EComponentMobility::Movable);
	BattleBackdropPlanet->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BattleBackdropPlanet->SetGenerateOverlapEvents(false);
	BattleBackdropPlanet->SetCastShadow(false);
	BattleBackdropPlanet->SetCanEverAffectNavigation(false);
	BattleBackdropPlanet->SetVisibility(false);
	Effects = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("LiveEffectPool"));
	Effects->SetupAttachment(VisualRoot);
	Effects->SetMobility(EComponentMobility::Movable);
	Effects->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Effects->SetGenerateOverlapEvents(false);
	Effects->SetCastShadow(false);
	Effects->SetCanEverAffectNavigation(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (Cube.Succeeded()) { Effects->SetStaticMesh(Cube.Object); }
	EffectPools.Add(Effects);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	const TCHAR* PoolNames[]={TEXT("EnergyFirePool"),TEXT("PlasmaFirePool"),TEXT("TorpedoFirePool"),
		TEXT("ShieldImpactPool"),TEXT("HullImpactPool"),TEXT("ExplosionPool"),TEXT("EngineFeedbackPool")};
	for(int32 Index=0;Index<UE_ARRAY_COUNT(PoolNames);++Index)
	{
		auto* Pool=CreateDefaultSubobject<UInstancedStaticMeshComponent>(FName(PoolNames[Index]));
		Pool->SetupAttachment(VisualRoot);Pool->SetMobility(EComponentMobility::Movable);
		Pool->SetCollisionEnabled(ECollisionEnabled::NoCollision);Pool->SetGenerateOverlapEvents(false);
		Pool->SetCastShadow(false);Pool->SetCanEverAffectNavigation(false);
		if((Index==1||Index==5)&&Sphere.Succeeded()){Pool->SetStaticMesh(Sphere.Object);}
		else if(Cube.Succeeded()){Pool->SetStaticMesh(Cube.Object);}
		EffectPools.Add(Pool);
	}
	SelectionMarkers = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("SelectedShipMarkers"));
	DestinationMarkers = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("ActualOrderMarkers"));
	BattleFocusMarkers = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("BattleFocusMarkers"));
	BattleEscortLinks = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("BattleEscortLinks"));
	BattleEscortWarnings = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("BattleEscortWarnings"));
	for (UInstancedStaticMeshComponent* Markers : {SelectionMarkers.Get(), DestinationMarkers.Get(), BattleFocusMarkers.Get(), BattleEscortLinks.Get(), BattleEscortWarnings.Get()})
	{
		Markers->SetupAttachment(VisualRoot); Markers->SetMobility(EComponentMobility::Movable);
		Markers->SetCollisionEnabled(ECollisionEnabled::NoCollision); Markers->SetCastShadow(false);
		Markers->SetGenerateOverlapEvents(false); Markers->SetCanEverAffectNavigation(false);
		if (Cube.Succeeded()) { Markers->SetStaticMesh(Cube.Object); }
	}
}

void APaxCampaignVisualsActor::BindCampaign(UPaxCampaignSubsystem* InCampaign, APaxGalaxyMapActor* InMap)
{
	// An explicit bind is a generation boundary even when the facade/map UObject
	// identities were reused by NewGame or Load.
	if (Campaign != nullptr)
	{
		Campaign->OnCampaignChanged.RemoveAll(this);
		Campaign->OnCampaignReplaced.RemoveAll(this);
		Campaign->OnClockChanged.RemoveAll(this);
	}
	ClearVisuals();
	ClearEffects();
	SelectedBattleId = 0;
	BattleCamera->Deactivate();
	Campaign = InCampaign;
	Map = InMap;
	PrimeShotCursor();
	if (Campaign != nullptr)
	{
		Campaign->OnCampaignChanged.AddUObject(this, &APaxCampaignVisualsActor::RefreshState);
		Campaign->OnCampaignReplaced.AddUObject(this, &APaxCampaignVisualsActor::HandleCampaignReplaced);
		Campaign->OnClockChanged.AddUObject(this, &APaxCampaignVisualsActor::RefreshState);
	}
	RefreshState();
}

void APaxCampaignVisualsActor::SetObserverEmpireId(int32 EmpireId)
{
    if(EmpireId>=0&&(!Campaign||!Campaign->HasActiveGame()||!Campaign->GetCampaign()->FindEmpire(EmpireId)))return;
    if(ObserverEmpireOverride==EmpireId)return;
    CancelBattleCameraTravel();
    ObserverEmpireOverride=EmpireId;
    const bool bSpectator=EmpireId>=0&&Campaign&&Campaign->HasActiveGame()
        &&EmpireId!=Campaign->GetPlayerEmpireId();
	// A spectator switch changes which fleet is the new observation target. The
	// battle camera must not keep the old framing; frame the live participants on
	// the next active battle view. A pinned/manual camera is deliberately kept.
	// Returning to the player lens is the opposite transition: release the wide
	// observer fit and re-arm the adaptive player/target/threat framing, because
	// the automatic observer frame would otherwise block adaptive updates forever.
	bNeedsObserverBattleFraming=bSpectator;
	if(!bSpectator)
	{
		bAutomaticBattleFraming=false;
		bAdaptiveBattleFraming=false;
		bNeedsAdaptiveBattleFraming=SelectedBattleId>0;
		LastFramedTargetShipId=INDEX_NONE;
		LastFramedThreatShipIds.Reset();
		LastAdaptiveFramingBounds=FBox(ForceInit);
		bHasAdaptiveFramingBounds=false;
	}
	RefreshState();
	TryFrameBattleForObservation();
	if(!bSpectator&&SelectedBattleId>0) { UpdateAdaptiveBattleFraming(); }
}

void APaxCampaignVisualsActor::HandleCampaignReplaced()
{
	ClearVisuals();
	ClearEffects();
	SelectedBattleId = 0;
	BattleCamera->Deactivate();
	PrimeShotCursor();
	RefreshState();
}

void APaxCampaignVisualsActor::UpdateEngineTrail(int32 ShipId,USceneComponent* Ship,bool bVisible)
{
	if(!bVisible)
	{
		if(UNiagaraComponent* Existing=EngineTrails.FindRef(ShipId)){Existing->Deactivate();}
		return;
	}
	if(!ExplosionEffect&&!ImpactEffect&&!ShieldImpactEffect){EnsureCampaignEffects();}
	if(!EngineEffect){EngineEffect=LoadObject<UNiagaraSystem>(nullptr,TEXT("/Game/Pax/VFX/NS_Campaign_Engine.NS_Campaign_Engine"));}
	if(!EngineEffect||!Ship){return;}
	UNiagaraComponent* Trail=EngineTrails.FindRef(ShipId);
	if(!Trail)
	{
		Trail=UNiagaraFunctionLibrary::SpawnSystemAtLocation(this,EngineEffect,Ship->GetComponentLocation(),
			Ship->GetComponentRotation(),FVector(1.),false,false,ENCPoolMethod::None,true);
		if(!Trail){return;}
		// Prime the emitter: a freshly spawned system has no particles yet, and a
		// paused battle never ticks one into existence, so the trail would be missing
		// in every paused frame (capture, tactical pause) until the ship moved.
		Trail->SetPaused(false);
		Trail->AdvanceSimulation(4,0.05f);
		Trail->Activate(true);
		EngineTrails.Add(ShipId,Trail);
	}
	FBox Bounds(ForceInit);
	if(const auto* Visual=Cast<UPaxShipVisualComponent>(Ship))
		for(UStaticMeshComponent* Mesh:Visual->GetMeshes())
			if(Mesh&&Mesh->IsVisible()){Bounds+=Mesh->Bounds.GetBox();}
	const double Length=Bounds.IsValid?FMath::Max(60.,double(Bounds.GetExtent().GetMax())):120.;
	const FVector Forward=Ship->GetForwardVector();
	// Presentation sizes follow the camera framing, not the hull: at 20.000 cm a
	// hull-sized emitter is a couple of pixels. The nozzle plume stays compact so it
	// reads as thrust; the wake is a separate, larger emitter further aft so the two
	// layers occupy distinct screen areas instead of overlapping at the stern.
	// Per-ship framing from the real camera: ships at different depths get their own
	// world-per-pixel, so a layer keeps the same screen size across the formation.
	const double CameraDistance=IsValid(BattleCamera)
		? double(FVector::Dist(BattleCamera->GetComponentLocation(),Ship->GetComponentLocation()))
		: double(BattleDistance);
	const double ShipFramingCm=FMath::Max(600.,
		2.*CameraDistance*FMath::Tan(FMath::DegreesToRadians(BattleCamera?BattleCamera->FieldOfView*.5:25.)));
	const double ThrottleHint=EngineThrottle.FindRef(ShipId);
	const double Spread=(ThrottleHint<=.25)?FMath::Max(1.,EngineFramingSpreadForTesting.FindRef(ShipId)):1.;
	const double FramingCm=ShipFramingCm*Spread;
	EngineFramingCm.Add(ShipId,FramingCm);
	EngineCameraFramingCm.Add(ShipId,ShipFramingCm);
	EngineFramingSpread.Add(ShipId,Spread);
	// Thrust reads from the authority's own battle coordinates, sampled once per
	// simulation tick. Frame deltas would drift with the render cadence and would read
	// zero in a paused frame even while the ship is under way.
	double Speed=EngineBattleSpeed.FindRef(ShipId);
	if(IsValid(Campaign))
	{
		const FPaxCampaign& Authority=*Campaign->GetCampaign();
		if(const FPaxCampaignShip* AuthorityShip=Authority.FindShip(ShipId))
		{
			const int64 Tick=int64(Authority.GetState().Tick);
			const FVector Sample(AuthorityShip->BattleX,AuthorityShip->BattleY,0.);
			const int64* LastTick=EngineBattleSampleTick.Find(ShipId);
			if(!LastTick||*LastTick!=Tick)
			{
				const FVector* LastPos=EngineBattleSample.Find(ShipId);
				const double Ticks=LastTick?FMath::Max(1.,double(Tick-*LastTick)):1.;
				if(LastPos){Speed=double((Sample-*LastPos).Size())/Ticks;}
				EngineBattleSample.Add(ShipId,Sample);
				EngineBattleSampleTick.Add(ShipId,Tick);
				EngineBattleSpeed.Add(ShipId,Speed);
			}
		}
	}
	const double Throttle=FMath::Clamp(Speed/1.5,0.,1.);
	double& Level=EngineWakeLevel.FindOrAdd(ShipId);
	const double TargetWake=Throttle;
	// Fast build-up, slow decay: the wake must linger after the ship slows down.
	const double Dt=FMath::Max(1e-3f,GetWorld()?GetWorld()->GetDeltaSeconds():.016f);
	Level=FMath::FInterpTo(Level,TargetWake,Dt,TargetWake>Level?2.2:.9);
	EngineThrottle.Add(ShipId,Throttle);
	EngineThrottlePeak.FindOrAdd(ShipId)=FMath::Max(EngineThrottlePeak.FindRef(ShipId),Throttle);
	EngineWakePeak.FindOrAdd(ShipId)=FMath::Max(EngineWakePeak.FindRef(ShipId),Level);
	const double Time=GetWorld()?GetWorld()->GetTimeSeconds():0.;
	// A gentle breath on the plume, well under a frame of visible flicker.
	const double Pulse=.93+.07*FMath::Sin(Time*6.5);
	const double PlumeBase=FMath::Clamp(FramingCm*.00012,.9,3.6);
	Trail->SetWorldLocationAndRotation(Ship->GetComponentLocation()-Forward*Length*.85,(-Forward).Rotation());
	Trail->SetWorldScale3D(FVector(PlumeBase*(.55+.95*Throttle)*Pulse,PlumeBase,PlumeBase));
	if(!Trail->IsActive()){Trail->Activate();}
	Trail->SetVisibility(true);
	UNiagaraComponent* Wake=EngineWakes.FindRef(ShipId);
	if(!Wake)
	{
		Wake=UNiagaraFunctionLibrary::SpawnSystemAtLocation(this,EngineEffect,
			Ship->GetComponentLocation(),Ship->GetComponentRotation(),FVector(1.),false,false,ENCPoolMethod::None,true);
		if(!Wake){return;}
		Wake->SetPaused(false);Wake->AdvanceSimulation(4,0.05f);Wake->Activate(true);
		EngineWakes.Add(ShipId,Wake);
	}
	// The wake trails further aft as it builds, so its tail leaves the hull instead
	// of growing into the nozzle plume.
	const double WakeBase=FMath::Clamp(FramingCm*.00025,2.5,8.);
	Wake->SetWorldLocationAndRotation(
		Ship->GetComponentLocation()-Forward*(Length*1.2+FramingCm*.006*(1.+Level)),(-Forward).Rotation());
	Wake->SetWorldScale3D(FVector(WakeBase*(.55+1.2*Level),WakeBase*(.7+.5*Level),WakeBase*(.7+.5*Level)));
	if(!Wake->IsActive()){Wake->Activate();}
	// Below a few percent there is no thrust to show; hiding it stops a one-particle
	// stub from flickering at a standstill.
	Wake->SetVisibility(Level>.03,true);
	// Extents come from the shared derivation so the exported numbers and the tests
	// cannot drift apart from the runtime sizing.
	const FPaxEngineLayerExtents Derived=DeriveEngineLayerExtents(Length,FramingCm,Throttle,Level);
	EngineHullLength.Add(ShipId,Length);
	EnginePlumeBaseExtent.Add(ShipId,Derived.PlumeBase);
	EngineWakeBaseExtent.Add(ShipId,Derived.WakeBase);
	EnginePlumeExtent.Add(ShipId,Derived.Plume);
	EngineWakeExtent.Add(ShipId,Derived.Wake);
	EnginePlumePos.Add(ShipId,Trail->GetComponentLocation());
	EngineWakePos.Add(ShipId,Wake->GetComponentLocation());
	EngineWakeForward.Add(ShipId,Forward);
}

APaxCampaignVisualsActor::FPaxEngineLayerExtents APaxCampaignVisualsActor::DeriveEngineLayerExtents(
	double HullLengthCm,double FramingCm,double Throttle,double WakeLevel)
{
	// Authored engine emitter volume in cm (the campaign engine system sparks 260x170).
	constexpr double EmitterLengthCm=260.,EmitterWidthCm=170.;
	const double PlumeBase=FMath::Clamp(FramingCm*.00012,.9,3.6);
	const double WakeBase=FMath::Clamp(FramingCm*.00025,2.5,8.);
	FPaxEngineLayerExtents Out;
	const double PlumeScaleX=PlumeBase*(.55+.95*Throttle);
	const double WakeScaleX=WakeBase*(.55+1.2*WakeLevel);
	const double WakeScaleYZ=WakeBase*(.7+.5*WakeLevel);
	Out.PlumeScaleX=PlumeScaleX;Out.WakeScaleX=WakeScaleX;
	// Base: the emitter's own volume at its own component scale, nothing else.
	Out.PlumeBase=FVector(EmitterLengthCm*PlumeScaleX,EmitterWidthCm*PlumeBase,EmitterWidthCm*PlumeBase);
	Out.WakeBase=FVector(EmitterLengthCm*WakeScaleX,EmitterWidthCm*WakeScaleYZ,EmitterWidthCm*WakeScaleYZ);
	// Derived: base plus the hull-scaled reach each layer covers.
	Out.Plume=FVector(Out.PlumeBase.X+HullLengthCm*.25,Out.PlumeBase.Y,Out.PlumeBase.Z);
	Out.Wake=FVector(Out.WakeBase.X+HullLengthCm*.9,Out.WakeBase.Y,Out.WakeBase.Z);
	Out.BehindCm=HullLengthCm*.35+FramingCm*.006*(1.+WakeLevel);
	return Out;
}

FString APaxCampaignVisualsActor::DescribeEngineEmitters() const
{
	FString Out=TEXT("[");
	bool bFirst=true;
	for(const TPair<int32,TObjectPtr<UNiagaraComponent>>& Pair:EngineTrails)
	{
		const UNiagaraComponent* Plume=Pair.Value;
		const UNiagaraComponent* Wake=EngineWakes.FindRef(Pair.Key);
		if(!Plume){continue;}
		if(!bFirst){Out+=TEXT(",");}
		bFirst=false;
		const FVector PlumeExtent=EnginePlumeExtent.FindRef(Pair.Key);
		const FVector WakeExtent=EngineWakeExtent.FindRef(Pair.Key);
		const FVector PlumePos=EnginePlumePos.FindRef(Pair.Key);
		const FVector WakePos=EngineWakePos.FindRef(Pair.Key);
		const FVector Forward=EngineWakeForward.FindRef(Pair.Key);
		// How far the wake sits behind the nozzle along the ship's own axis: positive
		// means the layers are separated in flight direction, not stacked in one spot.
		const double WakeBehind=FVector::DotProduct(PlumePos-WakePos,Forward);
		const FVector PlumeBaseExtent=EnginePlumeBaseExtent.FindRef(Pair.Key);
		const FVector WakeBaseExtent=EngineWakeBaseExtent.FindRef(Pair.Key);
		Out+=FString::Printf(
			TEXT("{\"shipId\":%d,\"hullLengthCm\":%.0f,\"framingCm\":%.0f,\"cameraFramingCm\":%.0f,\"framingSpread\":%.2f,"
			     "\"plume\":{\"active\":%s,\"throttle\":%.3f,\"throttlePeak\":%.3f,\"plumeScale\":%.3f,"
			     "\"baseExtentCm\":[%.0f,%.0f,%.0f],\"extentCm\":[%.0f,%.0f,%.0f],"
			     "\"positionCm\":[%.0f,%.0f,%.0f]},"
			     "\"wake\":{\"active\":%s,\"level\":%.3f,\"levelPeak\":%.3f,\"wakeScale\":%.3f,"
			     "\"baseExtentCm\":[%.0f,%.0f,%.0f],\"extentCm\":[%.0f,%.0f,%.0f],"
			     "\"positionCm\":[%.0f,%.0f,%.0f],\"behindPlumeCm\":%.0f}}"),
			Pair.Key,EngineHullLength.FindRef(Pair.Key),EngineFramingCm.FindRef(Pair.Key),
			EngineCameraFramingCm.FindRef(Pair.Key),EngineFramingSpread.FindRef(Pair.Key),
			Plume->IsActive()?TEXT("true"):TEXT("false"),EngineThrottle.FindRef(Pair.Key),
			EngineThrottlePeak.FindRef(Pair.Key),Plume->GetComponentScale().X,
			PlumeBaseExtent.X,PlumeBaseExtent.Y,PlumeBaseExtent.Z,
			PlumeExtent.X,PlumeExtent.Y,PlumeExtent.Z,PlumePos.X,PlumePos.Y,PlumePos.Z,
			(Wake&&Wake->IsVisible())?TEXT("true"):TEXT("false"),EngineWakeLevel.FindRef(Pair.Key),
			EngineWakePeak.FindRef(Pair.Key),Wake?Wake->GetComponentScale().X:0.,
			WakeBaseExtent.X,WakeBaseExtent.Y,WakeBaseExtent.Z,
			WakeExtent.X,WakeExtent.Y,WakeExtent.Z,WakePos.X,WakePos.Y,WakePos.Z,WakeBehind);
	}
	Out+=TEXT("]");
	return Out;
}

int32 APaxCampaignVisualsActor::CountEnginesAboveThrottle(double Threshold) const
{
	int32 Count=0;
	for(const TPair<int32,double>& Pair:EngineThrottle){if(Pair.Value>Threshold){++Count;}}
	return Count;
}

double APaxCampaignVisualsActor::GetMaxEngineThrottle() const
{
	double Max=0.;
	for(const TPair<int32,double>& Pair:EngineThrottle){Max=FMath::Max(Max,Pair.Value);}
	return Max;
}

void APaxCampaignVisualsActor::ReleaseEngineTrail(int32 ShipId)
{
	if(UNiagaraComponent* Trail=EngineTrails.FindRef(ShipId))
	{
		Trail->Deactivate();
		Trail->DestroyComponent();
	}
	EngineTrails.Remove(ShipId);
	if(UNiagaraComponent* Wake=EngineWakes.FindRef(ShipId))
	{
		Wake->Deactivate();
		Wake->DestroyComponent();
	}
	EngineWakes.Remove(ShipId);
}

void APaxCampaignVisualsActor::ClearVisuals()
{
	HullHitLookup.Reset();
	for(const auto& Entry:EngineTrails){if(IsValid(Entry.Value)){Entry.Value->Deactivate();Entry.Value->DestroyComponent();}}
	EngineTrails.Reset();
	for (const auto& Entry : ShipVisuals)
	{
		UPaxShipVisualComponent* Visual = Entry.Value;
		if (IsValid(Visual))
		{
			Visual->Clear();
			RemoveInstanceComponent(Visual);
			Visual->DestroyComponent();
		}
	}
	ShipVisuals.Reset();
	BattleVisualOffsets.Reset();
	Observed.Reset();
	ShipPoses.Reset();
	SelectedParticipants.Reset();
	bObserved = false;
	ObservedTick = 0;
	SelectedShipIds.Reset(); SelectionMarkers->ClearInstances(); DestinationMarkers->ClearInstances();
	if (BattleFocusMarkers->GetInstanceCount()>0) { BattleFocusMarkers->ClearInstances(); }
	if (BattleEscortLinks->GetInstanceCount()>0) { BattleEscortLinks->ClearInstances(); }
	if (BattleEscortWarnings->GetInstanceCount()>0) { BattleEscortWarnings->ClearInstances(); }
	VisibleSelectedShips = VisibleDestinations = 0;
}

FVector APaxCampaignVisualsActor::SystemPosition(int32 SystemId) const
{
	if (Campaign != nullptr)
	{
		for (const FPaxCampaignSystem& System : Campaign->GetCampaign()->GetState().Systems)
		{
			if (System.Id == SystemId)
			{
				const FVector Local(System.X * APaxGalaxyMapActor::MapScale, System.Y * APaxGalaxyMapActor::MapScale, 0.0);
				return IsValid(Map) ? Map->GetActorTransform().TransformPosition(Local) : Local;
			}
		}
	}
	return FVector::ZeroVector;
}

FVector APaxCampaignVisualsActor::ShipPosition(const FPaxCampaignShip& Ship, bool bBattleParticipant, double Fraction)
{
	if (bBattleParticipant)
	{
		const FPaxCampaignBattle* Battle = Campaign->GetCampaign()->FindBattle(SelectedBattleId);
		if (Battle != nullptr)
		{
			return SystemPosition(Battle->SystemId) + FVector(Ship.BattleX, Ship.BattleY, 2000.0);
		}
	}
	const FPaxCampaignPoint Local = Campaign->GetCampaign()->GetShipLocalPosition(Ship.Id, Fraction);
    if(Map&&Map->IsPhysicalSystemModel()&&Map->GetFocusedSystemId()==Ship.SystemId&&!Ship.TransitTicks)
    {
        return Map->GetShipDisplayPosition(Ship.Id,Fraction);
    }
	const double Height=Campaign->GetCampaign()->GetState().Setup.bExpandedCatalog
		? PaxCampaignFlightHeight::ForExpanded(Local.X,Local.Y) : 1400.;
	const FVector LocalOffset(Local.X, Local.Y, Height);
	const FVector Offset = IsValid(Map) ? Map->GetActorTransform().TransformVector(LocalOffset) : LocalOffset;
	const FVector From = SystemPosition(Ship.SystemId);
	if (Ship.TransitTicks > 0 && Ship.TransitTotalTicks > 0 && Ship.DestinationSystemId > 0)
	{
		const double Progress = FMath::Clamp((Ship.TransitTotalTicks - Ship.TransitTicks + Fraction) / Ship.TransitTotalTicks, 0.0, 1.0);
		return FMath::Lerp(From, SystemPosition(Ship.DestinationSystemId), Progress) + Offset;
	}
	return From + Offset;
}

void APaxCampaignVisualsActor::SetBattleView(int32 BattleId)
{
	CancelBattleCameraTravel();
	if (BattleId == SelectedBattleId)
	{
		// A change of battle is handled below. Observer switches are consumed at
		// their own call site; keeping this path read-only avoids re-framing an
		// already fitted or explicitly pinned shot.
		UpdateBattleCamera();
		UpdateAdaptiveBattleFraming();
		return;
	}
	BattleVisualOffsets.Reset();
	SelectedBattleId = Campaign != nullptr && Campaign->GetCampaign()->FindBattle(BattleId) != nullptr ? BattleId : 0;
	if (SelectedBattleId > 0) { RigidDebris.LoadOptionalMeshes(*this); }
	bBattleCameraPinned=false;
	bAutomaticBattleFraming=false;
	bAdaptiveBattleFraming=false;
	bNeedsAdaptiveBattleFraming=SelectedBattleId>0;
	LastFramedTargetShipId=INDEX_NONE;
	LastFramedThreatShipIds.Reset();
	LastAdaptiveFramingBounds=FBox(ForceInit);
	bHasAdaptiveFramingBounds=false;
	BattleDistance=20000.f;BattleYaw=235.f;BattlePitch=35.f;BattlePan=FVector::ZeroVector;
	if (SelectedBattleId>0 && Campaign->GetCampaign()->GetState().Setup.FreeTravelVersion==1)
	{
		const auto& Domain=*Campaign->GetCampaign();
		float Extent=0.f;
		for (int32 Id:Domain.FindBattle(SelectedBattleId)->ShipIds)
		{
			if (const auto* Ship=Domain.FindShip(Id); Ship && Ship->BattleId==SelectedBattleId && Ship->Hull>0)
				Extent=FMath::Max(Extent,static_cast<float>(FMath::Max(FMath::Abs(Ship->BattleX),FMath::Abs(Ship->BattleY))));
		}
		BattleDistance=FMath::Clamp(10500.f+.78f*Extent,12000.f,21000.f);
	}
	BattleZoomBaseDistance=BattleDistance;
	ClearEffects();
	PrimeShotCursor();
	BattleCamera->SetActive(SelectedBattleId > 0);
	RefreshState();
	// A battle opened after an observer switch (the usual spectator return)
	// receives the participant framing once the real hulls exist.
	TryFrameBattleForObservation();
	// Normal battle entry receives the player/target/threat frame immediately;
	// RefreshState has already fitted it after the hulls were built.
	UpdateAdaptiveBattleFraming();
}

void APaxCampaignVisualsActor::SetBattleViewportInsets(float LeftFraction,float RightFraction)
{
	const float Left=FMath::Clamp(FMath::IsFinite(LeftFraction)?LeftFraction:0.f,0.f,.30f);
	const float Right=FMath::Clamp(FMath::IsFinite(RightFraction)?RightFraction:0.f,0.f,.30f);
	if (FMath::IsNearlyEqual(BattleViewportLeftInset,Left,.0005f)
		&& FMath::IsNearlyEqual(BattleViewportRightInset,Right,.0005f)) { return; }
	BattleViewportLeftInset=Left;
	BattleViewportRightInset=Right;
	// Pending observer framing is consumed where the switch happens: directly
	// for an open battle, or in the new-battle branch of SetBattleView. This
	// path only has to keep an already automatic shot fitted; a pinned shot is
	// never automatic by construction.
	if (bAutomaticBattleFraming && !bBattleCameraPinned)
	{
		if (bAdaptiveBattleFraming) { FrameAdaptiveBattleForCombat(false); }
		else { FrameBattleForObservation(); }
		return;
	}
	UpdateBattleCamera();
}

void APaxCampaignVisualsActor::SetBattleViewportRightInset(float Fraction)
{
	SetBattleViewportInsets(BattleViewportLeftInset,Fraction);
}

FVector APaxCampaignVisualsActor::GetBattleFocusWorldPosition() const
{
	return IsValid(BattleFocus) ? BattleFocus->GetComponentLocation() : FVector::ZeroVector;
}

void APaxCampaignVisualsActor::ClampBattlePan()
{
	BattlePan.X=FMath::Clamp(BattlePan.X,-14000.,14000.);
	BattlePan.Y=FMath::Clamp(BattlePan.Y,-14000.,14000.);
	BattlePan.Z=0.;
}

void APaxCampaignVisualsActor::UpdateBattleCamera()
{
	const FPaxCampaignBattle* Battle = Campaign != nullptr ? Campaign->GetCampaign()->FindBattle(SelectedBattleId) : nullptr;
	if (SelectedBattleId <= 0 || Battle == nullptr)
	{
		BattleCamera->Deactivate();
		if (BattleBackdropPlanet) { BattleBackdropPlanet->SetVisibility(false); }
		return;
	}
	const FVector PreviousLocation=BattleCamera->GetComponentLocation();
	BattleFocus->SetWorldLocation(SystemPosition(Battle->SystemId) + FVector(0.0, 0.0, 2000.0)+BattlePan);
	const FVector Offset=FRotator(BattlePitch,BattleYaw,0).Vector()*BattleDistance;
	const FRotator Rotation=(-Offset).Rotation();
	FVector CameraOffset=Offset;
	// The navigation rail and inspector are overlays, not a viewport split. Move
	// the lens sideways so the focus lands in the middle of the free map area
	// instead of underneath either rail. Translation (not rotation) keeps the
	// orbit centre and every world marker stable.
	if (BattleViewportRightInset > 0.f || BattleViewportLeftInset > 0.f)
	{
		// UCameraComponent::FieldOfView is horizontal in Unreal, so no aspect
		// multiplier belongs here. The lateral term is the offset between the
		// two rail widths at the focus depth; equal rails leave the lens centred.
		const double TanHalfHorizontal=FMath::Tan(FMath::DegreesToRadians(BattleCamera->FieldOfView*.5));
		const double Lateral=BattleDistance*TanHalfHorizontal
			*(BattleViewportRightInset-BattleViewportLeftInset);
		CameraOffset+=FRotationMatrix(Rotation).GetUnitAxis(EAxis::Y)*Lateral;
	}
	const FVector ShakeOffset=FRotationMatrix(Rotation).GetUnitAxis(EAxis::Y)*BattleShakeOffset.Y
		+FRotationMatrix(Rotation).GetUnitAxis(EAxis::Z)*BattleShakeOffset.Z;
	BattleCamera->SetRelativeLocation(CameraOffset+ShakeOffset);
	BattleCamera->SetRelativeRotation(Rotation+BattleShakeRotation);
	BattleCamera->Activate();
	UpdateBattleBackdropPlanet();
	SeparateBattleShipVisuals();
	if (Campaign && (Campaign->IsPaused() || BattleHitStopRemaining > 0.f)) { LayoutLargeBattleReadouts(); }
	// Paused camera inspection still updates the readable bracket thickness.
	if (!BattleCamera->GetComponentLocation().Equals(PreviousLocation,.01)) { UpdateSelectionMarkers(); }
}

void APaxCampaignVisualsActor::UpdateBattleBackdropPlanet()
{
	if (!BattleBackdropPlanet) { return; }
	const FPaxCampaignBattle* Battle = Campaign != nullptr ? Campaign->GetCampaign()->FindBattle(SelectedBattleId) : nullptr;
	if (SelectedBattleId <= 0 || Battle == nullptr || bBattleBackdropHiddenForFX)
	{
		BattleBackdropPlanet->SetVisibility(false);
		return;
	}
	if (BattleBackdropPlanet->GetStaticMesh() == nullptr)
	{
		UStaticMesh* PlanetMesh = UPaxAssetLibrary::LoadPlanetMesh(2);
		if (PlanetMesh == nullptr)
		{
			PlanetMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		}
		if (PlanetMesh == nullptr) { BattleBackdropPlanet->SetVisibility(false); return; }
		BattleBackdropPlanet->SetStaticMesh(PlanetMesh);
		BattleBackdropPlanet->SetMaterial(0, UPaxMaterialLibrary::CreatePlanetInstance(this, 2));
		BattleBackdropPlanet->SetForcedLodModel(1);
	}
	const FVector ViewDirection = FRotator(BattlePitch, BattleYaw, 0.).Vector();
	const FMatrix CameraBasis = FRotationMatrix((-ViewDirection).Rotation());
	const FVector Right = CameraBasis.GetUnitAxis(EAxis::Y);
	const FVector Up = CameraBasis.GetUnitAxis(EAxis::Z);
	const FVector Focus = BattleFocus->GetComponentLocation();
	const double Distance = FMath::Max(12000.f, BattleDistance);
	const double DesiredRadius = Distance * .26;
	BattleBackdropPlanet->SetWorldLocation(Focus - ViewDirection * (Distance * 2.4)
		- Right * (Distance * .54) + Up * (Distance * .30));
	const FBoxSphereBounds MeshBounds = BattleBackdropPlanet->GetStaticMesh()->GetBounds();
	const double BaseRadius = FMath::Max(1., MeshBounds.SphereRadius);
	BattleBackdropPlanet->SetWorldScale3D(FVector(DesiredRadius / BaseRadius));
	BattleBackdropPlanet->SetVisibility(true, true);
}

double APaxCampaignVisualsActor::DistanceScaleFor(double CameraDistanceCm)
{
	if (!FMath::IsFinite(CameraDistanceCm) || CameraDistanceCm <= 0.) { return BurstReferenceDistanceCm / BurstReferenceDistanceCm; }
	const double Ratio=CameraDistanceCm/BurstReferenceDistanceCm;
	const double Exponent=Ratio<1.?BurstNearDistanceExponent:BurstFarDistanceExponent;
	return FMath::Clamp(FMath::Pow(Ratio,Exponent),BurstMinDistanceScale,BurstMaxDistanceScale);
}
void APaxCampaignVisualsActor::SetBattleOrbitForTesting(float YawDegrees,float PitchDegrees)
{
	if (!FMath::IsFinite(YawDegrees) || !FMath::IsFinite(PitchDegrees)) { return; }
	CancelBattleCameraTravel();
	bBattleCameraPinned=true;bAutomaticBattleFraming=false;bAdaptiveBattleFraming=false;
	bNeedsAdaptiveBattleFraming=false;
	BattleYaw=FMath::Fmod(YawDegrees,360.f);
	BattlePitch=FMath::Clamp(PitchDegrees,10.f,80.f);
	UpdateBattleCamera();
}
void APaxCampaignVisualsActor::SetBattleDistanceForTesting(float DistanceCm)
{
	if (!FMath::IsFinite(DistanceCm)) { return; }
	CancelBattleCameraTravel();
	bBattleCameraPinned=true;bAutomaticBattleFraming=false;bAdaptiveBattleFraming=false;
	bNeedsAdaptiveBattleFraming=false;
	BattleDistance=FMath::Clamp(DistanceCm,700.f,45000.f);
	BattleZoomBaseDistance=BattleDistance;
	BurstDistanceScale=float(DistanceScaleFor(BattleDistance));
	UpdateBattleCamera();
	// A new zoom starts a new shot: fronts from the previous framing are dropped.
	DiscardWorldRipples();
	DiscardBarrierRings();
}
bool APaxCampaignVisualsActor::FocusBattleOnWorldPositionForTesting(const FVector& WorldPosition)
{
	const FPaxCampaignBattle* Battle=IsValid(Campaign)&&Campaign->HasActiveGame()
		?Campaign->GetCampaign()->FindBattle(SelectedBattleId):nullptr;
	if (!Battle) { return false; }
	CancelBattleCameraTravel();
	bBattleCameraPinned=true;bAutomaticBattleFraming=false;bAdaptiveBattleFraming=false;
	bNeedsAdaptiveBattleFraming=false;
	// The camera orbits whatever the presentation focuses on; without this the
	// close zoom looks at the system centre instead of the actual fight.
	BattlePan=WorldPosition-(SystemPosition(Battle->SystemId)+FVector(0.,0.,2000.));
	ClampBattlePan();
	UpdateBattleCamera();
	// Fronts left over from the previous focus would drift through the new frame.
	DiscardWorldRipples();
	DiscardBarrierRings();
	return true;
}
void APaxCampaignVisualsActor::SetFXOnlyBackdropForTesting(bool bFXOnly)
{
	// Measurement path: a neutral sky so the ripple can be isolated in pixels.
	// Ships, hulls and every effect stay visible, only the star backdrop goes.
	UWorld* World=GetWorld();
	if (!World) { return; }
	bBattleBackdropHiddenForFX = bFXOnly;
	if (BattleBackdropPlanet) { BattleBackdropPlanet->SetVisibility(!bFXOnly && SelectedBattleId > 0); }
	for (TActorIterator<APaxGalaxyMapActor> It(World); It; ++It)
	{
		It->SetActorHiddenInGame(bFXOnly);
	}
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor=*It;
		if (Actor==this) { continue; }
		const FString Name=Actor->GetName();
		FVector Origin=FVector::ZeroVector;FVector Extent=FVector::ZeroVector;
		Actor->GetActorBounds(false,Origin,Extent);
		if (bFXOnly) { UE_LOG(LogTemp,Warning,TEXT("PaxFXOnly actor=%s radius=%.0f"),*Name,Extent.Size()); }
		if (Name.Contains(TEXT("Nebula"))||Name.Contains(TEXT("Starfield"))||Name.Contains(TEXT("Backdrop"))
			||Name.Contains(TEXT("PaxRenderPipeline"))||Name.Contains(TEXT("PaxTitleScene"))
			||Extent.Size()>150000.)
		{
			Actor->SetActorHiddenInGame(bFXOnly);
		}
	}
	if (bFXOnly)
	{
		// A capture starts from a clean slate: nothing that is already expanding may
		// leak into the measured frames.
		DiscardWorldRipples();
	DiscardBarrierRings();
		// The measurement path measures effect pixels: the command bar and every
		// other viewport widget would otherwise sit inside the crop as bright text.
		if (UWorld* ViewWorld = GetWorld())
		{
			if (UGameViewportClient* Viewport = ViewWorld->GetGameViewport())
			{
				Viewport->RemoveAllViewportWidgets();
			}
		}
		TInlineComponentArray<UStaticMeshComponent*> Meshes;
		GetComponents(Meshes);
		for (UStaticMeshComponent* Mesh:Meshes)
		{
			UE_LOG(LogTemp,Warning,TEXT("PaxFXOnly mesh=%s radius=%.0f"),*Mesh->GetName(),Mesh->Bounds.SphereRadius);
			// Measurement path: hulls, planets and markers go too, so only effect
			// geometry remains against the neutral sky. Effect pools stay visible.
			const FString MeshName=Mesh->GetName();
			// The world-space shock front is effect geometry in its own component and
			// must survive the measurement path, like the effect pools do.
			const bool bEffectPool=MeshName.Contains(TEXT("Pool"))
				||MeshName.Contains(TEXT("Ripple"));
			if (!bEffectPool) { Mesh->SetVisibility(false, true); }
		}
	}
}
void APaxCampaignVisualsActor::SuppressCampaignEffectsForTesting()
{
	// A baseline frame with the same camera and the fx gone is the only clean
	// reference a pixel measurement can subtract from in front of a nebula.
	UWorld* World=GetWorld();
	for (TObjectIterator<UNiagaraComponent> It; It; ++It)
	{
		UNiagaraComponent* Burst=*It;
		if (!IsValid(Burst)||Burst->GetWorld()!=World) { continue; }
		const FString Name=Burst->GetAsset()?Burst->GetAsset()->GetName():FString();
		if (Name.StartsWith(TEXT("NS_Campaign")))
		{
			Burst->Deactivate();
			Burst->SetVisibility(false,true);
		}
	}
	for (UInstancedStaticMeshComponent* Pool : EffectPools)
	{
		if (Pool) { Pool->SetVisibility(false, true); }
	}
	if (RippleDiscs) { RippleDiscs->SetVisibility(false, true); }
	BurstGrowth.Reset();
}
void APaxCampaignVisualsActor::SetCaptureLookForTesting(bool bFlat)
{
	if (!IsValid(BattleCamera)) { return; }
	// The world's unbound post-process volume outranks the camera, so the capture
	// look has to be written into every active volume as well.
	UWorld* World=GetWorld();
	auto Apply=[bFlat](FPostProcessSettings& S)
	{
		if (!bFlat)
		{
			S.bOverride_BloomIntensity=false;
			S.bOverride_BloomThreshold=false;
			S.bOverride_AutoExposureMethod=false;
			S.bOverride_AutoExposureMinBrightness=false;
			S.bOverride_AutoExposureMaxBrightness=false;
			return;
		}
		// Bloom is the part that smears the hull behind the detonation; exposure is
		// left to the scene so the capture keeps the authored look.
		S.bOverride_BloomIntensity=true;
		S.BloomIntensity=.12f;
		S.bOverride_BloomThreshold=true;
		S.BloomThreshold=1.5f;
	};
	for (TObjectIterator<UPostProcessComponent> It; It; ++It)
	{
		UPostProcessComponent* Volume=*It;
		if (!IsValid(Volume)||Volume->GetWorld()!=World) { continue; }
		Apply(Volume->Settings);
	}
	FPostProcessSettings& Post=BattleCamera->PostProcessSettings;
	if (!bFlat)
	{
		Post.bOverride_BloomIntensity=false;
		Post.bOverride_AutoExposureMethod=false;
		Post.bOverride_AutoExposureMinBrightness=false;
		Post.bOverride_AutoExposureMaxBrightness=false;
		return;
	}
	// Evidence frames must show the hull while the detonation flashes: tame the
	// bloom and lock exposure instead of letting auto-exposure blow the frame out.
	Apply(Post);
}
bool APaxCampaignVisualsActor::OffsetBattleFocusTowardCameraForTesting(double Cm)
{
	if (!IsValid(BattleCamera)) { return false; }
	CancelBattleCameraTravel();
	bBattleCameraPinned=true;bAutomaticBattleFraming=false;bAdaptiveBattleFraming=false;
	bNeedsAdaptiveBattleFraming=false;
	const FVector Focus=BattleFocus->GetComponentLocation();
	FVector Direction=(BattleCamera->GetComponentLocation()-Focus).GetSafeNormal();
	if (Direction.IsNearlyZero()) { return false; }
	// A 700 cm orbit would put the lens against the hull; step the look-at point
	// toward the eye so the ship and its burst both stay readable.
	BattlePan+=Direction*Cm;
	UpdateBattleCamera();
	// Reframing is a cut, not a pan: running fronts belong to the old shot.
	DiscardWorldRipples();
	DiscardBarrierRings();
	return true;
}
void APaxCampaignVisualsActor::SpawnKillBurstForTesting(EPaxSharedCombatKind Family,const FVector& Position,double Radius,int32 TargetShipId,bool bShieldContact)
{
	AddFeedbackImpact({EEffectKind::Explosion,Position,Radius,Family,TargetShipId,bShieldContact});
}
EPaxSharedCombatKind APaxCampaignVisualsActor::KillingWeaponKind(int32 TargetShipId) const
{
	// A capture asks for one family palette; the real kill then carries it, so the
	// frame holds a single detonation on the wreck with the authored family colour.
	if (KillFamilyOverride != EPaxSharedCombatKind::Explosion) { return KillFamilyOverride; }
	if (!IsValid(Campaign) || !Campaign->HasActiveGame() || TargetShipId <= 0) { return EPaxSharedCombatKind::Explosion; }
	const auto& Journal=Campaign->GetCampaign()->GetCombatShotJournal();
	// The newest hull-damaging shot on the wreck identifies the killing family;
	// damage over time without an attributed shot keeps the default palette.
	for (int32 Index=Journal.size()-1; Index>=0; --Index)
	{
		const auto& Shot=Journal[Index];
		if (Shot.TargetShipId!=TargetShipId || Shot.BattleId!=SelectedBattleId || Shot.HullDamage<=0) { continue; }
		const auto* Module=FPaxCampaignCatalog::Module(Shot.WeaponModuleId);
		if (!Module) { continue; }
		return FPaxSharedCombatPresentation::WeaponFamily(FString(Module->Family.c_str()));
	}
	return EPaxSharedCombatKind::Explosion;
}

void APaxCampaignVisualsActor::RefreshState()
{
	if (bRefreshing) { return; }
	TGuardValue<bool> Guard(bRefreshing, true);
	LastMapProjectionRevision = IsValid(Map) ? Map->GetProjectionRevision() : 0;
	if (!IsValid(Campaign) || !Campaign->HasActiveGame() || !Campaign->IsNetworkSynchronized())
	{
		ClearVisuals();
		ClearEffects();
		BattleCamera->Deactivate();
		return;
	}
	const FPaxCampaign* Domain = Campaign->GetCampaign();
	const FPaxCampaignState& State = Domain->GetState();
	const int32 ObserverEmpire=ObserverEmpireOverride>=0?ObserverEmpireOverride:State.PlayerEmpireId;
	SelectedParticipants.Reset();
	if (const FPaxCampaignBattle* Battle = Domain->FindBattle(SelectedBattleId))
	{
		for (int32 ShipId : Battle->ShipIds) { SelectedParticipants.Add(ShipId); }
	}
	else if (SelectedBattleId != 0) { SelectedBattleId = 0; ClearEffects(); }
	const double Fraction = FMath::Clamp(Campaign->GetClockRemainder() / FPaxCampaign::TickSeconds, 0.0, .999999);
	TSet<int32> Alive;
	HullHitLookup.Reset();
	for (const FPaxCampaignShip& Ship : State.Ships)
	{
		if (Ship.Hull <= 0) { continue; }
		const FPaxCampaignDesign* Design = Domain->FindDesign(Ship.DesignId, Ship.DesignRevision);
		if (Design == nullptr) { continue; }
		Alive.Add(Ship.Id);
		TObjectPtr<UPaxShipVisualComponent>* Found = ShipVisuals.Find(Ship.Id);
		UPaxShipVisualComponent* Visual = Found != nullptr ? Found->Get() : nullptr;
		if (!IsValid(Visual))
		{
			Visual = NewObject<UPaxShipVisualComponent>(this);
			AddInstanceComponent(Visual);
			Visual->SetupAttachment(VisualRoot);
			Visual->RegisterComponent();
			ShipVisuals.Add(Ship.Id, Visual);
		}
		TArray<int32> Modules;
		for (int32 ModuleId : Design->ModuleIds) { Modules.Add(ModuleId); }
		if (!Visual->SetDesign(Design->HullId, Design->CoreId, Modules, FactionAccent(Ship.OwnerEmpireId)))
		{
			Visual->SetVisibility(false, true);
			for (UStaticMeshComponent* Mesh : Visual->GetMeshes()) { Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision); }
			continue;
		}
		Visual->SetPreviewMode(false);
        const bool PhysicalScale=Map&&Map->IsPhysicalSystemModel()&&Map->GetFocusedSystemId()==Ship.SystemId&&Map->GetSystemViewMode()==EPaxSystemViewMode::PhysicalScale&&SelectedBattleId==0;
        if(PhysicalScale)for(UStaticMeshComponent* Mesh:Visual->GetMeshes())if(Mesh->GetCollisionEnabled()!=ECollisionEnabled::NoCollision)Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		if (State.Setup.bExpandedCatalog)
		{
			const auto* Hull = FPaxCampaignCatalog::Hull(Design->HullId);
			const float Size = Hull ? FMath::Clamp(30.f + Hull->Tier * 15.f,35.f,180.f) : 65.f;
            // Fictional authored hull dimensions in metres, not measured
            // astronomical data. Cartographic symbols remain a separate pool.
            // The battle is a tactical display: retain class proportions while
            // making individual hulls legible at the adaptive mid-range camera.
            // The 38x presentation scale leaves real room for the target switch
            // journey instead of reading as a field of pixel-sized contacts.
            const bool TacticalBattle=State.Setup.CombatFeedbackVersion==1&&SelectedBattleId>0;
            const bool TacticalSystem=Map&&Map->IsPhysicalSystemModel()&&Map->GetFocusedSystemId()==Ship.SystemId&&SelectedBattleId==0;
            const float Projected=PhysicalScale?float(Size*.001/PaxPhysicalWorld::AuKm*Map->GetWorldUnitsPerAU()*Map->GetActorScale3D().GetAbsMax())
                :TacticalBattle?Size*38.f:TacticalSystem?Size*3.7f:Size;
			Visual->SetDisplayMaxDimension(Projected,PhysicalScale);
		}
		else { Visual->SetDisplayLength(DisplayLength(Design->HullId)); }
		const bool bParticipant = SelectedBattleId > 0 && Ship.BattleId == SelectedBattleId && SelectedParticipants.Contains(Ship.Id);
        const bool Isolated=Map&&Map->IsPhysicalSystemModel()&&Map->GetFocusedSystemId()>0;
		const bool bIntelContact=Domain->CanDetectGalaxyShip(ObserverEmpire,Ship);
		const bool bVisible = bIntelContact&&(SelectedBattleId == 0 || bParticipant)&&(!Isolated||SelectedBattleId>0||(Ship.SystemId==Map->GetFocusedSystemId()&&!Ship.TransitTicks));
		Visual->SetVisibility(bVisible, true);
		UpdateEngineTrail(Ship.Id, Visual, bVisible && SelectedBattleId > 0 && bParticipant);
		BattleVisualOffsets.Remove(Ship.Id);
		Visual->SetWorldLocation(ShipPosition(Ship, bParticipant, Fraction));
		FVector Facing = FVector(Ship.OwnerEmpireId % 2 == 0 ? 1.0 : -1.0, 0.0, 0.0);
		if (Ship.TransitTicks > 0) { Facing = SystemPosition(Ship.DestinationSystemId) - SystemPosition(Ship.SystemId); }
		else if (bParticipant)
		{
            const bool RichFacing=State.Setup.CombatFeedbackVersion==1;
            const FShipPose* PreviousPose=ShipPoses.Find(Ship.Id);
            const FVector Displacement=PreviousPose&&PreviousPose->bInitialized?Visual->GetComponentLocation()-PreviousPose->Position:FVector::ZeroVector;
            if(RichFacing&&!Displacement.IsNearlyZero(1.)) {Facing=Displacement;Facing.Z=0.;}
            else if(RichFacing&&Ship.bRetreating) {Facing=FVector((Ship.OwnerEmpireId==0?-12000.:12000.)-Ship.BattleX,0.,0.);}
            else if(RichFacing&&Ship.bManualBattleMove) {Facing=FVector(Ship.MoveTargetX-Ship.BattleX,Ship.MoveTargetY-Ship.BattleY,0.);}
			else if (const FPaxCampaignShip* Target = Domain->FindShip(Ship.TargetShipId))
			{
				Facing = FVector(Target->BattleX - Ship.BattleX, Target->BattleY - Ship.BattleY, 0.0);
			}
			else if (Ship.bManualBattleMove) { Facing = FVector(Ship.MoveTargetX - Ship.BattleX, Ship.MoveTargetY - Ship.BattleY, 0.0); }
		}
		else if (Ship.OrderKind != EPaxCampaignOrderKind::None)
		{
			FVector Destination;
			if (GetShipDestinationWorldPosition(Ship.Id, Destination)) { Facing = Destination-Visual->GetComponentLocation(); Facing.Z = 0.; }
		}
		if (!Facing.IsNearlyZero())
		{
			FRotator Desired=Facing.Rotation();
			FShipPose& Pose=ShipPoses.FindOrAdd(Ship.Id);
			const FVector Position=Visual->GetComponentLocation();
			const bool Rich=State.Setup.CombatFeedbackVersion==1;
			if(Rich&&Pose.bInitialized&&PresentationDelta>0.f)
			{
				Desired.Roll=FMath::Clamp(FMath::FindDeltaAngleDegrees(Pose.Rotation.Yaw,Desired.Yaw)*.12f,-6.f,6.f);
				Pose.Rotation=FMath::RInterpTo(Pose.Rotation,Desired,PresentationDelta,8.f);
			}
			else if(!Pose.bInitialized||!Rich){Pose.Rotation=Desired;}
			Visual->SetWorldRotation(Pose.Rotation);
			if(Rich&&Pose.bInitialized&&PresentationDelta>0.f&&SelectedBattleId>0
				&&FVector::DistSquared(Position,Pose.Position)>1.)
			{
				const FVector Tail=Position-Visual->GetForwardVector()*FMath::Max(28.,Visual->GetLocalVisualBounds().GetExtent().X*.8);
				AddFeedbackEffect(EEffectKind::Engine,Tail,Tail,FVector(.5,.08,.08),.10f,false,true);
			}
			Pose.Position=Position;Pose.bInitialized=true;
		}
		const TArray<TObjectPtr<UStaticMeshComponent>>& Meshes = Visual->GetMeshes();
		for (int32 Index = 0; Index < Meshes.Num(); ++Index)
		{
			UStaticMeshComponent* Mesh = Meshes[Index];
            const bool LocalStar=Map&&Map->IsPhysicalSystemModel()&&Map->GetFocusedSystemId()==Ship.SystemId&&!Ship.TransitTicks&&SelectedBattleId==0;
            if(bool(Mesh->LightingChannels.bChannel0)==LocalStar||Mesh->LightingChannels.bChannel1||bool(Mesh->LightingChannels.bChannel2)!=LocalStar)
                Mesh->SetLightingChannels(!LocalStar,false,LocalStar);
			if (Index == 0 && bVisible&&!PhysicalScale)
			{
				if (Mesh->GetCollisionEnabled() != ECollisionEnabled::QueryOnly)
				{
					Mesh->SetCollisionObjectType(ECC_WorldDynamic);
					FCollisionResponseContainer Responses(ECR_Ignore);
					Responses.SetResponse(ECC_Visibility, ECR_Block);
					Mesh->SetCollisionResponseToChannels(Responses);
					Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
				}
				// The lookup is rebuilt each refresh even when collision stays intact.
				HullHitLookup.Add(TWeakObjectPtr<UPrimitiveComponent>(Mesh), Ship.Id);
			}
			else if(Mesh->GetCollisionEnabled()!=ECollisionEnabled::NoCollision) { Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision); }
		}
	}
	SeparateBattleShipVisuals();
	ObserveEffects(); // Dead hulls still exist here for the final actual impact.
	TArray<int32> RemoveIds;
	for (const auto& Entry : ShipVisuals) { if (!Alive.Contains(Entry.Key)) { RemoveIds.Add(Entry.Key); } }
	for (int32 ShipId : RemoveIds)
	{
		UPaxShipVisualComponent* Visual = ShipVisuals.FindChecked(ShipId);
		if (IsValid(Visual)) { Visual->Clear(); RemoveInstanceComponent(Visual); Visual->DestroyComponent(); }
		ReleaseEngineTrail(ShipId);
		ShipVisuals.Remove(ShipId);
		ShipPoses.Remove(ShipId);
		BattleVisualOffsets.Remove(ShipId);
	}
	UpdateBattleCamera();
	UpdateAdaptiveBattleFraming();
	UpdateSelectionMarkers();
}

int32 APaxCampaignVisualsActor::GetShipIdForComponent(UPrimitiveComponent* Component) const
{
	if (IsHidden() || !IsValid(Component) || !Campaign || !Campaign->IsNetworkSynchronized()) { return 0; }
	if (const int32* Id = HullHitLookup.Find(TWeakObjectPtr<UPrimitiveComponent>(Component))) { return *Id; }
	return 0;
}

int32 APaxCampaignVisualsActor::GetLiveVisualCount() const
{
	int32 Count = 0;
	for (const auto& Entry : ShipVisuals) { if (IsValid(Entry.Value) && Entry.Value->GetPartCount() > 0) { ++Count; } }
	return Count;
}

void APaxCampaignVisualsActor::EnsureEffectPool()
{
	if(Campaign&&Campaign->GetCampaign()->GetState().Setup.CombatFeedbackVersion==1)
	{EnsureFeedbackEffectPool();return;}
	if ((!bRichEffectPool&&EffectSlots.Num() == GetEffectCapacity()) || Effects->GetStaticMesh() == nullptr) { return; }
	for(UInstancedStaticMeshComponent* Pool:EffectPools){if(Pool){Pool->ClearInstances();}}
	bRichEffectPool=false;
	Effects->ClearInstances();
	const int32 Capacity = GetEffectCapacity();
	EffectSlots.SetNum(Capacity);
	if (UMaterialInstanceDynamic* Material = UPaxMaterialLibrary::CreateStarInstance(this, FLinearColor(1.0f, .58f, .16f), 3.0f))
	{
		Effects->SetMaterial(0, Material);
	}
	for (int32 Index = 0; Index < Capacity; ++Index)
	{
		EffectSlots[Index]=FEffectSlot();EffectSlots[Index].PoolInstance=Index;
		Effects->AddInstance(FTransform(FRotator::ZeroRotator, FVector::ZeroVector, FVector::ZeroVector));
	}
	ActiveEffects = 0;
	NextEffectSlot = 0;
}

void APaxCampaignVisualsActor::ClearEffects()
{
	ClearCombatReadouts();
	DamageDirectionMarkers.Reset();
	if (DamageDirectionWidget) { DamageDirectionWidget->InvalidateLayoutAndVolatility(); }
	RetireCampaignHitBursts();
	RigidDebris.Clear();
	for (int32 Index = 0; Index < EffectSlots.Num(); ++Index)
	{
		const EEffectKind Kind=EffectSlots[Index].Kind;const int32 Instance=EffectSlots[Index].PoolInstance;
		if(auto* Pool=EffectPool(Kind);Pool&&Pool->GetInstanceCount()>Instance)
		{Pool->UpdateInstanceTransform(Instance,FTransform(FRotator::ZeroRotator,FVector::ZeroVector,FVector::ZeroVector),false,false,true);}
		EffectSlots[Index] = FEffectSlot();
		EffectSlots[Index].Kind=Kind;EffectSlots[Index].PoolInstance=Instance;
	}
	for(UInstancedStaticMeshComponent* Pool:EffectPools){if(Pool&&Pool->GetInstanceCount()>0){Pool->MarkRenderStateDirty();}}
	ActiveEffects = 0;
	NextEffectSlot = 0;
}

FVector APaxCampaignVisualsActor::BattleVisualOffset(int32 ShipId) const
{
    const FVector* Offset = BattleVisualOffsets.Find(ShipId);
    return Offset ? *Offset : FVector::ZeroVector;
}

void APaxCampaignVisualsActor::SeparateBattleShipVisuals()
{
    if (SelectedBattleId <= 0 || !IsValid(BattleCamera) || !IsValid(Campaign) || !Campaign->HasActiveGame()) { return; }
    const auto& Domain = *Campaign->GetCampaign();
    const FPaxCampaignBattle* Battle = Domain.FindBattle(SelectedBattleId);
    if (!Battle) { return; }
    FVector2D Viewport(1920.,1080.);
    if (UWorld* World = GetWorld())
    {
        if (UGameViewportClient* Client = World->GetGameViewport())
        {
            FVector2D Size;
            Client->GetViewportSize(Size);
            if (Size.X > 1. && Size.Y > 1.) { Viewport = Size; }
        }
    }
    const double TanHalf = FMath::Tan(FMath::DegreesToRadians(double(BattleCamera->FieldOfView) * .5));
    if (!FMath::IsFinite(TanHalf) || TanHalf <= KINDA_SMALL_NUMBER) { return; }
    const FTransform CameraTransform = BattleCamera->GetComponentTransform();
    const FVector Right = BattleCamera->GetRightVector();
    TArray<PaxBattleScreenLayout::FShipBounds> Projected;
    TMap<int32, double> Depths;
    for (const int32 ShipId : Battle->ShipIds)
    {
        const auto* Ship = Domain.FindShip(ShipId);
        auto* Entry = ShipVisuals.Find(ShipId);
        UPaxShipVisualComponent* Visual = Entry ? Entry->Get() : nullptr;
        if (!Ship || Ship->Hull <= 0 || Ship->BattleId != SelectedBattleId || !IsValid(Visual) || !Visual->IsVisible()) { continue; }
        // Make repeated camera updates idempotent; RefreshState removes this
        // offset when it places each hull back at the authority position.
        if (const FVector* Previous = BattleVisualOffsets.Find(ShipId)) { Visual->AddWorldOffset(-*Previous); }
        BattleVisualOffsets.Remove(ShipId);
        FBox Bounds;
        if (!GetShipWorldBounds(ShipId, Bounds)) { continue; }
        FBox2D Rect(ForceInit);
        bool bInFront = true;
        for (int32 Corner = 0; Corner != 8; ++Corner)
        {
            const FVector World((Corner & 1) ? Bounds.Max.X : Bounds.Min.X,
                (Corner & 2) ? Bounds.Max.Y : Bounds.Min.Y, (Corner & 4) ? Bounds.Max.Z : Bounds.Min.Z);
            const FVector Local = CameraTransform.InverseTransformPosition(World);
            if (Local.X <= 1.) { bInFront = false; break; }
            // Horizontal FOV; square pixels use the same focal length in X/Y.
            const double Focal = Viewport.X / (2. * TanHalf);
            Rect += FVector2D(Viewport.X * .5 + Focal * Local.Y / Local.X,
                Viewport.Y * .5 - Focal * Local.Z / Local.X);
        }
        const double Depth = CameraTransform.InverseTransformPosition(Visual->GetComponentLocation()).X;
        if (bInFront && Rect.bIsValid && Depth > 1. && Rect.GetSize().X < Viewport.X * 4.
            && Rect.GetSize().Y < Viewport.Y * 4.)
        {
            Projected.Add({ShipId, Rect});
            Depths.Add(ShipId, Depth);
        }
    }
    TMap<int32, double> PixelOffsets;
    PaxBattleScreenLayout::Separate(MoveTemp(Projected), PixelOffsets);
    for (const auto& Pair : PixelOffsets)
    {
        auto* Entry = ShipVisuals.Find(Pair.Key);
        const double* Depth = Depths.Find(Pair.Key);
        if (!Entry || !IsValid(Entry->Get()) || !Depth) { continue; }
        const FVector Offset = Right * (Pair.Value * 2. * TanHalf * *Depth / Viewport.X);
        Entry->Get()->AddWorldOffset(Offset);
        BattleVisualOffsets.Add(Pair.Key, Offset);
    }
}

bool APaxCampaignVisualsActor::ProjectWorldToViewport(const FVector& WorldPosition, FVector2D& OutScreen) const
{
	const UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (PC && PC->ProjectWorldLocationToScreen(WorldPosition, OutScreen, false)) { return true; }
	// Automated fixtures have a camera but no local player controller. Use the
	// battle lens itself so the direction math still has a deterministic viewport.
	if (!BattleCamera) { return false; }
	const FVector Local = BattleCamera->GetComponentTransform().InverseTransformPosition(WorldPosition);
	if (Local.X <= 1.f) { return false; }
	const float TanHalfFov = FMath::Tan(FMath::DegreesToRadians(BattleCamera->FieldOfView * .5f));
	if (TanHalfFov <= KINDA_SMALL_NUMBER) { return false; }
	int32 SizeX = 1920, SizeY = 1080;
	if (World && World->GetGameViewport() && World->GetGameViewport()->Viewport)
	{
		const FIntPoint ViewportSize = World->GetGameViewport()->Viewport->GetSizeXY();
		if (ViewportSize.X > 0 && ViewportSize.Y > 0) { SizeX = ViewportSize.X; SizeY = ViewportSize.Y; }
	}
	const float Aspect = static_cast<float>(SizeX) / FMath::Max(1, SizeY);
	const float NdcX = Local.Y / (Local.X * TanHalfFov * Aspect);
	const float NdcY = -Local.Z / (Local.X * TanHalfFov);
	OutScreen = FVector2D((NdcX * .5f + .5f) * SizeX, (NdcY * .5f + .5f) * SizeY);
	return true;
}

int32 APaxCampaignVisualsActor::AddIncomingDamageDirection(const FVector& SourceWorld,
	int32 TargetShipId, bool bShield, float Duration, FVector2D* OutScreenDirection)
{
	if (OutScreenDirection) { *OutScreenDirection = FVector2D::ZeroVector; }
	if (!Campaign || !IsPlayerShip(TargetShipId)) { return INDEX_NONE; }
	FVector TargetWorld;
	if (!GetShipWorldPosition(TargetShipId, TargetWorld)) { return INDEX_NONE; }

	FVector2D SourceScreen, TargetScreen;
	const bool bSourceProjected = ProjectWorldToViewport(SourceWorld, SourceScreen);
	const bool bTargetProjected = ProjectWorldToViewport(TargetWorld, TargetScreen);
	FVector2D Direction = bSourceProjected && bTargetProjected
		? (SourceScreen - TargetScreen).GetSafeNormal() : FVector2D::ZeroVector;
	if (Direction.IsNearlyZero())
	{
		// A source behind the lens has no screen projection. Its world offset still
		// gives the edge marker a stable direction until the camera turns toward it.
		const FVector Delta = SourceWorld - TargetWorld;
		const FVector Right = BattleCamera ? BattleCamera->GetRightVector() : FVector::RightVector;
		const FVector Up = BattleCamera ? BattleCamera->GetUpVector() : FVector::UpVector;
		Direction = FVector2D(FVector::DotProduct(Delta, Right),
			-FVector::DotProduct(Delta, Up)).GetSafeNormal();
	}

	if (OutScreenDirection) { *OutScreenDirection = Direction; }

	bool bOffScreen = !bSourceProjected;
	if (const UWorld* World = GetWorld(); World && bSourceProjected)
	{
		if (APlayerController* PC = World->GetFirstPlayerController())
		{
			int32 SizeX = 0, SizeY = 0;
			PC->GetViewportSize(SizeX, SizeY);
			bOffScreen = SourceScreen.X < 0.f || SourceScreen.Y < 0.f
				|| SourceScreen.X > SizeX || SourceScreen.Y > SizeY;
		}
	}

	// Rapid fire from one shooter refreshes its existing arc instead of stacking
	// identical markers. That keeps a broadside readable as one direction.
	for (int32 Index = 0; Index < DamageDirectionMarkers.Num(); ++Index)
	{
		FPaxDamageDirectionMarker& Existing = DamageDirectionMarkers[Index];
		if (Existing.TargetShipId == TargetShipId && Existing.bShield == bShield
			&& FVector2D::DotProduct(Existing.ScreenDirection, Direction) > .86f)
		{
			Existing.SourceWorld = SourceWorld;
			Existing.bSourceOffScreen = bOffScreen;
			Existing.Remaining = Existing.Duration = FMath::Max(.15f, Duration);
			if (DamageDirectionWidget) { DamageDirectionWidget->InvalidateLayoutAndVolatility(); }
			return Index;
		}
	}

	if (DamageDirectionMarkers.Num() >= DamageDirectionMarkerCapacity)
	{
		int32 Oldest = 0;
		for (int32 Index = 1; Index < DamageDirectionMarkers.Num(); ++Index)
		{
			if (DamageDirectionMarkers[Index].Remaining < DamageDirectionMarkers[Oldest].Remaining) { Oldest = Index; }
		}
		DamageDirectionMarkers.RemoveAt(Oldest);
	}

	FPaxDamageDirectionMarker Marker;
	Marker.TargetShipId = TargetShipId;
	Marker.SourceWorld = SourceWorld;
	Marker.TargetWorld = TargetWorld;
	Marker.ScreenDirection = Direction;
	Marker.Color = bShield ? FPaxUiTheme::Cyan() : FPaxUiTheme::Coral();
	Marker.Remaining = Marker.Duration = FMath::Max(.15f, Duration);
	Marker.bShield = bShield;
	Marker.bSourceOffScreen = bOffScreen;
	DamageDirectionMarkers.Add(Marker);
	if (DamageDirectionWidget) { DamageDirectionWidget->InvalidateLayoutAndVolatility(); }
	return DamageDirectionMarkers.Num() - 1;
}

int32 APaxCampaignVisualsActor::SpawnIncomingDamageDirectionForTesting(const FVector& SourceWorld,
	int32 TargetShipId, bool bShield, float Duration)
{
	return AddIncomingDamageDirection(SourceWorld, TargetShipId, bShield, Duration);
}

void APaxCampaignVisualsActor::AdvanceDamageDirectionMarkers(float DeltaSeconds)
{
	const float Step = FMath::Max(0.f, DeltaSeconds);
	for (int32 Index = DamageDirectionMarkers.Num() - 1; Index >= 0; --Index)
	{
		DamageDirectionMarkers[Index].Remaining -= Step;
		if (DamageDirectionMarkers[Index].Remaining <= 0.f) { DamageDirectionMarkers.RemoveAt(Index); }
	}
	// UMG only repaints a custom NativePaint widget after a slate invalidation.
	// Keep the fade and edge motion live while the list is non-empty.
	if (DamageDirectionWidget && !DamageDirectionMarkers.IsEmpty())
	{
		DamageDirectionWidget->InvalidateLayoutAndVolatility();
	}
}

void APaxCampaignVisualsActor::EnsureDamageDirectionWidget()
{
	if (IsValid(DamageDirectionWidget)) { return; }
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->IsLocalController() || !World->GetGameViewport()) { return; }
	DamageDirectionWidget = CreateWidget<UPaxDamageDirectionWidget>(PC, UPaxDamageDirectionWidget::StaticClass());
	if (!DamageDirectionWidget) { return; }
	DamageDirectionWidget->SetVisuals(this);
	DamageDirectionWidget->AddToViewport(22);
	int32 ViewX = 0, ViewY = 0;
	PC->GetViewportSize(ViewX, ViewY);
	if (ViewX > 0 && ViewY > 0)
	{
		DamageDirectionWidget->SetAnchorsInViewport(FAnchors(0.f, 0.f, 1.f, 1.f));
		DamageDirectionWidget->SetDesiredSizeInViewport(FVector2D(ViewX, ViewY));
		DamageDirectionWidget->SetPositionInViewport(FVector2D::ZeroVector);
	}
	DamageDirectionWidget->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void APaxCampaignVisualsActor::AddEffect(const FTransform& LocalTransform, float Duration, bool bSpark)
{
	EnsureEffectPool();
	if (EffectSlots.Num() != GetEffectCapacity()) { return; }
	int32 Index = NextEffectSlot;
	const int32 Capacity = GetEffectCapacity();
	for (int32 Offset = 0; Offset < Capacity; ++Offset)
	{
		const int32 Candidate = (NextEffectSlot + Offset) % Capacity;
		if (EffectSlots[Candidate].Remaining <= 0.0f) { Index = Candidate; break; }
	}
	FEffectSlot& Slot = EffectSlots[Index];
	if (Slot.Remaining <= 0.0f) { ++ActiveEffects; }
	Slot.Transform = LocalTransform;
	Slot.Remaining = Slot.Duration = FMath::Max(.01f, Duration);
	Slot.bSpark = bSpark;
	Effects->UpdateInstanceTransform(Index, LocalTransform, false, true, true);
	NextEffectSlot = (Index + 1) % Capacity;
}

void APaxCampaignVisualsActor::AddBeam(const FVector& FromWorld, const FVector& ToWorld)
{
	const FTransform Space = Effects->GetComponentTransform();
	const FVector From = Space.InverseTransformPosition(FromWorld);
	const FVector To = Space.InverseTransformPosition(ToWorld);
	const FVector Difference = To - From;
	if (Difference.IsNearlyZero()) { return; }
	AddEffect(FTransform(Difference.Rotation(), (From + To) * .5, FVector(Difference.Size() / 100.0, .055, .055)), .18f, false);
}

void APaxCampaignVisualsActor::AddSpark(const FVector& WorldPosition, bool bDestroyed)
{
	const FVector Local = Effects->GetComponentTransform().InverseTransformPosition(WorldPosition);
	AddEffect(FTransform(FRotator(20, 35, 15), Local, FVector(bDestroyed ? 3.4 : 1.2)), bDestroyed ? .45f : .24f, true);
}

void APaxCampaignVisualsActor::AdvanceEffects(float SimSeconds)
{
	if (SimSeconds <= 0.0f || ActiveEffects == 0) { return; }
	struct FArrivedImpact { FRecordedImpact Impact; FVector Position; };
	// Only the 48 kinetic, 24 plasma and 24 torpedo slots can carry an impact.
	TArray<FArrivedImpact,TInlineAllocator<96>> Arrivals;
	for (int32 Index = 0; Index < EffectSlots.Num(); ++Index)
	{
		FEffectSlot& Slot = EffectSlots[Index];
		if (Slot.Remaining <= 0.0f || Slot.LandingShipId > 0) { continue; }
		auto* Pool=EffectPool(Slot.Kind);
		// A slow render frame at high game speed can otherwise erase a new projectile
		// before the player sees its trajectory.
		const bool bWouldSkipFlight = Slot.bProjectile && Slot.Remaining==Slot.Duration && SimSeconds>=Slot.Duration;
		const float Step = bWouldSkipFlight ? Slot.Duration*.5f : SimSeconds;
		Slot.Remaining = FMath::Max(0.0f, Slot.Remaining - Step);
		FTransform Transform = Slot.Transform;
		if (Slot.Remaining == 0.0f)
		{
			Transform.SetScale3D(FVector::ZeroVector);
			--ActiveEffects;
			if (Pool && Slot.PendingImpact.HasFeedback())
			{
				Arrivals.Add({Slot.PendingImpact,Pool->GetComponentTransform().TransformPosition(Slot.To)});
				Slot.PendingImpact={};
			}
		}
		else
		{
			const float Alpha=1.f-Slot.Remaining/Slot.Duration;
			if(Slot.bProjectile)
			{Transform.SetLocation(FMath::Lerp(Slot.From,Slot.To,Alpha)+FVector(0,0,FMath::Sin(Alpha*UE_PI)*Slot.ArcHeight));}
			if(Slot.bRipple)
			{
				// World-centimetre shock front: the disc opens while it fades.
				const double Radius=FMath::Lerp(Slot.RippleStartCm,Slot.RippleEndCm,double(Alpha));
				const double Instances=Radius/100.;
				Transform.SetScale3D(FVector(Instances,Instances,.012));
			}
			else if(Slot.bSpark)
			{
				const float Expand=Slot.Kind==EEffectKind::Explosion?1.f+2.f*Alpha:1.f;
				Transform.SetScale3D(Slot.Transform.GetScale3D()*Expand*(Slot.Remaining/Slot.Duration));
			}
		}
		if(Pool){Pool->UpdateInstanceTransform(Slot.PoolInstance,Transform,false,false,true);}
	}
	for(UInstancedStaticMeshComponent* Pool:EffectPools){if(Pool&&Pool->GetInstanceCount()>0){Pool->MarkRenderStateDirty();}}
	for (const auto& Arrival:Arrivals) { PresentRecordedImpact(Arrival.Impact,Arrival.Position); }
}

void APaxCampaignVisualsActor::ObserveEffects()
{
	if(Campaign&&Campaign->GetCampaign()->GetState().Setup.CombatFeedbackVersion==1){ObserveFeedbackEffects();}
	else{ObserveLegacyEffects();}
}

void APaxCampaignVisualsActor::ObserveLegacyEffects()
{
	const FPaxCampaign* Domain = Campaign->GetCampaign();
	const FPaxCampaignState& State = Domain->GetState();
	if (bObserved && State.Tick == ObservedTick) { return; }
	if (bObserved && State.Tick < ObservedTick) { Observed.Reset(); ClearEffects(); bObserved = false; }
	for (const FPaxCampaignShip& Ship : State.Ships)
	{
		const FObservedShip* Previous = Observed.Find(Ship.Id);
		const TObjectPtr<UPaxShipVisualComponent>* Found = ShipVisuals.Find(Ship.Id);
		UPaxShipVisualComponent* Visual = Found != nullptr ? Found->Get() : nullptr;
		if (bObserved && Previous != nullptr && SelectedBattleId > 0 && SelectedParticipants.Contains(Ship.Id) && IsValid(Visual))
		{
			if (Ship.Hull < Previous->Hull || Ship.Shield < Previous->Shield) { AddSpark(Visual->GetComponentLocation(), Ship.Hull <= 0); }
			if (Ship.CooldownTicks > Previous->Cooldown)
			{
				const int32 TargetId = Ship.TargetShipId > 0 ? Ship.TargetShipId : Previous->TargetId;
				const FPaxCampaignShip* Target = Domain->FindShip(TargetId);
				const TObjectPtr<UPaxShipVisualComponent>* TargetVisual = ShipVisuals.Find(TargetId);
				const FPaxCampaignDesign* Design = Domain->FindDesign(Ship.DesignId, Ship.DesignRevision);
				if (Target != nullptr && TargetVisual != nullptr && IsValid(TargetVisual->Get()) && Design != nullptr)
				{
					bool bSensor = false;
					for (int32 Id : Design->ModuleIds) { bSensor |= Id == 8; }
					const int64 X = static_cast<int64>(Target->BattleX) - Ship.BattleX;
					const int64 Y = static_cast<int64>(Target->BattleY) - Ship.BattleY;
					for (int32 Slot = 0; Slot < static_cast<int32>(Design->ModuleIds.size()); ++Slot)
					{
						const FPaxCampaignModuleDefinition* Module = FPaxCampaignCatalog::Module(Design->ModuleIds[Slot]);
						if (Module == nullptr || Module->Kind != EPaxCampaignModuleKind::Weapon) { continue; }
						const int64 Range = Module->Range * (bSensor ? 125 : 100) / 100;
						FTransform Muzzle;
						if (X * X + Y * Y <= Range * Range && Visual->GetMuzzleTransform(Slot, Muzzle))
						{
							AddBeam(Muzzle.GetLocation(), TargetVisual->Get()->GetComponentLocation());
						}
					}
				}
			}
		}
		Observed.Add(Ship.Id, { Ship.Hull, Ship.Shield, Ship.CooldownTicks, Ship.BattleId, Ship.TargetShipId });
	}
	ObservedTick = State.Tick;
	bObserved = true;
}

void APaxCampaignVisualsActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!IsValid(Campaign)) { return; }
	ApplyCombatImpactPreferences();
	if (!Campaign->IsPaused()) { AdvanceCombatImpact(FMath::Max(0.f,DeltaSeconds)); }
	// This is a presentation hold, not a simulation pause. The campaign subsystem
	// keeps ticking; only effects, readouts, framing and debris stop advancing.
	if (BattleHitStopRemaining > 0.f)
	{
		if (!Campaign->IsPaused())
		{
			const float HoldStep=FMath::Min(FMath::Max(0.f,DeltaSeconds),BattleHitStopRemaining);
			BattleHitStopRemaining=FMath::Max(0.f,BattleHitStopRemaining-HoldStep);
			// Consume only the held part. If this tick carries the end of the hold,
			// let the remainder animate the readout/effect so a long test or a real
			// frame hitch cannot leave a number frozen forever.
			DeltaSeconds=FMath::Max(0.f,DeltaSeconds-HoldStep);
		}
		if (BattleHitStopRemaining > 0.f)
		{
			if (SelectedBattleId > 0) { UpdateBattleCamera(); }
			return;
		}
	}
	if (SelectedBattleId > 0) { EnsureDamageDirectionWidget(); }
	if (BattleImpactPunch > 0.f || !FMath::IsNearlyEqual(BattleCamera->FieldOfView, BattleFieldOfViewDegrees))
	{
		// Weapon impact breathes the lens and settles deterministically.
		BattleImpactPunch = FMath::Max(0.f, BattleImpactPunch
			- FMath::Max(0.f, DeltaSeconds) * BattlePunchDecayDegreesPerSecond);
		BattleCamera->SetFieldOfView(BattleFieldOfViewDegrees + BattleImpactPunch);
	}
	AdvanceBurstGrowth();
	AdvanceWorldRipples();
	AdvanceBarrierRings();
	// Zoom changes must not pop the burst footprint; the curve itself is bounded.
	const float TargetDistanceScale=float(DistanceScaleFor(BattleDistance));
	if (!FMath::IsNearlyEqual(BurstDistanceScale,TargetDistanceScale,.001f))
	{
		BurstDistanceScale=FMath::FInterpTo(BurstDistanceScale,TargetDistanceScale,
			FMath::Min(FMath::Max(0.f,DeltaSeconds),.1f),BurstDistanceSmoothingSpeed);
	}
	// Pause freezes presentation; readout age only advances in the unpaused
	// branch below, not behind a paused battle.
	if (Campaign->IsPaused())
	{
		if (IsValid(Map) && Map->GetProjectionRevision() != LastMapProjectionRevision) { RefreshState(); }
	}
	else
	{
		PresentationDelta=FMath::Max(0.0f,DeltaSeconds)*static_cast<float>(Campaign->GetSpeedFactor());
		// Readout copy runs on real presentation time, so a 3x battle does not
		// erase a number before it can be read. Pause freezes it by construction.
		AdvanceCombatReadouts(FMath::Max(0.f,DeltaSeconds));
		AdvanceDamageDirectionMarkers(FMath::Max(0.f,DeltaSeconds));
		RefreshState();
		// Camera travel uses real presented seconds and therefore freezes with
		// the rest of the presentation while the user pauses. It is not a sim
		// clock, so speed changes do not make the eased framing snap.
		AdvanceBattleCameraTravel(FMath::Max(0.f,DeltaSeconds));
		AdvanceEffects(PresentationDelta);
		LayoutLargeBattleReadouts();
		RigidDebris.Advance(PresentationDelta);
		PresentationDelta=0.f;
	}
}

void APaxCampaignVisualsActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (DamageDirectionWidget) { DamageDirectionWidget->RemoveFromParent(); DamageDirectionWidget = nullptr; }
	if (IsValid(Campaign))
	{
		Campaign->OnCampaignChanged.RemoveAll(this);
		Campaign->OnCampaignReplaced.RemoveAll(this);
		Campaign->OnClockChanged.RemoveAll(this);
	}
	ClearVisuals();
	ClearEffects();
	Campaign = nullptr;
	Map = nullptr;
	Super::EndPlay(EndPlayReason);
}


namespace PaxBattleScreenLayout
{
void Separate(TArray<FShipBounds> Ships, TMap<int32, double>& OutOffsets)
{
    OutOffsets.Reset();
    Ships.RemoveAll([](const FShipBounds& S)
    {
        return S.ShipId <= 0 || !S.Bounds.bIsValid
            || !FMath::IsFinite(S.Bounds.Min.X) || !FMath::IsFinite(S.Bounds.Min.Y)
            || !FMath::IsFinite(S.Bounds.Max.X) || !FMath::IsFinite(S.Bounds.Max.Y);
    });
    Ships.Sort([](const FShipBounds& A, const FShipBounds& B)
    {
        return A.Bounds.Min.X == B.Bounds.Min.X ? A.ShipId < B.ShipId : A.Bounds.Min.X < B.Bounds.Min.X;
    });
    // A vertical grid tracks the rightmost placed hull. It is conservative:
    // any overlapping vertical intervals share at least one row. Unlike an
    // all-pairs pass, work grows with the visible footprint rather than fleet².
    constexpr double RowHeight = 32.;
    constexpr double Gap = 8.;
    constexpr int32 MaxRow = 4096;
    TMap<int32, double> Rightmost;
    double TotalOffset = 0.;
    for (const FShipBounds& Ship : Ships)
    {
        const int32 FirstRow = FMath::FloorToInt(FMath::Clamp(Ship.Bounds.Min.Y / RowHeight, double(-MaxRow), double(MaxRow)));
        const int32 LastRow = FMath::FloorToInt(FMath::Clamp(Ship.Bounds.Max.Y / RowHeight, double(-MaxRow), double(MaxRow)));
        double Offset = 0.;
        for (int32 Row = FirstRow; Row <= LastRow; ++Row)
        {
            if (const double* Edge = Rightmost.Find(Row)) { Offset = FMath::Max(Offset, *Edge + Gap - Ship.Bounds.Min.X); }
        }
        OutOffsets.Add(Ship.ShipId, Offset);
        TotalOffset += Offset;
        const double NewRight = Ship.Bounds.Max.X + Offset;
        for (int32 Row = FirstRow; Row <= LastRow; ++Row)
        {
            if (double* Edge = Rightmost.Find(Row)) { *Edge = FMath::Max(*Edge, NewRight); }
            else { Rightmost.Add(Row, NewRight); }
        }
    }
    // Translate the whole result equally, preserving every clearance while
    // keeping the centre of the composition close to the actual formation.
    const double MeanOffset = Ships.IsEmpty() ? 0. : TotalOffset / Ships.Num();
    for (auto& Pair : OutOffsets) { Pair.Value -= MeanOffset; }
}
}
