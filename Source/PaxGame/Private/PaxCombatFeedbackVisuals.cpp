#include "PaxCampaignVisualsActor.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "PaxCampaignSubsystem.h"
#include "PaxGalaxyMapActor.h"
#include "PaxGameAudioSubsystem.h"
#include "PaxMaterialLibrary.h"
#include "PaxShipVisualComponent.h"
#include "PaxSharedCombatPresentation.h"
#include "PaxUiTheme.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "PaxGameUserSettings.h"
#include "PaxGamepadSubsystem.h"
#include <algorithm>

DEFINE_LOG_CATEGORY_STATIC(LogPaxCombatFeedback, Log, All);

static bool PaxFeedbackReducedMotion()
{
    const UPaxGameUserSettings* Preferences=UPaxGameUserSettings::GetPaxSettings();
    return Preferences!=nullptr && Preferences->GetReducedMenuMotion();
}

namespace
{
const TCHAR* CampaignExplosionPath=TEXT("/Game/Pax/VFX/NS_Campaign_Explosion.NS_Campaign_Explosion");
const TCHAR* CampaignImpactPath=TEXT("/Game/Pax/VFX/NS_Campaign_Impact.NS_Campaign_Impact");
const TCHAR* CampaignShieldImpactPath=
    TEXT("/Game/Pax/VFX/NS_Campaign_ShieldImpact.NS_Campaign_ShieldImpact");
// Index order matches APaxCampaignVisualsActor::ExplosionVariantCount.
const TCHAR* CampaignFamilyExplosionPaths[]={
    TEXT("/Game/Pax/VFX/NS_Campaign_Explosion_Kinetic.NS_Campaign_Explosion_Kinetic"),
    TEXT("/Game/Pax/VFX/NS_Campaign_Explosion_Energy.NS_Campaign_Explosion_Energy"),
    TEXT("/Game/Pax/VFX/NS_Campaign_Explosion_Plasma.NS_Campaign_Explosion_Plasma"),
    TEXT("/Game/Pax/VFX/NS_Campaign_Explosion_Torpedo.NS_Campaign_Explosion_Torpedo")};
static_assert(UE_ARRAY_COUNT(CampaignFamilyExplosionPaths)<=APaxCampaignVisualsActor::ExplosionVariantCount,
    "Family kill palette table exceeds the actor's variant slots");

// Near tier of the same palettes. The bloom is authored in world centimetres, so the
// near framing needs its own smaller authored size instead of a spawn scale that the
// system ignores.
const TCHAR* CampaignFamilyNearExplosionPaths[]={
    TEXT("/Game/Pax/VFX/NS_Campaign_Explosion_Kinetic_Near.NS_Campaign_Explosion_Kinetic_Near"),
    TEXT("/Game/Pax/VFX/NS_Campaign_Explosion_Energy_Near.NS_Campaign_Explosion_Energy_Near"),
    TEXT("/Game/Pax/VFX/NS_Campaign_Explosion_Plasma_Near.NS_Campaign_Explosion_Plasma_Near"),
    TEXT("/Game/Pax/VFX/NS_Campaign_Explosion_Torpedo_Near.NS_Campaign_Explosion_Torpedo_Near")};
static_assert(UE_ARRAY_COUNT(CampaignFamilyNearExplosionPaths)<=APaxCampaignVisualsActor::ExplosionVariantCount,
    "Near family table exceeds the actor's variant slots");

// The Niagara bursts are authored against this reference hull radius, so one
// authored size set survives every hull without a per-hull asset.
constexpr double ReferenceBurstRadiusCm=90.;
constexpr double MinBurstScale=.6;
constexpr double MaxBurstScale=4.;
constexpr double ImpactBurstRadiusFactor=.55;
constexpr double MaxImpactBurstScale=80./ReferenceBurstRadiusCm;

// Bounded impact assembly: everything stays on the shared instance budget.
constexpr double MinImpactRadiusCm=28.;
constexpr double MaxImpactRadiusCm=360.;
constexpr double BlastRadiusCmPerUnit=65.;   // the blast body reads wider than one unit cube
constexpr double InstanceCubeCm=100.;        // instanced combat meshes are 100 cm at scale 1
constexpr int32 ExplosionDebrisStreaks=8;
constexpr float CoreFlashSeconds=.14f;
constexpr float BlastSeconds=.60f;
constexpr float InnerShockwaveSeconds=.30f;
constexpr float OuterShockwaveSeconds=.52f;
constexpr float DebrisSeconds=.40f;
constexpr float DebrisSecondsPerVariant=.05f;
constexpr float HitCoreSeconds=.12f;
constexpr float HitShockwaveSeconds=.25f;
constexpr float HitPieceSeconds=.27f;
constexpr float ShieldPieceSeconds=.32f;
constexpr float KillPunchDegrees=2.2f;
constexpr float HitPunchDegrees=.5f;
constexpr float CriticalHitPunchDegrees=.35f;

// The kill word gets its own screen-space lane above the wreck. A share of the
// framing keeps the gap proportional at every zoom, and using the camera's up
// axis (not world Z) keeps the two lines separated at any orbit pitch.
constexpr double KillReadoutLaneShare=.12;

double CmToInstances(double Cm) { return Cm/InstanceCubeCm; }

double BurstScale(double Radius)
{
    return FMath::Clamp(Radius/ReferenceBurstRadiusCm,MinBurstScale,MaxBurstScale);
}

double ImpactBurstScale(double Radius)
{
    return FMath::Clamp(Radius*ImpactBurstRadiusFactor/ReferenceBurstRadiusCm,
        MinBurstScale,MaxImpactBurstScale);
}
}

void APaxCampaignVisualsActor::EnsureCampaignEffects()
{
    if(!ExplosionEffect){ExplosionEffect=LoadObject<UNiagaraSystem>(nullptr,CampaignExplosionPath);}
    if(!ImpactEffect){ImpactEffect=LoadObject<UNiagaraSystem>(nullptr,CampaignImpactPath);}
    if(!ShieldImpactEffect){ShieldImpactEffect=LoadObject<UNiagaraSystem>(nullptr,CampaignShieldImpactPath);}
    if(FamilyExplosionEffects.Num()<ExplosionVariantCount){FamilyExplosionEffects.SetNum(ExplosionVariantCount);}
    for(int32 Index=0;Index<ExplosionVariantCount;++Index)
    {
        if(!FamilyExplosionEffects[Index])
        {
            FamilyExplosionEffects[Index]=LoadObject<UNiagaraSystem>(nullptr,CampaignFamilyExplosionPaths[Index]);
        }
    }
    if(FamilyNearExplosionEffects.Num()<ExplosionVariantCount){FamilyNearExplosionEffects.SetNum(ExplosionVariantCount);}
    for(int32 Index=0;Index<ExplosionVariantCount;++Index)
    {
        if(!FamilyNearExplosionEffects[Index])
        {
            FamilyNearExplosionEffects[Index]=LoadObject<UNiagaraSystem>(nullptr,CampaignFamilyNearExplosionPaths[Index]);
        }
    }
}

void APaxCampaignVisualsActor::SpawnCampaignBurst(TObjectPtr<UNiagaraSystem>& Slot,const TCHAR* Path,
    const FVector& Position,double Scale,double OccluderRadius,int32 HitTargetShipId)
{
    EnsureCampaignEffects();
    UNiagaraSystem* Effect=Slot?Slot.Get():LoadObject<UNiagaraSystem>(nullptr,Path);
    if(!Effect){return;}
    // Keep the authored screen footprint across the battle zoom band.
    Scale=FMath::Clamp(Scale*double(BurstDistanceScale),.01,4.);
    // A burst behind a hull or a planet would be wasted geometry. Sliding it along
    // the view ray to just in front of the blocker keeps its screen position while
    // counter-scaling the world size, so the detonation is always readable.
    FVector SpawnPosition=Position;
    UCameraComponent* Camera=BattleCamera.Get();
    if(IsValid(Camera)&&GetWorld())
    {
        const FVector Eye=Camera->GetComponentLocation();
        const FVector Delta=Position-Eye;
        const double Distance=Delta.Size();
        FHitResult Hit;
        FCollisionQueryParams Params(SCENE_QUERY_STAT(CampaignBurstVisibility),false,this);
        if(Distance>1.&&GetWorld()->LineTraceSingleByChannel(Hit,Eye,Position,ECC_Visibility,Params)
            &&Hit.Distance>1.&&Hit.Distance<Distance-.5)
        {
            const double VisibleDistance=Hit.Distance-1.;
            SpawnPosition=Eye+Delta.GetSafeNormal()*VisibleDistance;
            Scale=FMath::Clamp(Scale*VisibleDistance/Distance,.005,4.);
        }
        // Campaign hulls and planets render without collision, so a trace cannot
        // see them. Pulling the burst half its own radius toward the camera moves
        // it onto the near side of the ship that just died; the counter-scale keeps
        // its screen footprint exactly as authored.
        const double BurstRadius=double(Effect->GetFixedBounds().GetExtent().GetMax())*Scale;
        // The hull is opaque and has no collision, so the detonation is moved out of
        // it along the eye ray: past the ship's own radius, never past the lens.
        const double Push=OccluderRadius>1.
            ?FMath::Min(OccluderRadius*1.2,Distance*.65)
            :FMath::Min(BurstRadius*.5,Distance*.4);
        if(Push>1.)
        {
            // The burst stays on the detonation. The measured anchor of every capture
            // is the component world location, so a burst pushed toward the lens sits on
            // the hull instead of the kill and the whole series is measured against the
            // wrong centre. The push now only shrinks the burst so it does not poke
            // through the geometry; the position is never moved.
            const double NewDistance=FMath::Max(Distance-Push,1.);
            Scale=FMath::Clamp(Scale*NewDistance/Distance,.005,4.);
        }
    }
    // Pre-cull would reject a freshly spawned system whose render state is not
    // ready yet; the bounded instance budgets already cap the cost.
    if(UNiagaraComponent* Spawned=UNiagaraFunctionLibrary::SpawnSystemAtLocation(this,Effect,SpawnPosition,
        FRotator::ZeroRotator,FVector(Scale),true,false,ENCPoolMethod::AutoRelease,false))
    {
        // A ripple must expand to read as a shockwave; the kill bloom only breathes.
        FBurstGrowth Entry;
        Entry.Component=Spawned;
        Entry.BaseScale=Spawned->GetComponentScale();
        // Ripples expand; the kill bloom must not creep over the near framing.
        const FString BurstPath(Path);
        const bool bShieldRipple=BurstPath.Contains(TEXT("ShieldImpact"));
        // The shield flare opens gently: a fast expansion made the hit read as a
        // swelling blue ball instead of a crisp deflector pulse.
        Entry.Growth=bShieldRipple?.50f:(BurstPath.Contains(TEXT("Impact"))?.3f:0.f);
        // The shield ring lives longer than the hull burst, so its expansion may too.
        Entry.Duration=bShieldRipple?1.1f:.8f;
        Entry.SpawnSeconds=FPlatformTime::Seconds();
        Entry.HitTargetShipId=HitTargetShipId;
        BurstGrowth.Add(Entry);
        Spawned->OnSystemFinished.AddUniqueDynamic(this,&ThisClass::OnCampaignBurstFinished);
        Spawned->Activate(true);
    }
}

void APaxCampaignVisualsActor::OnCampaignBurstFinished(UNiagaraComponent* Component)
{
    Component->OnSystemFinished.RemoveDynamic(this,&ThisClass::OnCampaignBurstFinished);
    // AutoRelease can give the same component to a new burst immediately after completion.
    BurstGrowth.RemoveAllSwap([Component](const FBurstGrowth& Entry)
    {
        return Entry.Component.Get()==Component;
    },EAllowShrinking::No);
}

void APaxCampaignVisualsActor::RetireCampaignHitBursts(int32 TargetShipId)
{
    for(int32 Index=BurstGrowth.Num()-1;Index>=0;--Index)
    {
        const FBurstGrowth& Entry=BurstGrowth[Index];
        if(Entry.HitTargetShipId<=0||(TargetShipId>0&&Entry.HitTargetShipId!=TargetShipId)){continue;}
        UNiagaraComponent* Component=Entry.Component.Get();
        // A deactivation may complete synchronously. Untrack it before invoking Niagara.
        BurstGrowth.RemoveAtSwap(Index,1,EAllowShrinking::No);
        if(Component)
        {
            Component->OnSystemFinished.RemoveDynamic(this,&ThisClass::OnCampaignBurstFinished);
            Component->SetVisibility(false);
            Component->Deactivate();
        }
    }
}

UInstancedStaticMeshComponent* APaxCampaignVisualsActor::EffectPool(EEffectKind Kind) const
{
    const int32 Index=static_cast<int32>(Kind);
    return EffectPools.IsValidIndex(Index)?EffectPools[Index].Get():nullptr;
}

int32 APaxCampaignVisualsActor::GetActiveImpactCount() const
{
    int32 Count=0;
    for(const FEffectSlot& Slot:EffectSlots)
    {
        if(Slot.Remaining<=0.f){continue;}
        if(Slot.Kind==EEffectKind::Hull||Slot.Kind==EEffectKind::Shield||Slot.Kind==EEffectKind::Explosion){++Count;}
    }
    return Count;
}

void APaxCampaignVisualsActor::EnsureFeedbackEffectPool()
{
    if(bRichEffectPool&&EffectSlots.Num()==GetEffectCapacity()){return;}
    if(EffectPools.Num()!=static_cast<int32>(EEffectKind::Count)){return;}
    // Partition one fixed budget. All eight components together store 200
    // instances on Windows and half of that on Android, rather than allocating
    // another full pool for each weapon.
    int32 Counts[]={48,40,24,24,24,20,12,8};
    static_assert(48+40+24+24+24+20+12+8==EffectCapacity);
    const int32 Capacity=GetEffectCapacity();
    if(Capacity!=EffectCapacity){for(int32& Count:Counts){Count/=2;}}
    int32 CountSum=0;for(const int32 Count:Counts){CountSum+=Count;}
    check(CountSum==Capacity);
    for(UInstancedStaticMeshComponent* Pool:EffectPools){if(Pool){Pool->ClearInstances();}}
    EffectSlots.SetNum(Capacity);
    int32 Global=0;
    for(int32 Kind=0;Kind<static_cast<int32>(UE_ARRAY_COUNT(Counts));++Kind)
    {
        UInstancedStaticMeshComponent* Pool=EffectPools[Kind];
        if(!Pool){continue;}
        const auto Style=FPaxSharedCombatPresentation::Style(static_cast<EPaxSharedCombatKind>(Kind));
        if(UMaterialInstanceDynamic* Material=UPaxMaterialLibrary::CreateStarInstance(this,Style.Color,Style.Intensity))
        {Pool->SetMaterial(0,Material);}
        for(int32 Index=0;Index<Counts[Kind];++Index,++Global)
        {
            FEffectSlot& Slot=EffectSlots[Global];Slot=FEffectSlot();
            Slot.Kind=static_cast<EEffectKind>(Kind);Slot.PoolInstance=Index;
            Pool->AddInstance(FTransform(FRotator::ZeroRotator,FVector::ZeroVector,FVector::ZeroVector));
        }
    }
    bRichEffectPool=true;ActiveEffects=0;NextEffectSlot=0;
}

void APaxCampaignVisualsActor::PrimeShotCursor()
{
    LastShotSequence=0;LastVisualEventSequence=0;PresentedDeaths.Reset();
    Observed.Reset();bObserved=false;ObservedTick=0;
    if(!IsValid(Campaign)){return;}
    const FPaxCampaign& Domain=*Campaign->GetCampaign();
    LastShotSequence=Domain.GetLastCombatShotSequence();
    LastVisualEventSequence=Domain.GetState().NextEventSequence;
    for(const auto& Ship:Domain.GetState().Ships){if(Ship.Hull<=0){PresentedDeaths.Add(Ship.Id);}}
}

FVector APaxCampaignVisualsActor::ShotWorldPosition(int32 BattleId,int32 X,int32 Y) const
{
    const auto* Battle=Campaign?Campaign->GetCampaign()->FindBattle(BattleId):nullptr;
    return (Battle?SystemPosition(Battle->SystemId):FVector::ZeroVector)+FVector(X,Y,2000.);
}

APaxCampaignVisualsActor::FEffectSlot* APaxCampaignVisualsActor::AddFeedbackEffect(EEffectKind Kind,const FVector& FromWorld,
    const FVector& ToWorld,const FVector& Scale,float Duration,bool bProjectile,bool bSpark,float ArcHeight,int32 LandingShipId)
{
    EnsureFeedbackEffectPool();
    UInstancedStaticMeshComponent* Pool=EffectPool(Kind);
    if(!bRichEffectPool||!Pool||!Pool->GetStaticMesh())
    {
        UE_LOG(LogPaxCombatFeedback,Warning,TEXT("PAXHIT reject kind=%d rich=%d pool=%d mesh=%d"),
            int32(Kind),bRichEffectPool?1:0,Pool?1:0,(Pool&&Pool->GetStaticMesh())?1:0);
        return nullptr;
    }
    int32 Chosen=INDEX_NONE;float LeastRemaining=TNumericLimits<float>::Max();
    for(int32 Index=0;Index<EffectSlots.Num();++Index)
    {
        const auto& Slot=EffectSlots[Index];if(Slot.Kind!=Kind){continue;}
        if(Slot.Remaining<=0.f){Chosen=Index;break;}
        if(Slot.PendingImpact.HasFeedback() || Slot.LandingShipId>0){continue;}
        if(Slot.Remaining<LeastRemaining){LeastRemaining=Slot.Remaining;Chosen=Index;}
    }
    if(Chosen==INDEX_NONE)
    {
        UE_LOG(LogPaxCombatFeedback,Verbose,TEXT("PAXHIT nopoolslot kind=%d"),int32(Kind));
        return nullptr;
    }
    FEffectSlot& Slot=EffectSlots[Chosen];
    UE_LOG(LogPaxCombatFeedback,VeryVerbose,TEXT("PAXHIT add kind=%d slot=%d scale=%s dur=%.3f"),
        int32(Kind),Chosen,*Scale.ToString(),Duration);
    if(Slot.Remaining<=0.f){++ActiveEffects;}
    const FTransform Space=Pool->GetComponentTransform();
    Slot.From=Space.InverseTransformPosition(FromWorld);Slot.To=Space.InverseTransformPosition(ToWorld);
    const FVector Direction=Slot.To-Slot.From;
    Slot.Transform=FTransform(Direction.IsNearlyZero()?FRotator::ZeroRotator:Direction.Rotation(),
        bProjectile?Slot.From:(Slot.From+Slot.To)*.5,Scale);
    Slot.Remaining=Slot.Duration=FMath::Max(.01f,Duration);
    Slot.bProjectile=bProjectile;Slot.bSpark=bSpark;Slot.ArcHeight=ArcHeight;Slot.LandingShipId=LandingShipId;
    Slot.PendingImpact={};
    Pool->UpdateInstanceTransform(Slot.PoolInstance,Slot.Transform,false,true,true);
    return &Slot;
}

// The front sits at UV radius .40, leaving its soft tail inside the quad.
// On the 100 cm plane, scale radius/50 therefore needs .50/.40 compensation.
static constexpr double PaxRingQuadCompensation=1.25;
// Ring start and end as fractions of the camera framing half-height, mirrored by
// the analysis prognosis so the measurement band is derived, not tuned.
// Shares of the frame half-height. At range the front opens from a third to just
// under half; in the close-up the hull itself covers about 0,42, so the front has
// to start outside it (0,62) and open further, otherwise it is hidden by the ship.
// The front opens over a wide share of the framing so its per-frame growth stays
// well above the measurement jitter of a thin ring (a 0,34-0,45 sweep grew only
// ~5 px per frame and occasionally dipped by the same amount).
static constexpr double PaxRippleStartShare=.30;
static constexpr double PaxRippleEndShare=.50;
// Close-up band, mirrored by the analysis prognosis (0,62 -> 0,74): the front has
// to stay inside the fixed 0,95 * 340 px search cap for its whole life, so it runs
// from 0,62 (279 px on a 900 px frame) to 0,71 (320 px). The camera framing of the
// near capture is set so the hull silhouette stays below the band's inner edge.
// Close-up band, mirrored by the analysis prognosis (0,62 -> 0,74): the front has
// to stay inside the fixed search cap for its whole life, so it runs from 0,62 to
// 0,71 of the frame half-height. The camera stand-off of the near capture keeps
// the hull silhouette below the band's inner edge.
// Measured in the close-up capture: the drawn front lands 1,77x its nominal share
// on screen (ISM quad size vs. the 100 cm authoring assumption), so 0,62 put it at
// 502 px, far outside the fixed band (inner 223, cap 306) - the metric then only saw
// the empty tail of the profile. 0,30 -> 0,37 lands the front at 239 -> 295 px.
static constexpr double PaxRippleNearStartShare=.30;
static constexpr double PaxRippleNearEndShare=.37;
static constexpr double PaxRippleNearDistance=6000.;
// Barrier front as a share of the hull pressure ring, drawn just outside it.
static constexpr double PaxBarrierStartShare=1.28;
static constexpr double PaxBarrierEndShare=1.52;
// Share of the hull half-extent kept between the near shock front and the hull.
static constexpr double PaxRippleNearHullClearance=1.15;
// Only kills within this share of the framing from the camera focus draw a front.
static constexpr double PaxRippleFocusReachShare=.35;
// A front is never drawn closer than this share of the battle distance: anything
// nearer is behind the lens and invisible, so the anchor slides out along the ray.
// Exactly the battle distance: at that depth the front's screen share equals its
// authored share of the framing, so the front sits at the focus plane in front of
// the hull and the prognosed band matches what is drawn.
static constexpr double PaxRippleMinViewDepthShare=1.;

void APaxCampaignVisualsActor::EnsureRippleDiscs()
{
    if(bRipplesReady){return;}
    bRipplesReady=true;
    if(!RippleDiscs)
    {
        RippleDiscs=NewObject<UInstancedStaticMeshComponent>(this,TEXT("RippleDiscs"));
        RippleDiscs->SetupAttachment(VisualRoot);
        // Mesh and material must exist before the component registers: a render
        // state created without a mesh never draws, however the instances are moved.
        if(UStaticMesh* Plane=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Plane.Plane")))
        {
            RippleDiscs->SetStaticMesh(Plane);
        }
        // The ring sprite material is additive and radially masked, so the disc
        // reads as a shock front instead of a filled quad.
        // A double-sided unlit additive ring with a transparent sprite margin.
        if(UMaterialInterface* Ring=LoadObject<UMaterialInterface>(nullptr,
            TEXT("/Game/Pax/VFX/M_PaxRippleRing.M_PaxRippleRing")))
        {
            // The material multiplies its Color parameter with the instance colour
            // (PerInstanceCustomData). A neutral component tint lets each front carry
            // the hull identity of the ship it belongs to in one draw call.
            if(UMaterialInstanceDynamic* RingInstance=UMaterialInstanceDynamic::Create(Ring,this))
            {
                RingInstance->SetVectorParameterValue(TEXT("Color"),FLinearColor::White);
                RippleDiscs->SetMaterial(0,RingInstance);
            }
            else { RippleDiscs->SetMaterial(0,Ring); }
        }
        // Must be set before the first instance is added; instances are added below.
        RippleDiscs->SetNumCustomDataFloats(4);
        RippleDiscs->SetMobility(EComponentMobility::Movable);
        RippleDiscs->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        RippleDiscs->SetGenerateOverlapEvents(false);
        RippleDiscs->SetCastShadow(false);
        RippleDiscs->SetCanEverAffectNavigation(false);
        RippleDiscs->RegisterComponent();
    }
    if(Ripples.Num()==0)
    {
        RippleDiscs->AddInstance(FTransform(FRotator(-90.,0.,0.),FVector::ZeroVector,FVector::ZeroVector));
        Ripples.AddDefaulted_GetRef().Instance=0;
    }
}

void APaxCampaignVisualsActor::EnsureBarrierDiscs()
{
    if(BarrierDiscs){return;}
    BarrierDiscs=NewObject<UInstancedStaticMeshComponent>(this,TEXT("BarrierDiscs"));
    BarrierDiscs->SetupAttachment(VisualRoot);
    if(UStaticMesh* Plane=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Plane.Plane")))
    {
        BarrierDiscs->SetStaticMesh(Plane);
    }
    if(UMaterialInterface* Ring=LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Pax/VFX/M_PaxRippleRing.M_PaxRippleRing")))
    {
        BarrierMaterial=UMaterialInstanceDynamic::Create(Ring,this);
        if(BarrierMaterial)
        {
            BarrierMaterial->SetVectorParameterValue(TEXT("Color"),FLinearColor::White);
            BarrierDiscs->SetMaterial(0,BarrierMaterial);
        }
        else {BarrierDiscs->SetMaterial(0,Ring);}
    }
    BarrierDiscs->SetNumCustomDataFloats(4);
    BarrierDiscs->SetMobility(EComponentMobility::Movable);
    BarrierDiscs->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    BarrierDiscs->SetGenerateOverlapEvents(false);
    BarrierDiscs->SetCastShadow(false);
    BarrierDiscs->SetCanEverAffectNavigation(false);
    BarrierDiscs->RegisterComponent();
}

void APaxCampaignVisualsActor::SpawnBarrierRing(const FVector& Position,double StartCm,double EndCm,
    double Seconds,FLinearColor Tint)
{
    EnsureBarrierDiscs();
    if(!BarrierDiscs){return;}
    int32 Chosen=INDEX_NONE;
    for(int32 Index=0;Index<BarrierRipples.Num();++Index)
    {
        if(!BarrierRipples[Index].bActive){Chosen=Index;break;}
    }
    if(Chosen==INDEX_NONE)
    {
        const int32 Instance=BarrierDiscs->GetInstanceCount();
        BarrierDiscs->AddInstance(FTransform(FRotator(-90.,0.,0.),FVector::ZeroVector,FVector::ZeroVector));
        Chosen=BarrierRipples.AddDefaulted();
        BarrierRipples[Chosen].Instance=Instance;
    }
    FWorldRipple& Ripple=BarrierRipples[Chosen];
    Ripple.bActive=true;
    Ripple.SpawnSeconds=FPlatformTime::Seconds();
    Ripple.Duration=FMath::Max(.05,Seconds);
    Ripple.StartCm=StartCm;
    Ripple.EndCm=FMath::Max(EndCm,StartCm);
    Ripple.Remaining=1.f;
    Ripple.Location=BarrierDiscs->GetComponentTransform().InverseTransformPosition(Position);
    BarrierDiscs->SetCustomDataValue(Ripple.Instance,0,Tint.R,false);
    BarrierDiscs->SetCustomDataValue(Ripple.Instance,1,Tint.G,false);
    BarrierDiscs->SetCustomDataValue(Ripple.Instance,2,Tint.B,false);
    BarrierDiscs->SetCustomDataValue(Ripple.Instance,3,1.f,false);
    BarrierDiscs->UpdateInstanceTransform(Ripple.Instance,
        FTransform(FRotator(-90.,0.,0.),Ripple.Location,FVector(StartCm/50.*PaxRingQuadCompensation)),false,true,true);
}

void APaxCampaignVisualsActor::AdvanceBarrierRings()
{
    if(!BarrierDiscs||BarrierRipples.Num()==0){return;}
    const double Now=FPlatformTime::Seconds();
    bool bAny=false;
    for(FWorldRipple& Ripple:BarrierRipples)
    {
        if(!Ripple.bActive){continue;}
        const double Alpha=FMath::Clamp((Now-Ripple.SpawnSeconds)/Ripple.Duration,0.,1.);
        const double Radius=FMath::Lerp(Ripple.StartCm,Ripple.EndCm,Alpha);
        Ripple.Remaining=float(1.-Alpha);
        BarrierDiscs->SetCustomDataValue(Ripple.Instance,3,Ripple.Remaining*Ripple.Remaining,false);
        const FVector World=BarrierDiscs->GetComponentTransform().TransformPosition(Ripple.Location);
        FRotator FaceCamera=FRotator::ZeroRotator;
        if(IsValid(BattleCamera.Get()))
        {
            const FVector ToEye=(BattleCamera->GetComponentLocation()-World).GetSafeNormal();
            if(!ToEye.IsNearlyZero()){FaceCamera=FRotationMatrix::MakeFromZ(ToEye).Rotator();}
        }
        BarrierDiscs->UpdateInstanceTransform(Ripple.Instance,
            FTransform(FaceCamera,Ripple.Location,FVector(2.*Radius/100.*PaxRingQuadCompensation)),false,false,true);
        if(Alpha>=1.)
        {
            Ripple.bActive=false;
            BarrierDiscs->UpdateInstanceTransform(Ripple.Instance,
                FTransform(FaceCamera,Ripple.Location,FVector::ZeroVector),false,false,true);
        }
        bAny=true;
    }
    if(bAny){BarrierDiscs->MarkRenderStateDirty();}
}

void APaxCampaignVisualsActor::DiscardBarrierRings()
{
    for(FWorldRipple& Ripple:BarrierRipples)
    {
        if(!Ripple.bActive){continue;}
        Ripple.bActive=false;
        Ripple.Remaining=0.f;
        if(BarrierDiscs)
        {
            BarrierDiscs->SetCustomDataValue(Ripple.Instance,3,0.f,false);
            BarrierDiscs->UpdateInstanceTransform(Ripple.Instance,
                FTransform(FRotator::ZeroRotator,FVector::ZeroVector,FVector::ZeroVector),false,false,true);
        }
    }
    if(BarrierDiscs){BarrierDiscs->MarkRenderStateDirty();}
}

void APaxCampaignVisualsActor::SpawnWorldRipple(const FVector& Position,double StartCm,double EndCm,double Seconds,
    FLinearColor Tint,double DepthShare)
{
    EnsureRippleDiscs();
    if(!RippleDiscs||Ripples.Num()==0){return;}
    // Every detonation owns its instance for its whole lifetime: a slot is only
    // handed out once its own animation has finished, never stolen from a live
    // ripple, so a capture series cannot mix two blasts into one radius.
    int32 Chosen=INDEX_NONE;
    for(int32 Index=0;Index<Ripples.Num();++Index)
    {
        if(!Ripples[Index].bActive){Chosen=Index;break;}
    }
    if(Chosen==INDEX_NONE)
    {
        if(Ripples.Num()>=64){return;}
        const int32 Instance=RippleDiscs->GetInstanceCount();
        RippleDiscs->AddInstance(FTransform(FRotator(-90.,0.,0.),FVector::ZeroVector,FVector::ZeroVector));
        Chosen=Ripples.AddDefaulted();
        Ripples[Chosen].Instance=Instance;
    }
    FWorldRipple& Ripple=Ripples[Chosen];
    Ripple.bActive=true;
    Ripple.SpawnSeconds=FPlatformTime::Seconds();
    Ripple.Duration=FMath::Max(.05,Seconds);
    Ripple.StartCm=StartCm;
    Ripple.EndCm=FMath::Max(EndCm,StartCm);
    Ripple.DepthShare=FMath::Clamp(DepthShare,.05,4.);
    Ripple.Remaining=1.f;
    Ripple.Location=RippleDiscs->GetComponentTransform().InverseTransformPosition(Position);
    // The front wears the receiver's shield colour, written into the instance so a
    // second front for another empire can keep its own hue in the same component.
    RippleDiscs->SetCustomDataValue(Ripple.Instance,0,Tint.R,false);
    RippleDiscs->SetCustomDataValue(Ripple.Instance,1,Tint.G,false);
    RippleDiscs->SetCustomDataValue(Ripple.Instance,2,Tint.B,false);
    RippleDiscs->SetCustomDataValue(Ripple.Instance,3,1.f,false);
    RippleDiscs->UpdateInstanceTransform(Ripple.Instance,
        FTransform(FRotator(-90.,0.,0.),Ripple.Location,FVector(StartCm/50.*PaxRingQuadCompensation)),false,true,true);
}

FLinearColor APaxCampaignVisualsActor::ShieldTintForShip(int32 ShipId) const
{
    if(ShipId>0&&Campaign)
    {
        for(const auto& Ship:Campaign->GetCampaign()->GetState().Ships)
        {
            if(Ship.Id==ShipId)
            {
                return FPaxSharedCombatPresentation::ShieldRippleTint(Ship.OwnerEmpireId);
            }
        }
    }
    return FPaxSharedCombatPresentation::ShieldRippleTint(0);
}

void APaxCampaignVisualsActor::AdvanceWorldRipples()
{
    if(!RippleDiscs||Ripples.Num()==0){return;}
    const double Now=FPlatformTime::Seconds();
    bool bAny=false;
    for(FWorldRipple& Ripple:Ripples)
    {
        if(!Ripple.bActive){continue;}
        const double Alpha=FMath::Clamp((Now-Ripple.SpawnSeconds)/Ripple.Duration,0.,1.);
        // Re-derive the far end from the live framing: a kill that fires before the
        // battle distance is settled must still open to the current zoom.
        const double TanHalf=IsValid(BattleCamera.Get())
            ?FMath::Tan(FMath::DegreesToRadians(double(BattleCamera->FieldOfView)*.5)):0.4663077;
        const double FramingNow=double(BattleDistance)*TanHalf;
        const bool bCloseUp=double(BattleDistance)<PaxRippleNearDistance;
        const double End=FMath::Max(Ripple.EndCm,
            FramingNow*Ripple.DepthShare*(bCloseUp?PaxRippleNearEndShare:PaxRippleEndShare));
        const double Radius=FMath::Lerp(Ripple.StartCm,End,Alpha);
        Ripple.Remaining=float(1.-Alpha);
        RippleDiscs->SetCustomDataValue(Ripple.Instance,3,Ripple.Remaining*Ripple.Remaining,false);

        // The quad is turned to face the camera every frame. A horizontal plane is
        // seen edge-on at close zoom and reads as a flat ellipse half hidden behind
        // the hull; facing the lens keeps the front a closed circle around the kill
        // at every distance and keeps its centre on the anchor.
        FRotator FaceCamera(FRotator::ZeroRotator);
        if(IsValid(BattleCamera.Get()))
        {
            const FVector WorldLocation=RippleDiscs->GetComponentTransform().TransformPosition(Ripple.Location);
            const FVector ToEye=(BattleCamera->GetComponentLocation()-WorldLocation).GetSafeNormal();
            if(!ToEye.IsNearlyZero())
            {
                // The plane's normal is +Z; aim that normal at the lens.
                FaceCamera=FRotationMatrix::MakeFromZ(ToEye).Rotator();
            }
        }
        // Keep the visible radius unchanged after moving the profile inward.
        RippleDiscs->UpdateInstanceTransform(Ripple.Instance,
            FTransform(FaceCamera,Ripple.Location,FVector(2.*Radius/100.*PaxRingQuadCompensation)),false,false,true);
        if(Alpha>=1.)
        {
            Ripple.bActive=false;
            RippleDiscs->UpdateInstanceTransform(Ripple.Instance,
                FTransform(FaceCamera,Ripple.Location,FVector::ZeroVector),false,false,true);
        }
        bAny=true;
    }
    if(bAny){RippleDiscs->MarkRenderStateDirty();}
}

void APaxCampaignVisualsActor::DiscardWorldRipples()
{
    // A new focus, a new zoom or a new capture must not inherit fronts that were
    // spawned while the lens pointed somewhere else: they would travel through the
    // new frame as a second, off-anchor arc for the rest of their lifetime.
    for(FWorldRipple& Ripple:Ripples)
    {
        if(!Ripple.bActive){continue;}
        Ripple.bActive=false;
        Ripple.Remaining=0.f;
        if(RippleDiscs)
        {
            RippleDiscs->SetCustomDataValue(Ripple.Instance,3,0.f,false);
            RippleDiscs->UpdateInstanceTransform(Ripple.Instance,
                FTransform(FRotator(-90.,0.,0.),Ripple.Location,FVector::ZeroVector),false,false,true);
        }
    }
    // The pool-borne shock discs of the same blast are cleared the same way.
    for(FEffectSlot& Slot:EffectSlots)
    {
        if(Slot.bRipple&&Slot.Remaining>0.f)
        {
            Slot.Remaining=0.f;
            ActiveEffects=FMath::Max(0,ActiveEffects-1);
        }
    }
    if(RippleDiscs){RippleDiscs->MarkRenderStateDirty();}
}

void APaxCampaignVisualsActor::AdvanceBurstGrowth()
{
    // Wall clock: a paused capture frame still has to show the ripple opening, so
    // engine delta time (which is zero between frames) cannot drive the growth.
    const double Now=FPlatformTime::Seconds();
    // Growing must never let a ripple swallow the frame; the framing cap keeps the
    // on-screen envelope readable at every zoom.
    double MaxScale=TNumericLimits<double>::Max();
    if(IsValid(BattleCamera.Get()))
    {
        const double TanHalf=FMath::Tan(FMath::DegreesToRadians(double(BattleCamera->FieldOfView)*.5));
        MaxScale=double(FMath::Max(BattleDistance,1.f))*TanHalf*MaxImpactScreenHalfHeight/2600.;
    }
    for(int32 Index=BurstGrowth.Num()-1;Index>=0;--Index)
    {
        FBurstGrowth& Entry=BurstGrowth[Index];
        UNiagaraComponent* Component=Entry.Component.Get();
        if(!Component)
        {
            BurstGrowth.RemoveAtSwap(Index);
            continue;
        }
        if(Entry.bGrowthComplete){continue;}
        const double Alpha=FMath::Clamp((Now-Entry.SpawnSeconds)/double(Entry.Duration),0.,1.);
        FVector Scale=Entry.BaseScale*(1.+double(Entry.Growth)*Alpha);
        const double Largest=FMath::Max3(Scale.X,Scale.Y,Scale.Z);
        if(Largest>MaxScale&&Largest>0.){Scale*=MaxScale/Largest;}
        Component->SetWorldScale3D(Scale);
        if(Alpha<1.){continue;}
        if(Entry.HitTargetShipId>0)
        {
            // A hit stays owned by its target until the particles have finished.
            Entry.bGrowthComplete=true;
        }
        else
        {
            Component->OnSystemFinished.RemoveDynamic(this,&ThisClass::OnCampaignBurstFinished);
            BurstGrowth.RemoveAtSwap(Index);
        }
    }
}

void APaxCampaignVisualsActor::AddBattlePunch(float Degrees)
{
    BattleImpactPunch=FMath::Clamp(BattleImpactPunch+Degrees,0.f,MaxBattlePunchDegrees);
}

void APaxCampaignVisualsActor::ResetCombatImpactMotion()
{
    BattleShakeRemaining=BattleShakeDuration=0.f;
    BattleShakeAmplitudeCm=BattleShakeAngleDegrees=BattleShakePhase=0.f;
    BattleShakeOffset=FVector::ZeroVector;
    BattleShakeRotation=FRotator::ZeroRotator;
    BattleHitStopRemaining=0.f;
}

void APaxCampaignVisualsActor::ApplyCombatImpactPreferences()
{
    const UPaxGameUserSettings* Preferences=UPaxGameUserSettings::GetPaxSettings();
    const bool bEnabled=(Preferences==nullptr||Preferences->GetCombatImpactEnabled())&&!PaxFeedbackReducedMotion();
    const bool bShake=bEnabled&&(Preferences==nullptr||Preferences->GetCombatShakeEnabled());
    const bool bHitStop=bEnabled&&(Preferences==nullptr||Preferences->GetCombatHitstopEnabled());
    if (!bShake)
    {
        BattleShakeRemaining=BattleShakeDuration=0.f;
        BattleShakeAmplitudeCm=BattleShakeAngleDegrees=BattleShakePhase=0.f;
        BattleShakeOffset=FVector::ZeroVector;
        BattleShakeRotation=FRotator::ZeroRotator;
    }
    if (!bHitStop) { BattleHitStopRemaining=0.f; }
}

void APaxCampaignVisualsActor::TriggerCombatImpact(const int32 TotalDamage,const bool bCritical,
    const bool bPlayHaptic)
{
    bLastImpactHeavy=bCritical||TotalDamage>=30;
    if (!bLastImpactHeavy) { return; }
    const UPaxGameUserSettings* Preferences=UPaxGameUserSettings::GetPaxSettings();
    if (Preferences!=nullptr&&!Preferences->GetCombatImpactEnabled()) { return; }
    const bool bReduced=PaxFeedbackReducedMotion();
    const float Severity=FMath::Clamp(float(TotalDamage)/90.f,.30f,1.f)*(bCritical?1.12f:1.f);
    // The pad request is independent of the visual shake switch. A missing pad or
    // controller is handled by PlayHaptic and must never make presentation fail.
    if (bPlayHaptic)
    {
        LastImpactHapticScale=Severity;
        ++ImpactHapticTriggerCount;
        if (const UGameInstance* Instance=GetGameInstance())
        {
            if (auto* Pads=Instance->GetSubsystem<UPaxGamepadSubsystem>())
            {
                Pads->PlayHaptic(PaxHaptics::EKind::Impact,Severity);
            }
        }
    }
    if (!bReduced&&(Preferences==nullptr||Preferences->GetCombatShakeEnabled()))
    {
        BattleShakeDuration=.14f+.14f*Severity;
        BattleShakeRemaining=BattleShakeDuration;
        BattleShakeAmplitudeCm=6.f+18.f*Severity;
        BattleShakeAngleDegrees=.35f+1.05f*Severity;
        BattleShakePhase=0.f;
        ++ImpactShakeTriggerCount;
    }
    if (!bReduced&&(Preferences==nullptr||Preferences->GetCombatHitstopEnabled()))
    {
        // Presentation-only hold. No global time dilation is involved: the campaign
        // subsystem keeps advancing while Tick holds the rendered frame.
        BattleHitStopRemaining=.045f+.035f*Severity;
        ++ImpactHitStopTriggerCount;
    }
}

void APaxCampaignVisualsActor::AdvanceCombatImpact(const float DeltaSeconds)
{
    const float Step=FMath::Max(0.f,DeltaSeconds);
    if (BattleShakeRemaining<=0.f||BattleShakeDuration<=0.f)
    {
        BattleShakeOffset=FVector::ZeroVector;
        BattleShakeRotation=FRotator::ZeroRotator;
        return;
    }
    BattleShakeRemaining=FMath::Max(0.f,BattleShakeRemaining-Step);
    const float Alpha=BattleShakeRemaining/BattleShakeDuration;
    BattleShakePhase+=Step*(42.f+20.f*Alpha);
    const float Envelope=Alpha*Alpha;
    const float Wave=FMath::Sin(BattleShakePhase)*Envelope;
    BattleShakeOffset=FVector(0.f,Wave*BattleShakeAmplitudeCm,
        FMath::Cos(BattleShakePhase*.85f)*BattleShakeAmplitudeCm*.35f*Envelope);
    BattleShakeRotation=FRotator(Wave*BattleShakeAngleDegrees*.55f,
        Wave*BattleShakeAngleDegrees,Wave*BattleShakeAngleDegrees*.22f);
    if (BattleShakeRemaining<=0.f)
    {
        BattleShakeOffset=FVector::ZeroVector;
        BattleShakeRotation=FRotator::ZeroRotator;
    }
}

namespace
{
    // A deflection reads as a scrape, not a burst: three streaks spread around the
    // contact point sell the spark spray while the shield owns its own Niagara burst.
    constexpr int32 DeflectionStreaks=3;

    FLinearColor RingTintForFamily(EPaxSharedCombatKind Family)
    {
        switch(Family)
        {
        case EPaxSharedCombatKind::Kinetic:return FLinearColor(1.f,.93f,.76f,1.f);
        case EPaxSharedCombatKind::Energy:return FLinearColor(.45f,.80f,1.f,1.f);
        case EPaxSharedCombatKind::Plasma:return FLinearColor(.40f,1.f,.52f,1.f);
        case EPaxSharedCombatKind::Torpedo:return FLinearColor(1.f,.66f,.24f,1.f);
        default:break;
        }
        return FLinearColor(.34f,.68f,1.f,1.f);
    }
}

double APaxCampaignVisualsActor::CurrentFraming() const
{
    const double TanHalf=IsValid(BattleCamera.Get())
        ?FMath::Tan(FMath::DegreesToRadians(double(BattleCamera->FieldOfView)*.5)):0.4663077;
    return double(BattleDistance)*TanHalf;
}

bool APaxCampaignVisualsActor::IsOnViewAxis(const FVector& Position,double Framing) const
{
    if(!IsValid(BattleCamera.Get())){return true;}
    const FVector Eye=BattleCamera->GetComponentLocation();
    const FVector Forward=BattleCamera->GetForwardVector();
    const FVector ToKill=Position-Eye;
    return (ToKill-Forward*(ToKill|Forward)).Size()<=Framing*PaxRippleFocusReachShare;
}

int32 APaxCampaignVisualsActor::GetActiveRippleCountForTesting() const
{
    int32 Count=0;
    for(const FWorldRipple& Ripple:Ripples){if(Ripple.bActive){++Count;}}
    return Count;
}

int32 APaxCampaignVisualsActor::GetActiveBarrierRingCountForTesting() const
{
    int32 Count=0;
    for(const FWorldRipple& Ripple:BarrierRipples){if(Ripple.bActive){++Count;}}
    return Count;
}

void APaxCampaignVisualsActor::SpawnShieldHitForTesting(const FVector& Position,double Radius,int32 ShipId)
{
    AddFeedbackImpact({EEffectKind::Shield,Position,Radius,EPaxSharedCombatKind::Shield,ShipId,true});
}

void APaxCampaignVisualsActor::AddFeedbackImpact(const FPaxImpactFeedback& Impact)
{
    // Reduced motion switches the whole flash sequence off: no core flash, blast,
    // shockwave, shield flare or debris streak. Numbers, audio and map feedback stay.
    if (PaxFeedbackReducedMotion()) { return; }
    // One clamp, one framing and one axis test per impact: every layer below measures
    // the same shot instead of three copies drifting apart.
    const double Radius=FMath::Clamp(Impact.Radius,MinImpactRadiusCm,MaxImpactRadiusCm);
    const double Framing=CurrentFraming();
    if(Impact.Kind==EEffectKind::Explosion){SpawnKillFeedback(Impact,Radius,Framing);return;}
    SpawnHitFeedback(Impact,Radius,Framing);
}

void APaxCampaignVisualsActor::SpawnKillFeedback(const FPaxImpactFeedback& Impact,double Radius,double Framing)
{
    const FVector& Position=Impact.Position;
    const bool bOnAxis=IsOnViewAxis(Position,Framing);
    if(Impact.TargetShipId>0){RetireCampaignHitBursts(Impact.TargetShipId);}
    // Layered destruction: hot core, expanding blast, two shockwave discs and debris
    // streaks. Everything stays on the bounded instance budget. The layers are authored
    // from the hull radius, which at a close framing is larger than the shock front
    // itself, so they are bounded to the ring: a hull-sized warm ball would otherwise
    // cover the annulus and hide the family bloom behind it.
    double LayerRadius=Radius;
    if(IsValid(BattleCamera.Get()))
    {
        // Gate on the shock front, never on BattleDistance: the capture's close framing is
        // a camera override that leaves BattleDistance at the authored battle range, so a
        // distance test silently keeps the hull-sized layers and hides the annulus.
        const double TanHalf=FMath::Tan(FMath::DegreesToRadians(double(BattleCamera->FieldOfView)*.5));
        const double RingRadiusEstimate=double((Position-BattleCamera->GetComponentLocation()).Size())
            *TanHalf*PaxRippleStartShare;
        LayerRadius=FMath::Min(Radius,RingRadiusEstimate*MaxKillLayerShareOfRing);
    }
    AddFeedbackEffect(EEffectKind::Explosion,Position,Position,FVector(CmToInstances(LayerRadius*.55)),CoreFlashSeconds);
    AddFeedbackEffect(EEffectKind::Explosion,Position,Position,FVector(LayerRadius/BlastRadiusCmPerUnit),BlastSeconds,false,true);
    if(bOnAxis)
    {
        AddFeedbackEffect(EEffectKind::Explosion,Position,Position,
            FVector(CmToInstances(LayerRadius*1.2),CmToInstances(LayerRadius*1.2),.012),InnerShockwaveSeconds);
        AddFeedbackEffect(EEffectKind::Explosion,Position,Position,
            FVector(CmToInstances(LayerRadius*1.8),CmToInstances(LayerRadius*1.8),.010),OuterShockwaveSeconds);
        const FPaxCampaign* Domain = Campaign ? Campaign->GetCampaign() : nullptr;
        const auto* Wreck = Domain && SelectedBattleId > 0 ? Domain->FindShip(Impact.TargetShipId) : nullptr;
        const bool bRigidDebris = Wreck && Radius >= Framing * .02
            && RigidDebris.Burst(Domain->GetEmpireVisualStyle(Wreck->OwnerEmpireId), Position, Radius,
                (uint64(SelectedBattleId) << 32) | uint32(Wreck->Id));
        for(int32 Index=0;!bRigidDebris&&Index<ExplosionDebrisStreaks;++Index)
        {
            const double Angle=Index*(2.*UE_PI/ExplosionDebrisStreaks)+.4;
            const FVector Direction(FMath::Cos(Angle),FMath::Sin(Angle),(Index%3-1)*.28);
            AddFeedbackEffect(EEffectKind::Hull,Position,Position+Direction*Radius*1.8,
                FVector(CmToInstances(Radius*.8),.045,.045),
                DebrisSeconds+DebrisSecondsPerVariant*(Index%3),true,true);
        }
    }
    // A close zoom draws the ring plane in front of the hull; the detonation has to
    // follow it there, otherwise the family bloom sits inside the wreck and the hull
    // occlusion hides the very colour that tells the families apart.
    FVector BurstPosition=Position;
    // World radius of the shock front this kill draws. The detonation is bounded by it
    // instead of by the battle distance: the two only agree at the authored framing, and
    // at a close framing a hull-sized bloom would swallow the ring that carries the shape.
    double RingWorldRadiusCm=0.;
    // The shock front is authored in world centimetres and grows to a share of the
    // current framing, so it stays a ring from 700 cm to 45 km.
    if(bOnAxis)
    {
        FVector RippleAnchor=Position;
        double DepthRatio=1.;
        const bool bCloseUp=double(BattleDistance)<PaxRippleNearDistance;
        if(IsValid(BattleCamera.Get()))
        {
            const FVector Eye=BattleCamera->GetComponentLocation();
            const FVector Forward=BattleCamera->GetForwardVector();
            const FVector ToKill=Position-Eye;
            const double Along=ToKill|Forward;
            double MinDepth=FMath::Max(double(BattleDistance)*PaxRippleMinViewDepthShare,50.);
            double HullExtent=0.;
            if(bCloseUp)
            {
                // A close zoom puts the lens barely more than a hull length away, so a
                // front sitting on the kill anchor cuts through the hull: its lower arc
                // is then hidden behind the near plating and the ignition frame reads as
                // a blob. Keep the ring plane one hull half-extent toward the lens; the
                // radius is scaled by the same depth ratio, so the screen size holds.
                if(const auto* Entry=ShipVisuals.Find(Impact.TargetShipId))
                {
                    if(IsValid(Entry->Get()))
                    {
                        const FBox World=Entry->Get()->GetLocalVisualBounds()
                            .TransformBy(Entry->Get()->GetComponentTransform());
                        if(World.IsValid){HullExtent=double(World.GetExtent().GetMax());}
                    }
                }
                if(!FMath::IsFinite(HullExtent)||HullExtent<=0.)
                {
                    // A design that is still assembling reports empty bounds.
                    HullExtent=Radius*3.;
                }
                HullExtent=FMath::Clamp(HullExtent,Radius,20000.);
                MinDepth=FMath::Max(double(BattleDistance)*.5,Along-HullExtent*PaxRippleNearHullClearance);
            }
            if(bCloseUp&&Along>0.&&MinDepth<Along)
            {
                // Pull the front toward the lens, never past half the battle distance:
                // the anchor slides, the authored screen share does not.
                RippleAnchor=Eye+ToKill.GetSafeNormal()*MinDepth;
                BurstPosition=RippleAnchor;
            }
            else if(Along<MinDepth)
            {
                const FVector Dir=Along>0.?ToKill.GetSafeNormal():Forward;
                RippleAnchor=Eye+Dir*MinDepth;
            }
            DepthRatio=double((RippleAnchor-Eye).Size())/double(FMath::Max(BattleDistance,1.f));
            LastRippleViewDepthCm=double((RippleAnchor-Eye).Size());
        }
        const FLinearColor RippleTint=ShieldTintForShip(Impact.TargetShipId);
        LastRippleTint=RippleTint;
        RingWorldRadiusCm=Framing*DepthRatio*(bCloseUp?PaxRippleNearStartShare:PaxRippleStartShare);
        SpawnWorldRipple(RippleAnchor,RingWorldRadiusCm,
            Framing*DepthRatio*(bCloseUp?PaxRippleNearEndShare:PaxRippleEndShare),2.9,RippleTint,DepthRatio);
        // A barrier only exists while a shield is holding. A hull kill has no shield
        // left to flare, so it gets the pressure front alone instead of a second ring
        // that would claim a defence the ship no longer had.
        if(Impact.bShieldContact)
        {
            FVector BarrierAnchor=RippleAnchor;
            if(IsValid(BattleCamera.Get()))
            {
                BarrierAnchor+=BattleCamera->GetRightVector()*FMath::Max(double(Radius),90.)*1.1;
            }
            // The barrier is a second, thinner front just outside the hull's own pressure
            // ring: authored as a fraction of that ring, never of the framing, so a close
            // zoom cannot grow it into a full-screen disc that swamps the interior.
            SpawnBarrierRing(BarrierAnchor,RingWorldRadiusCm*PaxBarrierStartShare,
                RingWorldRadiusCm*PaxBarrierEndShare,2.2,RingTintForFamily(Impact.Family));
        }
    }
    AddBattlePunch(KillPunchDegrees);
    if (Impact.TargetShipId > 0)
    {
        const int32 Killer = KillingEmpireFor(Impact.TargetShipId);
        const int32 Player = IsValid(Campaign) && Campaign->HasActiveGame() ? Campaign->GetPlayerEmpireId() : -1;
        const bool bPlayerLoss = IsPlayerShip(Impact.TargetShipId);
        const bool bPlayerKill = !bPlayerLoss && Killer != INDEX_NONE && Killer == Player;
        const FString Label = bPlayerLoss ? TEXT("VERLUST")
            : bPlayerKill ? TEXT("ABSCHUSS") : TEXT("ZERSTÖRT");
        const FLinearColor Color = bPlayerLoss ? FPaxUiTheme::Coral()
            : bPlayerKill ? FPaxUiTheme::Ready() : FPaxUiTheme::Ivory();
        // The word sits in its own lane above the wreck; the killing blow's number
        // stays at the impact, so both remain readable in the same frame instead of
        // stacking on one anchor. Losing a hull is the one loss that also kicks the lens.
        const FVector Lane = IsValid(BattleCamera.Get())
            ? BattleCamera->GetUpVector() : FVector::UpVector;
        const FVector KillAnchor = Position + Lane * FMath::Max(Radius * 1.1, CurrentFraming() * KillReadoutLaneShare);
        		SpawnCombatReadout(KillAnchor, Label, Color, EPaxCombatReadoutKind::Kill, Impact.TargetShipId);
        if (bPlayerLoss) { AddBattlePunch(PlayerLossPunchDegrees); }
    }
    double KillScale=BurstScale(Radius);
    // Below the authored framing the detonation is bounded by its screen size, never
    // by an ever smaller world scale.
    if(IsValid(BattleCamera.Get())&&RingWorldRadiusCm>0.)
    {
        // Bound the detonation by the shock front's own world radius, so the bloom stays
        // inside the ring at every framing instead of only at the authored one. The bound
        // has to be applied in the space SpawnCampaignBurst finally uses: it multiplies
        // the scale by BurstDistanceScale (a zoom compensation that is ~28x at 700 cm and
        // then clamps at 4), so a world-centimetre bound on the authored scale alone is
        // multiplied away and every close capture renders the identical full-frame blob.
        const double Compensation=double(BurstDistanceScale);
        const double MaxEffectiveRadius=RingWorldRadiusCm*MaxKillShareOfRing;
        if(Compensation>UE_KINDA_SMALL_NUMBER
            &&KillScale*Compensation*PaxCampaignGlowRadiusCm>MaxEffectiveRadius)
        {
            KillScale=MaxEffectiveRadius/(Compensation*PaxCampaignGlowRadiusCm);
        }
    }
    // The kill carries the killing weapon's palette; unknown families keep the tuned
    // default burst. This is the only remaining fourth case, and it is a fallback for
    // data we do not know, not a second explosion on top of the family one.
#if !UE_BUILD_SHIPPING
    // One line per kill so the capture log proves which geometry branch the shot took.
    UE_LOG(LogTemp,Display,TEXT("PaxKillProbe dist=%.0f framing=%.0f ring=%.0f compensation=%.2f ")
        TEXT("scaleBefore=%.3f scale=%.3f effective=%.3f radius=%.0f"),
        double(BattleDistance),Framing,RingWorldRadiusCm,double(BurstDistanceScale),
        double(BurstScale(Radius)),KillScale,KillScale*double(BurstDistanceScale),Radius);
#endif
    int32 FamilyIndex=INDEX_NONE;
    switch(Impact.Family)
    {
    case EPaxSharedCombatKind::Kinetic:FamilyIndex=0;break;
    case EPaxSharedCombatKind::Energy:FamilyIndex=1;break;
    case EPaxSharedCombatKind::Plasma:FamilyIndex=2;break;
    case EPaxSharedCombatKind::Torpedo:FamilyIndex=3;break;
    default:break;
    }
    // Close framing swaps to the near size tier: same palette, smaller authored bloom,
    // so the shield annulus stays the brightest structure in the frame.
    const bool bNearTier=BattleDistance>0.&&BattleDistance<=PaxRippleNearDistance
        &&FamilyNearExplosionEffects.IsValidIndex(FamilyIndex)&&FamilyNearExplosionEffects[FamilyIndex];
    if(FamilyIndex!=INDEX_NONE&&bNearTier)
    {
        SpawnCampaignBurst(FamilyNearExplosionEffects[FamilyIndex],CampaignFamilyNearExplosionPaths[FamilyIndex],
            BurstPosition,KillScale,Radius);
        LastKillBurstName=FamilyNearExplosionEffects[FamilyIndex]->GetName();
        LastKillFamily=Impact.Family==EPaxSharedCombatKind::Kinetic?TEXT("Kinetic")
            :Impact.Family==EPaxSharedCombatKind::Energy?TEXT("Energy")
            :Impact.Family==EPaxSharedCombatKind::Plasma?TEXT("Plasma"):TEXT("Torpedo");
    }
    else if(FamilyIndex!=INDEX_NONE&&FamilyExplosionEffects.IsValidIndex(FamilyIndex)
        &&FamilyExplosionEffects[FamilyIndex])
    {
        SpawnCampaignBurst(FamilyExplosionEffects[FamilyIndex],CampaignFamilyExplosionPaths[FamilyIndex],
            BurstPosition,KillScale,Radius);
        LastKillBurstName=FamilyExplosionEffects[FamilyIndex]->GetName();
        LastKillFamily=Impact.Family==EPaxSharedCombatKind::Kinetic?TEXT("Kinetic")
            :Impact.Family==EPaxSharedCombatKind::Energy?TEXT("Energy")
            :Impact.Family==EPaxSharedCombatKind::Plasma?TEXT("Plasma"):TEXT("Torpedo");
    }
    else
    {
        SpawnCampaignBurst(ExplosionEffect,CampaignExplosionPath,BurstPosition,KillScale,Radius);
        LastKillBurstName=ExplosionEffect?ExplosionEffect->GetName():FString();
        LastKillFamily=TEXT("Fallback");
    }
    // The hull-break flash: one system on the kill anchor, so the capture still finds
    // a single burst position for the whole series.
    SpawnCampaignBurst(ImpactEffect,CampaignImpactPath,BurstPosition,ImpactBurstScale(Radius));
}

void APaxCampaignVisualsActor::SpawnHitFeedback(const FPaxImpactFeedback& Impact,double Radius,double Framing)
{
    const FVector& Position=Impact.Position;
    // A hit reads as core flash plus a small shockwave disc under the sparks. The
    // authored centimetres are sub-pixel at the real battle framing (25 cm is one
    // pixel at 20 km), so every hit layer is floored to a share of the live framing.
    // Damage severity and the recorded critical flag add weight without turning a
    // hit into a kill: the silhouette, ring and readout still belong to the hit.
    const double Severity=FMath::Clamp(double(FMath::Max(0,Impact.Damage))/45.,0.,1.);
    const double CriticalBoost=Impact.bCritical?1.22:1.;
    const double CoreCm=FMath::Max(Radius*.55,Framing*.020)
        *(1.+.22*Severity)*CriticalBoost;
    // The flash wears the impact kind: a shield hit stays cold instead of borrowing
    // the warm hull-detonation core.
    const EEffectKind FlashKind=Impact.Kind==EEffectKind::Shield?EEffectKind::Shield:EEffectKind::Explosion;
    AddFeedbackEffect(FlashKind,Position,Position,FVector(CmToInstances(CoreCm)),
        Impact.bCritical?.10f:HitCoreSeconds);
    if(Impact.Kind==EEffectKind::Hull)
    {
        const double DiscCm=FMath::Max(Radius*1.4,Framing*.055)
            *(1.+.20*Severity)*CriticalBoost;
        AddFeedbackEffect(EEffectKind::Explosion,Position,Position,
            FVector(CmToInstances(DiscCm),CmToInstances(DiscCm),.008),
            Impact.bCritical?.22f:HitShockwaveSeconds);
    }
    else if(Impact.bShieldContact)
    {
        // The shield system answers exactly where it belongs: a live shield taking a
        // hit. It used to fire on every kill, where the shield was already down.
        SpawnCampaignBurst(ShieldImpactEffect,CampaignShieldImpactPath,Position,
            FMath::Max(ImpactBurstScale(Radius)*.8,.05),0.,Impact.TargetShipId);
    }
    AddBattlePunch(HitPunchDegrees+(Impact.bCritical?CriticalHitPunchDegrees:0.f));
    const double StreakCm=FMath::Max(Radius*.8,Framing*.02)*(1.+.12*Severity)*CriticalBoost;
    const int32 Streaks=Impact.Kind==EEffectKind::Shield?DeflectionStreaks
        :FMath::Clamp(DeflectionStreaks+(Impact.bCritical?2:Impact.Damage>=30?1:0),0,6);
    for(int32 Index=0;Index<Streaks;++Index)
    {
        const double Angle=Index*(2.*UE_PI/double(Streaks));
        const FVector Offset=Impact.Kind==EEffectKind::Shield
            ?FVector(FMath::Cos(Angle),FMath::Sin(Angle),.15)*Radius*.7:FVector::ZeroVector;
        const FVector Tangent(-FMath::Sin(Angle),FMath::Cos(Angle),.35);
        AddFeedbackEffect(Impact.Kind,Position+Offset,Position+Offset+Tangent,
            FVector(CmToInstances(StreakCm),.055,.055),
            Impact.Kind==EEffectKind::Shield?ShieldPieceSeconds:HitPieceSeconds,false,true);
    }
}

void APaxCampaignVisualsActor::PlayIncomingHitHaptic(const bool bShieldOnly,const bool bCritical,
    const float Pan,const float Severity)
{
    const UPaxGameUserSettings* Preferences=UPaxGameUserSettings::GetPaxSettings();
    if (Preferences!=nullptr&&!Preferences->GetCombatImpactEnabled()) { return; }
    const PaxHaptics::EKind Kind=bCritical?PaxHaptics::EKind::IncomingCritical
        :bShieldOnly?PaxHaptics::EKind::IncomingShield:PaxHaptics::EKind::IncomingHull;
    LastIncomingHapticKind=Kind;
    LastIncomingHapticPan=FMath::IsFinite(Pan)?FMath::Clamp(Pan,-1.f,1.f):0.f;
    LastIncomingHapticScale=FMath::IsFinite(Severity)?FMath::Clamp(Severity,.15f,1.12f):.50f;
    ++IncomingHapticTriggerCount;
    if (const UGameInstance* Instance=GetGameInstance())
    {
        if (auto* Pads=Instance->GetSubsystem<UPaxGamepadSubsystem>())
        {
            Pads->PlayDirectionalHaptic(Kind,LastIncomingHapticPan,LastIncomingHapticScale);
        }
    }
}

void APaxCampaignVisualsActor::PresentRecordedImpact(const FRecordedImpact& Impact, const FVector& Position)
{
    const int32 TotalDamage = Impact.ShieldDamage + Impact.HullDamage;
    const bool bPlayerTarget = !Impact.bIntercepted && IsPlayerShip(Impact.TargetShipId);
    if (Impact.bIntercepted)
    {
        // The interception stops the shot before either damage layer can exist.
        // It still gets its own answer; the old early return swallowed the copy.
        AddFeedbackImpact({EEffectKind::Hull,Position,MinImpactRadiusCm,EPaxSharedCombatKind::Hull,Impact.TargetShipId,false,0,false});
    }
    else
    {
        if (Impact.bShieldDamage)
        {
            AddFeedbackImpact({EEffectKind::Shield,Position,Impact.Radius,EPaxSharedCombatKind::Shield,Impact.TargetShipId,true,TotalDamage,Impact.bCritical});
        }
        if (Impact.bHullDamage)
        {
            AddFeedbackImpact({EEffectKind::Hull,Position,FMath::Min(Impact.Radius,70.),EPaxSharedCombatKind::Hull,Impact.TargetShipId,false,TotalDamage,Impact.bCritical});
        }
    }
    // One readout per recorded impact, built from the actual capped damage in
    // the shot journal. A shield-only hit stays cold and light, a hull hit stays
    // coral, a heavy hit grows, and a critical hit speaks amber and punches
    // further. A kill is a separate, delayed result, never just a bigger hit.
    if (Impact.bIntercepted)
    {
        		SpawnCombatReadout(Position, TEXT("ABGEFANGEN"), FPaxUiTheme::Cyan(),
			EPaxCombatReadoutKind::Intercept, Impact.TargetShipId);
    }
    else if (TotalDamage > 0)
    {
        const bool bShieldOnly = !Impact.bHullDamage;
        const EPaxCombatReadoutKind Kind = Impact.bCritical
            ? EPaxCombatReadoutKind::CriticalHit
            : TotalDamage >= 30 ? EPaxCombatReadoutKind::HeavyHit
            : bShieldOnly ? EPaxCombatReadoutKind::ShieldHit
            : EPaxCombatReadoutKind::LightHit;
        // Criticals stay gold and shield hits cold cyan. Hull damage dealt to enemies
        // uses a warm fire-amber that matches the detonation palette instead of the
        // danger pink; only damage on the player's own hull keeps the coral alert tone.
        const FLinearColor Color = Impact.bCritical ? FPaxUiTheme::Amber()
            : Impact.bHullDamage ? (bPlayerTarget ? FPaxUiTheme::Coral()
                : FLinearColor(1.f, .74f, .42f, 1.f)) : FPaxUiTheme::Cyan();
        FString Label = FString::Printf(TEXT("%d"), TotalDamage);
        if (Impact.bCritical) { Label += TEXT("!"); }
        // The fill colour stays cyan or coral, but it is no longer the only badge:
        // a shield-only copy gets the closed ring, anything that reached the hull
        // gets open brackets. Both are painted inside the existing glyph box.
        const EPaxCombatReadoutMark Mark = Impact.bHullDamage
            ? EPaxCombatReadoutMark::HullBrackets : EPaxCombatReadoutMark::ShieldRing;
        // Normal hits on one target aggregate in the readout layer; the critical
        // path passes its protected kind and therefore always gets its own copy.
        SpawnCombatReadout(Position, Label, Color, Kind, Impact.TargetShipId, TotalDamage,
            Impact.FireTick, Mark);
    }
	// The player's own hull adds a stronger lens impulse on top of the shared hit
	// punch: taking damage must feel different from watching someone else take it.
	// A shield-only hit stays cold cyan; a hull hit, even when the shield also
	// absorbed part of it, is coral. No text and no extra HUD chrome.
	const bool bShieldOnly = Impact.ShieldDamage > 0 && Impact.HullDamage == 0;
	if (bPlayerTarget)
	{
		AddBattlePunch(PlayerImpactPunchDegrees);
		const float IncomingSeverity = FMath::Clamp(float(TotalDamage) / 80.f, .25f, 1.f)
			* (Impact.bCritical ? 1.10f : 1.f);
		if (Impact.ShieldDamage > 0 || Impact.HullDamage > 0)
		{
			if (Impact.bHasSource)
			{
				FVector2D ScreenDirection;
				AddIncomingDamageDirection(Impact.SourceWorld, Impact.TargetShipId,
					bShieldOnly, .9f, &ScreenDirection);
				PlayIncomingHitHaptic(bShieldOnly, Impact.bCritical, ScreenDirection.X, IncomingSeverity);
			}
			else
			{
				// Old journals can lack a source. Keep the material answer, but centre it.
				PlayIncomingHitHaptic(bShieldOnly, Impact.bCritical, 0.f, IncomingSeverity);
			}
		}
	}
    // Player hits own a material-specific incoming cue; watched hits keep the
    // shared shield/hull cues used by foreign exchanges and the title battle.
    // Interception is a failed attack, not a hull hit. The old fallback played
    // HullImpact for a stopped shot; the central event table now gives it Miss.
    const EPaxAudioCue ImpactCue = Impact.bIntercepted
        ? UPaxGameAudioSubsystem::CueForCombatEvent(EPaxCombatAudioEvent::Miss)
        : bPlayerTarget
        ? UPaxGameAudioSubsystem::IncomingImpactCue(bShieldOnly,Impact.bCritical)
        : UPaxGameAudioSubsystem::CueForCombatEvent(Impact.bShieldDamage
            ? EPaxCombatAudioEvent::HitShield:EPaxCombatAudioEvent::HitHull);
    if(Impact.bIntercepted){++MissAudioTriggerCount;}
    LastImpactAudioCue=UPaxGameAudioSubsystem::CueName(ImpactCue);
    ++ImpactAudioTriggerCount;
    if (auto* Audio=UPaxGameAudioSubsystem::Get(this))
    {
        Audio->SubmitCombatCue(ImpactCue,TEXT("CombatImpact"),Impact.TargetShipId);
    }
	// One real recorded impact drives one presentation pulse. Audio and the readout
	// above are deliberately outside this call so the comfort switch can remove
	// shake/hitstop without removing the audible or numeric answer. A player hit
	// already owns the directional material pulse above, so the generic pad pulse
	// is reserved for hits the player is only watching.
	TriggerCombatImpact(TotalDamage,Impact.bCritical,!bPlayerTarget);
}

bool APaxCampaignVisualsActor::IsShieldBreakTransition(const uint64 PreviousOfflineUntil,
    const uint64 CurrentOfflineUntil,const uint64 Tick)
{
    // Online at this tick and now offline: a real break. Already offline (the
    // current expiry is still ahead) and the same barrier has not broken again;
    // an expiry equal to the tick means the shield is back and may break anew.
    return PreviousOfflineUntil<=Tick && CurrentOfflineUntil>Tick;
}

bool APaxCampaignVisualsActor::IsShieldRechargeTransition(const int32 PreviousShield,
    const int32 CurrentShield,const uint64 CurrentOfflineUntil,const uint64 Tick)
{
    // The offline timer is a deadline, not a recharge pulse: the simulation
    // leaves it at the expiry tick after restoring the shield. Require both an
    // ended offline window and an actual zero-to-positive shield regeneration,
    // so the cue fires once when the barrier is usable again rather than on the
    // timer boundary even if regeneration waits for the next combat round.
    return PreviousShield<=0&&CurrentShield>0&&CurrentOfflineUntil<=Tick;
}

bool APaxCampaignVisualsActor::IsDotTick(const int32 PreviousDotDamage,const int32 CurrentDotDamage)
{
    return CurrentDotDamage>PreviousDotDamage;
}

bool APaxCampaignVisualsActor::IsEmptyMagazineTransition(const int32 PreviousAmmo,const int32 CurrentAmmo)
{
    return PreviousAmmo>0&&CurrentAmmo<=0;
}

bool APaxCampaignVisualsActor::IsCrewLoss(const int32 PreviousCrew,const int32 CurrentCrew)
{
    return CurrentCrew<PreviousCrew;
}

bool APaxCampaignVisualsActor::IsMoraleShift(const int32 PreviousMorale,const int32 CurrentMorale)
{
    // A one-point drift above the warning bands is noise; a five-point move is a
    // visible swing. Crossing 50/25/10 is also a real threshold event even when
    // the step itself is smaller than five points.
    if(FMath::Abs(CurrentMorale-PreviousMorale)>=5){return true;}
    return CurrentMorale<PreviousMorale
        &&((PreviousMorale>50&&CurrentMorale<=50)||(PreviousMorale>25&&CurrentMorale<=25)
            ||(PreviousMorale>10&&CurrentMorale<=10));
}

bool APaxCampaignVisualsActor::IsAmmoLowTransition(const int32 PreviousAmmo,const int32 CurrentAmmo)
{
    // The low-feed warning is an early threshold, not a second empty-magazine
    // event. Crossing straight to zero belongs only to EmptyMagazine.
    return PreviousAmmo>25&&CurrentAmmo<=25&&CurrentAmmo>0;
}

bool APaxCampaignVisualsActor::IsShieldAdaptationTransition(const int32 PreviousAdaptation,
    const int32 CurrentAdaptation)
{
    // Adaptation rises in small steps. The first learned response and the 25%
    // and 50% milestones are worth a cue; every five-point increment is not.
    return CurrentAdaptation>PreviousAdaptation
        &&(PreviousAdaptation==0||(PreviousAdaptation<25&&CurrentAdaptation>=25)
            ||(PreviousAdaptation<50&&CurrentAdaptation>=50));
}

void APaxCampaignVisualsActor::PresentShieldBreak(const FPaxCampaignShip& Ship,
    const FVector& Position,const uint64 UntilTick)
{
    const double Framing=CurrentFraming();
    const FLinearColor Tint=ShieldTintForShip(Ship.Id);
    ++ShieldBreakTriggerCount;
    LastShieldBreakShipId=Ship.Id;
    // The barrier's own system, larger and slower than a deflection: the bubble
    // fails outward instead of answering one more shot.
    SpawnCampaignBurst(ShieldImpactEffect,CampaignShieldImpactPath,Position,
        FMath::Clamp(ImpactBurstScale(Framing*.012)*1.35,MinBurstScale,3.2),0.,Ship.Id);
    // A wide ring opens from the hull silhouette. It uses the ship's own shield
    // identity, so the failure is readable without relying on the text copy.
    SpawnBarrierRing(Position,Framing*.035,Framing*.17,.62,Tint);
    constexpr int32 BreakShards=8;
    for(int32 Index=0;Index<BreakShards;++Index)
    {
        const double Angle=Index*(2.*UE_PI/BreakShards);
        const FVector Radial(FMath::Cos(Angle),FMath::Sin(Angle),.10);
        AddFeedbackEffect(EEffectKind::Shield,Position+Radial*.5,Position+Radial,
            FVector(CmToInstances(Framing*.034),.030,.030),.48f,false,true);
    }
    const bool bPlayerShip=IsPlayerShip(Ship.Id);
    const FVector Lane=IsValid(BattleCamera.Get())?BattleCamera->GetUpVector():FVector::UpVector;
    SpawnCombatReadout(Position+Lane*FMath::Max(Framing*.06,24.),TEXT("SCHILDBRUCH"),
        FLinearColor(.56f,.92f,1.f,1.f),EPaxCombatReadoutKind::ShieldBreak,Ship.Id,0,
        UntilTick,EPaxCombatReadoutMark::ShieldBreak);
    AddBattlePunch(1.3f);
    // The event owns a dedicated cue and pad profile. A loss on an allied hull is
    // quieter for the shared bus, but it is still one moment, not a repeated loop.
    const float MomentScale=bPlayerShip?1.f:.72f;
    LastShieldBreakAudioCue=TEXT("ShieldBreak");
    ++ShieldBreakAudioTriggerCount;
    if(auto* Audio=UPaxGameAudioSubsystem::Get(this))
    {
        Audio->SubmitCombatCue(UPaxGameAudioSubsystem::CueForCombatEvent(
            EPaxCombatAudioEvent::ShieldBreak),TEXT("CombatShieldBreak"),Ship.Id,MomentScale);
    }
    const UPaxGameUserSettings* Preferences=UPaxGameUserSettings::GetPaxSettings();
    if(Preferences==nullptr||Preferences->GetCombatImpactEnabled())
    {
        LastShieldBreakHapticScale=MomentScale;
        ++ShieldBreakHapticTriggerCount;
        if(const UGameInstance* Instance=GetGameInstance())
        {
            if(auto* Pads=Instance->GetSubsystem<UPaxGamepadSubsystem>())
            {
                Pads->PlayHaptic(PaxHaptics::EKind::ShieldBreak,MomentScale);
            }
        }
        if(Preferences==nullptr||Preferences->GetCombatShakeEnabled())
        {
            BattleShakeDuration=.22f;
            BattleShakeRemaining=BattleShakeDuration;
            BattleShakeAmplitudeCm=14.f;
            BattleShakeAngleDegrees=.85f;
            BattleShakePhase=0.f;
            ++ImpactShakeTriggerCount;
        }
        if(Preferences==nullptr||Preferences->GetCombatHitstopEnabled())
        {
            BattleHitStopRemaining=.055f;
            ++ImpactHitStopTriggerCount;
        }
    }
}

void APaxCampaignVisualsActor::PresentShieldBreakForTesting(const int32 ShipId)
{
    if(!IsValid(Campaign)||!Campaign->HasActiveGame()) {return;}
    const FPaxCampaignShip* Ship=Campaign->GetCampaign()->FindShip(ShipId);
    if(Ship==nullptr) {return;}
    const FVector Position=Ship->BattleId>0
        ?ShotWorldPosition(Ship->BattleId,Ship->BattleX,Ship->BattleY)+BattleVisualOffset(ShipId)
        :GetBattleFocusWorldPosition();
    PresentShieldBreak(*Ship,Position,Ship->ShieldOfflineUntilTick);
}

void APaxCampaignVisualsActor::ObserveFeedbackEffects()
{
    const FPaxCampaign& Domain=*Campaign->GetCampaign();
    const auto& State=Domain.GetState();const uint64 Newest=Domain.GetLastCombatShotSequence();
    if(State.Tick<ObservedTick||Newest<LastShotSequence){ClearEffects();PrimeShotCursor();return;}
    if(bObserved&&State.Tick==ObservedTick&&Newest==LastShotSequence&&State.NextEventSequence==LastVisualEventSequence)
    {
        // Scheduling a landing can occur between simulation ticks.
        ObservePlanetAssaults();
        return;
    }
    EnsureFeedbackEffectPool();
    UPaxGameAudioSubsystem* Audio=UPaxGameAudioSubsystem::Get(this);
    FPaxCombatAudioBatchScope AudioBatch(Audio);
    // Actual newly observed deaths get first claim on the bounded effects bus.
    // This also represents unattributed DoT without inventing a weapon owner.
    for(const auto& Ship:State.Ships)
    {
        const auto* Before=Observed.Find(Ship.Id);
        if(SelectedBattleId>0&&SelectedParticipants.Contains(Ship.Id)&&Ship.Hull<=0&&Before&&Before->BattleId==SelectedBattleId&&Before->Hull>0&&!PresentedDeaths.Contains(Ship.Id))
        {
            FBox Bounds;const double Radius=GetShipWorldBounds(Ship.Id,Bounds)?Bounds.GetExtent().GetMax():90.;
            AddFeedbackImpact({EEffectKind::Explosion,ShotWorldPosition(SelectedBattleId,Ship.BattleX,Ship.BattleY)+BattleVisualOffset(Ship.Id),
                Radius,KillingWeaponKind(Ship.Id),Ship.Id,Before->Shield>0});
            PresentedDeaths.Add(Ship.Id);
            if(Audio){Audio->SubmitCombatCue(UPaxGameAudioSubsystem::CueForCombatEvent(
                EPaxCombatAudioEvent::ShipDestroyed),TEXT("CombatDeath"),Ship.Id);}
        }
    }
    // A live shield turning offline is a result event of its own. It is derived
    // from the authoritative transition and only presented; the campaign state is
    // read, never written. The observed snapshot below makes it fire once.
    for(const auto& Ship:State.Ships)
    {
        const auto* Before=Observed.Find(Ship.Id);
        if(Before==nullptr||Ship.Hull<=0||SelectedBattleId<=0||Ship.BattleId!=SelectedBattleId
            ||!SelectedParticipants.Contains(Ship.Id)) {continue;}
        if(!IsShieldBreakTransition(Before->ShieldOfflineUntilTick,Ship.ShieldOfflineUntilTick,State.Tick)) {continue;}
        PresentShieldBreak(Ship,ShotWorldPosition(SelectedBattleId,Ship.BattleX,Ship.BattleY)+BattleVisualOffset(Ship.Id),
            Ship.ShieldOfflineUntilTick);
    }
    // The same authoritative snapshot owns the remaining combat telemetry. Every
    // branch is a read-only transition check; the cue is presentation only and the
    // per-bus voice budget still applies when several events land on one tick.
    for(const auto& Ship:State.Ships)
    {
        const auto* Before=Observed.Find(Ship.Id);
        if(Before==nullptr||Ship.Hull<=0||SelectedBattleId<=0||Ship.BattleId!=SelectedBattleId
            ||!SelectedParticipants.Contains(Ship.Id)) {continue;}
        const bool bPlayerShip=IsPlayerShip(Ship.Id);
        const float OwnedScale=bPlayerShip?1.f:.66f;
        const auto PlayTelemetryCue=[&](const EPaxAudioCue Cue,const TCHAR* Action,const int32 ShipId,
            int32& TriggerCount,const float VolumeScale)
        {
            LastCombatTelemetryAudioCue=UPaxGameAudioSubsystem::CueName(Cue);
            ++TriggerCount;
            if(Audio){Audio->SubmitCombatCue(Cue,Action,ShipId,VolumeScale);}
        };
        if(IsShieldRechargeTransition(Before->Shield,Ship.Shield,Ship.ShieldOfflineUntilTick,State.Tick))
        {
            PlayTelemetryCue(EPaxAudioCue::ShieldRecharge,TEXT("CombatShieldRecharge"),Ship.Id,
                ShieldRechargeAudioTriggerCount,OwnedScale);
        }
        if(IsShieldAdaptationTransition(Before->ShieldAdaptationPercent,Ship.ShieldAdaptationPercent))
        {
            PlayTelemetryCue(UPaxGameAudioSubsystem::CueForCombatEvent(
                EPaxCombatAudioEvent::ShieldAdaptation),TEXT("CombatShieldAdaptation"),Ship.Id,
                ShieldAdaptationAudioTriggerCount,OwnedScale);
        }
        if(IsDotTick(Before->DotDamage,Ship.DotDamage))
        {
            PlayTelemetryCue(EPaxAudioCue::DotTick,TEXT("CombatDotTick"),Ship.Id,
                DotTickAudioTriggerCount,bPlayerShip?.92f:.58f);
        }
        if(IsEmptyMagazineTransition(Before->Ammo,Ship.Ammo))
        {
            PlayTelemetryCue(UPaxGameAudioSubsystem::CueForCombatEvent(
                EPaxCombatAudioEvent::AmmoEmpty),TEXT("CombatEmptyMagazine"),Ship.Id,
                EmptyMagazineAudioTriggerCount,OwnedScale);
        }
        if(IsAmmoLowTransition(Before->Ammo,Ship.Ammo))
        {
            PlayTelemetryCue(UPaxGameAudioSubsystem::CueForCombatEvent(
                EPaxCombatAudioEvent::AmmoLow),TEXT("CombatAmmoLow"),Ship.Id,
                AmmoLowAudioTriggerCount,OwnedScale);
        }
        if(IsCrewLoss(Before->Crew,Ship.Crew))
        {
            PlayTelemetryCue(UPaxGameAudioSubsystem::CueForCombatEvent(
                EPaxCombatAudioEvent::CrewThreshold),TEXT("CombatCrewLoss"),Ship.Id,
                CrewLossAudioTriggerCount,OwnedScale);
        }
        if(IsMoraleShift(Before->Morale,Ship.Morale))
        {
            PlayTelemetryCue(UPaxGameAudioSubsystem::CueForCombatEvent(
                EPaxCombatAudioEvent::MoraleThreshold),TEXT("CombatMoraleShift"),Ship.Id,
                MoraleShiftAudioTriggerCount,bPlayerShip?1.f:.70f);
        }
    }
    ObservePlanetAssaults();
    TArray<const FPaxCampaignShotRecord*,TInlineAllocator<512>> Fresh;
    if(SelectedBattleId>0&&Newest>LastShotSequence)
    {
        for(const auto& Shot:Domain.GetCombatShotJournal())
        {
            if(Shot.BattleId==SelectedBattleId&&Shot.Sequence>LastShotSequence
                &&Shot.FireTick<=State.Tick&&State.Tick-Shot.FireTick<=8)
            {
                Fresh.Add(&Shot);
            }
        }
    }
    if(Fresh.Num()>1){std::sort(Fresh.GetData(),Fresh.GetData()+Fresh.Num(),[](const auto* A,const auto* B){return A->Sequence<B->Sequence;});}
    // Missed snapshots may have evicted old records. Never synthesize missing
    // salvos or replay an unlimited backlog; reports retain full aggregates.
    const int32 First=FMath::Max(0,Fresh.Num()-GetEffectCapacity());
    for(int32 Index=First;Index<Fresh.Num();++Index)
    {
        const auto& Shot=*Fresh[Index];
        if(Shot.BattleId!=SelectedBattleId||SelectedBattleId<=0){continue;}
        const auto* Weapon=FPaxCampaignCatalog::Module(Shot.WeaponModuleId);if(!Weapon){continue;}
        FVector From=ShotWorldPosition(Shot.BattleId,Shot.SourceX,Shot.SourceY)+BattleVisualOffset(Shot.SourceShipId);
        FVector To=ShotWorldPosition(Shot.BattleId,Shot.TargetX,Shot.TargetY)+BattleVisualOffset(Shot.TargetShipId);
        if(const auto* Entry=ShipVisuals.Find(Shot.SourceShipId);Entry&&IsValid(Entry->Get()))
        {
            FTransform Muzzle;
            if(Entry->Get()->GetMuzzleTransform(Shot.SlotIndex,Muzzle))
            {From+=Muzzle.GetLocation()-Entry->Get()->GetComponentLocation();}
        }
        FBox TargetBounds;
        const double Radius=GetShipWorldBounds(Shot.TargetShipId,TargetBounds)?TargetBounds.GetExtent().GetMax():80.;
        if(Shot.bIntercepted) { To=FMath::Lerp(From,To,.72); }
        else if(!Shot.bHit)
        {
            FVector Side=FVector::CrossProduct((To-From).GetSafeNormal(),FVector::UpVector).GetSafeNormal();
            if(Side.IsNearlyZero()){Side=FVector::RightVector;}
            To+=Side*FMath::Max(120.,Radius*1.5);
        }
        EEffectKind Kind=EEffectKind::Energy;EPaxSharedCombatKind WeaponKind=EPaxSharedCombatKind::Energy;
        if(Weapon->Family=="kinetik"||(!State.Setup.bExpandedCatalog&&Weapon->Id==1))
        {Kind=EEffectKind::Kinetic;WeaponKind=EPaxSharedCombatKind::Kinetic;}
        else if(Weapon->Family=="plasma"){Kind=EEffectKind::Plasma;WeaponKind=EPaxSharedCombatKind::Plasma;}
        else if(Weapon->Family=="torpedo"||Weapon->Family=="jaeger"||Weapon->Family=="bomber")
        {Kind=EEffectKind::Torpedo;WeaponKind=EPaxSharedCombatKind::Torpedo;}
        const EPaxAudioCue Cue=UPaxGameAudioSubsystem::CueForCombatEvent(
            UPaxGameAudioSubsystem::WeaponFireEvent(WeaponKind));
        const double Distance=FVector::Dist(From,To);
        // The instanced beam mesh is a 100 cm cube stretched along the shot. Its old
        // 8 cm thickness was far below one pixel at the battle framing, so laser
        // shots vanished between the ships. Scale thickness with the live framing:
        // every beam keeps a readable two-to-three pixel core from 700 cm to 45 km.
        const double Framing=CurrentFraming();
        const double BeamCm=FMath::Clamp(Framing*.0072,12.,72.);
        FEffectSlot* Projectile=nullptr;
        if(Kind==EEffectKind::Energy)
        {
            AddFeedbackEffect(Kind,From,To,FVector(Distance/100.,BeamCm/100.,BeamCm/100.),.18f);
            // Bright muzzle flash at the emitter sells the shot origin and gives the
            // laser a hot anchor at both ends of the beam.
            AddFeedbackEffect(Kind,From,From,FVector(CmToInstances(FMath::Max(BeamCm*1.9,Framing*.010))),.09f);
        }
        else if(Kind==EEffectKind::Plasma)
        {Projectile=AddFeedbackEffect(Kind,From,To,FVector(.78),.26f,true,false,32.f);}
        else if(Kind==EEffectKind::Torpedo)
        {Projectile=AddFeedbackEffect(Kind,From,To,FVector(.78,.13,.13),.38f,true,false,55.f);}
        else
        {
            Projectile=AddFeedbackEffect(Kind,From,To,
                FVector(FMath::Clamp(Distance*.04,30.,150.)/100.,FMath::Clamp(Framing*.0048,10.,44.)/100.,
                    FMath::Clamp(Framing*.0048,10.,44.)/100.),.14f,true);
        }
        if(Audio&&Shot.SalvoIndex==0){Audio->SubmitCombatCue(Cue,TEXT("CombatFire"),Shot.SourceShipId);}
        if(!Shot.bHit&&!Shot.bIntercepted)
        {
            // A clean miss has no damage layer, so it would otherwise be silent.
            // The source ship id keeps simultaneous misses from different ships distinct.
            ++MissAudioTriggerCount;
            if(Audio){Audio->SubmitCombatCue(UPaxGameAudioSubsystem::CueForCombatEvent(
                EPaxCombatAudioEvent::Miss),TEXT("CombatMiss"),Shot.SourceShipId);}
        }
        		const FRecordedImpact Impact{Shot.TargetShipId,Radius,Shot.bIntercepted,
            Shot.bHit && Shot.ShieldDamage>0,Shot.bHit && Shot.HullDamage>0,
            Shot.ShieldDamage,Shot.HullDamage,Shot.bCritical,Shot.FireTick,From,true};
        if (Projectile) { Projectile->PendingImpact=Impact; }
        else if (Impact.HasFeedback()) { PresentRecordedImpact(Impact,To); }
    }
    UE_LOG(LogPaxCombatFeedback,VeryVerbose,TEXT("PAXOBS newest=%llu last=%llu ticks=%llu"),
        Newest,LastShotSequence,static_cast<uint64>(State.Tick));
    LastShotSequence=Newest;LastVisualEventSequence=State.NextEventSequence;
    for(const auto& Ship:State.Ships)
    {
        Observed.Add(Ship.Id,{Ship.Hull,Ship.Shield,Ship.CooldownTicks,Ship.BattleId,Ship.TargetShipId,
            Ship.PlanetFireReadyTick,Ship.ShieldOfflineUntilTick,Ship.NavigationPlanetId,
            Ship.bSiegeOrder || Ship.PlanetLandingCompleteTick>State.Tick,
            Ship.Crew,Ship.Morale,Ship.Ammo,Ship.DotDamage,Ship.ShieldAdaptationPercent});
    }
    ObservedTick=State.Tick;bObserved=true;
}

void APaxCampaignVisualsActor::ObserveFeedbackEffectsForTesting()
{
    if(IsValid(Campaign)&&Campaign->HasActiveGame()) {ObserveFeedbackEffects();}
}

bool APaxCampaignVisualsActor::GetPlanetAssaultSurface(int32 PlanetId,const FVector& ShipWorld,FPlanetAssaultSurface& Out) const
{
    if(!Map || !Map->GetPlanetPosition(PlanetId,Out.Center)) {return false;}
    Out.Radius=Map->GetPlanetDisplayRadius(PlanetId);
    Out.Outward=(ShipWorld-Out.Center).GetSafeNormal();
    if(Out.Radius<=0. || Out.Outward.IsNearlyZero()) {return false;}
    Out.Point=Out.Center+Out.Outward*Out.Radius*1.015;
    return true;
}

void APaxCampaignVisualsActor::RefreshPlanetLandings(int32 FocusedSystemId)
{
    const auto& Domain=*Campaign->GetCampaign();
    const auto& State=Domain.GetState();
    UInstancedStaticMeshComponent* Pool=EffectPool(EEffectKind::Engine);
    if(!Pool) {return;}
    TArray<FEffectSlot*,TInlineAllocator<8>> ActiveLandings;
    for(FEffectSlot& Slot:EffectSlots)
    {
        if(Slot.LandingShipId<=0 || Slot.Remaining<=0.f) {continue;}
        const auto* Ship=Domain.FindShip(Slot.LandingShipId);
        if(FocusedSystemId>0 && Ship && Ship->SystemId==FocusedSystemId && Ship->Hull>0 && !Ship->BattleId
            && !Ship->TransitTicks && Ship->bNavigationArrived && Ship->PlanetLandingCompleteTick>State.Tick)
        {
            ActiveLandings.Add(&Slot);
            continue;
        }
        FTransform Hidden=Slot.Transform;
        Hidden.SetScale3D(FVector::ZeroVector);
        Pool->UpdateInstanceTransform(Slot.PoolInstance,Hidden,false,true,true);
        Slot.Remaining=0.f;
        Slot.LandingShipId=0;
        --ActiveEffects;
    }
    if(FocusedSystemId<=0) {return;}

    const double Fraction=FMath::Clamp(Campaign->GetClockRemainder()/FPaxCampaign::TickSeconds,0.,.999999);
    for(const auto& Ship:State.Ships)
    {
        if(Ship.SystemId!=FocusedSystemId || Ship.Hull<=0 || Ship.BattleId || Ship.TransitTicks
            || !Ship.bNavigationArrived || Ship.PlanetLandingCompleteTick<=State.Tick) {continue;}
        FVector Vessel;
        FPlanetAssaultSurface Surface;
        if(!GetShipWorldPosition(Ship.Id,Vessel) || !GetPlanetAssaultSurface(Ship.NavigationPlanetId,Vessel,Surface)) {continue;}

        const double RemainingTicks=double(Ship.PlanetLandingCompleteTick-State.Tick)-Fraction;
        const float RemainingSeconds=static_cast<float>(RemainingTicks*FPaxCampaign::TickSeconds);
        const double Progress=FMath::Clamp(1.-RemainingTicks/FPaxCampaign::PlanetLandingDurationTicks,0.,1.);
        const FVector Scale=FVector(.55,.16,.12)*FMath::Clamp(Surface.Radius/250.,.002,6.);
        FEffectSlot** Existing=ActiveLandings.FindByPredicate([&Ship](const FEffectSlot* Candidate)
        {
            return Candidate->LandingShipId==Ship.Id;
        });
        FEffectSlot* Slot=Existing ? *Existing
            : AddFeedbackEffect(EEffectKind::Engine,Vessel,Surface.Point,Scale,RemainingSeconds,true,false,0.f,Ship.Id);
        if(!Slot) {continue;}

        const FTransform Space=Pool->GetComponentTransform();
        const FVector From=Space.InverseTransformPosition(Vessel);
        const FVector To=Space.InverseTransformPosition(Surface.Point);
        const FTransform Pose((To-From).Rotation(),FMath::Lerp(From,To,Progress),Scale);
        if(!Slot->Transform.Equals(Pose,1.e-5))
        {
            Slot->Transform=Pose;
            Pool->UpdateInstanceTransform(Slot->PoolInstance,Pose,false,true,true);
        }
        Slot->Remaining=RemainingSeconds;
    }
}

void APaxCampaignVisualsActor::ObservePlanetAssaults()
{
    const auto& State=Campaign->GetCampaign()->GetState();
    const int32 FocusedSystemId=State.Setup.FreeTravelVersion==1 && Map && !Map->IsHidden() && SelectedBattleId==0
        ? Map->GetFocusedSystemId() : 0;
    RefreshPlanetLandings(FocusedSystemId);
    if(FocusedSystemId<=0) {return;}
    auto* Audio=UPaxGameAudioSubsystem::Get(this);
    for(const auto& Ship:State.Ships)
    {
        auto* Before=Observed.Find(Ship.Id);
        if(!Before || Ship.SystemId!=FocusedSystemId || Ship.BattleId || Ship.TransitTicks || Before->Hull<=0)
            continue;
        const bool bDestroyed=Ship.Hull<=0;
        if(!Ship.bNavigationArrived && !bDestroyed) {continue;}
        const bool bFired=Ship.PlanetFireReadyTick>Before->PlanetFireReady && Ship.PlanetFireReadyTick>State.Tick;
        const bool bManualBombardment=State.Setup.RangeTacticsVersion==1 && Ship.PlanetFireReadyTick>State.Tick;
        const bool bCounterfire=(Ship.bSiegeOrder || Ship.PlanetLandingCompleteTick>State.Tick
            || (bDestroyed && Before->bSiegingOrLanding) || bManualBombardment)
            && (Ship.Hull<Before->Hull || Ship.Shield<Before->Shield);
        if(!bFired && !bCounterfire) {continue;}
        const int32 PlanetId=bDestroyed ? Before->AssaultPlanetId : Ship.NavigationPlanetId;
        FVector Vessel;
        FPlanetAssaultSurface Surface;
        if(!GetShipWorldPosition(Ship.Id,Vessel) || !GetPlanetAssaultSurface(PlanetId,Vessel,Surface)) {continue;}
        const double Unit=FMath::Clamp(Surface.Radius/250.,.002,6.);
        if(bFired)
        {
            AddFeedbackEffect(EEffectKind::Torpedo,Vessel,Surface.Point,FVector(.85,.14,.14)*Unit,.45f,true);
            if(Audio) {Audio->SubmitCombatCue(EPaxAudioCue::FireTorpedo,TEXT("OrbitalFire"),Ship.Id);}
            Before->PlanetFireReady=Ship.PlanetFireReadyTick;
        }
        if(bCounterfire)
        {
            // Protection and reflection belong to the whole colony. The pulse
            // marks its surface source without inventing a firing structure.
            const FVector Origin=Surface.Point+Surface.Outward*Surface.Radius*.025;
            const double Distance=FVector::Dist(Vessel,Origin);
            AddFeedbackEffect(EEffectKind::Energy,Origin,Origin+Surface.Outward,FVector(.30,.21,.21)*Unit,.32f,false,true);
            AddFeedbackEffect(EEffectKind::Energy,Origin,Vessel,FVector(Distance/100.,.13*Unit,.13*Unit),.21f);
            if(bDestroyed)
            {
                AddFeedbackImpact({EEffectKind::Explosion,Vessel,Surface.Radius*.13,EPaxSharedCombatKind::Explosion,
                    Ship.Id,Ship.Shield<Before->Shield});
                if(Audio) {Audio->SubmitCombatCue(EPaxAudioCue::ShipExplosion,TEXT("CombatDeath"),Ship.Id);}
            }
            else
            {
                AddFeedbackEffect(Ship.Shield<Before->Shield?EEffectKind::Shield:EEffectKind::Hull,
                    Vessel,Vessel+Surface.Outward,FVector(.9,.17,.17)*Unit,.24f,false,true);
            }
            Before->Hull=Ship.Hull;
            Before->Shield=Ship.Shield;
        }
    }
}
