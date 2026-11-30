#include "PaxSectorSurvivalVisuals.h"
#include "PaxSectorSurvivalAssets.h"
#include "PaxSurvivalShipPresentation.h"
#include "PaxSharedCombatPresentation.h"
#include "PaxShipVisualCatalog.h"
#include "PaxSectorSurvivalGameState.h"
#include "PaxSectorSurvivalPlayerController.h"
#include "PaxSectorSurvivalPawn.h"
#include "PaxMaterialLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "PaxGameAudioSubsystem.h"
#include "PaxGameUserSettings.h"
#include "FPaxSectorSurvival.h"
#include "Components/SceneComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Camera/CameraComponent.h"
#include "Misc/PackageName.h"
#include "Sound/SoundBase.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimSequence.h"
#include "Engine/SkeletalMesh.h"

namespace
{
void SetPool(UInstancedStaticMeshComponent* Pool,const TArray<FTransform>& Instances)
{
    // Reuse the component and occupied slots; no per-entity Actor lifecycle.
    const int32 Previous=Pool->GetInstanceCount(),Wanted=Instances.Num();
    for(int32 Index=Previous-1;Index>=Wanted;--Index)Pool->RemoveInstance(Index);
    for(int32 Index=0;Index<Wanted;++Index)
    {
        if(Index<Previous)Pool->UpdateInstanceTransform(Index,Instances[Index],false,false,true);
        else Pool->AddInstance(Instances[Index],false);
    }
    if(Wanted||Previous)Pool->MarkRenderStateDirty();
}
double Extent(const UInstancedStaticMeshComponent* Pool)
{return Pool->GetStaticMesh()?FMath::Max(1.,double(Pool->GetStaticMesh()->GetBounds().BoxExtent.GetMax())):1.;}
}

APaxSectorSurvivalVisuals::APaxSectorSurvivalVisuals()
{
    PrimaryActorTick.bCanEverTick=true;bReplicates=true;bAlwaysRelevant=true;SetReplicateMovement(false);
    auto* Root=CreateDefaultSubobject<USceneComponent>(TEXT("SurvivalStage"));SetRootComponent(Root);
    const auto Pool=[this,Root](const FString& Name)
    {
        auto* C=CreateDefaultSubobject<UInstancedStaticMeshComponent>(*Name);C->SetupAttachment(Root);
        C->SetMobility(EComponentMobility::Movable);C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetCanEverAffectNavigation(false);C->SetGenerateOverlapEvents(false);return C;
    };
    for(int32 Id=1;Id<=7;++Id)
    {
        EnemyPools.Add(Pool(FString::Printf(TEXT("SurvivalEnemies%d"),Id)));
        auto* Hit=Pool(FString::Printf(TEXT("SurvivalEnemyHitBodies%d"),Id));Hit->SetCastShadow(false);EnemyHitPools.Add(Hit);
    }
    SpawnWarnings=Pool(TEXT("SurvivalSpawnWarnings"));SpawnWarnings->SetCastShadow(false);
    AttackWarnings=Pool(TEXT("SurvivalBossAttackWarnings"));AttackWarnings->SetCastShadow(false);
    HostileRims=Pool(TEXT("SurvivalHostileRims"));HostileRims->SetCastShadow(false);
    for(int32 Id=0;Id<=15;++Id){auto* C=Pool(FString::Printf(TEXT("SurvivalProjectiles%d"),Id));C->SetCastShadow(false);ProjectilePools.Add(C);}
    LootPool=Pool(TEXT("SurvivalLoot"));LootPool->SetCastShadow(false);
    FlashPool=Pool(TEXT("SurvivalHitFlashes"));FlashPool->SetCastShadow(false);
    for(int32 Id=1;Id<=6;++Id)PropPools.Add(Pool(FString::Printf(TEXT("SurvivalProps%d"),Id)));
    DeckLines=Pool(TEXT("SurvivalDeckLines"));DeckLines->SetCastShadow(false);
    BoundaryLines=Pool(TEXT("SurvivalBoundaryLines"));BoundaryLines->SetCastShadow(false);
    BeamPaths=Pool(TEXT("SurvivalBeamPaths"));BeamPaths->SetCastShadow(false);
    ArcPaths=Pool(TEXT("SurvivalArcPaths"));ArcPaths->SetCastShadow(false);
    WeaponPaths.Reserve(64);BeamInstances.Reserve(64);ArcInstances.Reserve(192);ArcChains.Reserve(8);AttackWarningInstances.Reserve(144);
    Floor=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SurvivalArenaFloor"));Floor->SetupAttachment(Root);
    Floor->SetCollisionEnabled(ECollisionEnabled::NoCollision);Floor->SetCastShadow(false);
    OutsideBackdrop=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SurvivalOutsideBackdrop"));OutsideBackdrop->SetupAttachment(Root);
    OutsideBackdrop->SetCollisionEnabled(ECollisionEnabled::NoCollision);OutsideBackdrop->SetCastShadow(false);
    OutsideBackdrop->SetCanEverAffectNavigation(false);
    auto* Key=CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("SurvivalKey"));Key->SetupAttachment(Root);
    Key->SetIntensity(3.5f);Key->SetLightColor(FLinearColor(.86f,.94f,1.f));Key->SetRelativeRotation(FRotator(-65,-25,0));Key->SetCastShadows(false);Key->SetForwardShadingPriority(1);
    auto* Fill=CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("SurvivalFill"));Fill->SetupAttachment(Root);
    Fill->SetIntensity(.65f);Fill->SetLightColor(FLinearColor(.35f,.58f,1.f));Fill->SetRelativeRotation(FRotator(-35,150,0));Fill->SetCastShadows(false);Fill->SetForwardShadingPriority(0);
}
void APaxSectorSurvivalVisuals::BeginPlay()
{Super::BeginPlay();if(GetNetMode()!=NM_DedicatedServer)LoadAssets();else SetActorTickEnabled(false);}
void APaxSectorSurvivalVisuals::LoadAssets()
{
    RigidDebris.LoadOptionalMeshes(*this);
    auto* Sphere=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    for(int32 Index=0;Index<EnemyPools.Num();++Index)
    {
        FPaxHullVisualRecipe Recipe;UStaticMesh* Mesh=nullptr;
        const int32 HullId=FPaxSurvivalShipPresentation::EnemyHullId(Index+1);
        const auto* Hull=FPaxCampaignCatalog::Hull(HullId);
        const int32 Style=Hull&&Hull->RaceKey=="organisch"?1:Hull&&Hull->RaceKey=="kristallin"?2:0;
        EnemyDebrisFactions[Index]=Style;
        if(FPaxShipVisualCatalog::GetHull(HullId,Recipe)&&FPackageName::DoesPackageExist(FSoftObjectPath(Recipe.AssetPath).GetLongPackageName()))
            Mesh=LoadObject<UStaticMesh>(nullptr,*Recipe.AssetPath);
        EnemyPools[Index]->SetStaticMesh(Mesh?Mesh:Cast<UStaticMesh>(PaxSectorSurvivalAssets::EnemyMesh(Index+1).TryLoad()));
        if(Mesh)
        {
            auto* Material=UPaxMaterialLibrary::CreateHullInstance(this,FLinearColor(.18f,.065f,.045f),FLinearColor(1.f,.16f,.08f),Style);
            if(Material){Material->SetScalarParameterValue(TEXT("Metallic"),.25f);Material->SetScalarParameterValue(TEXT("Roughness"),1.45f);Material->SetScalarParameterValue(TEXT("AccentStrength"),1.25f);}
            for(int32 Slot=0;Slot<Mesh->GetStaticMaterials().Num();++Slot)EnemyPools[Index]->SetMaterial(Slot,Material);
        }
        EnemyHitPools[Index]->SetStaticMesh(EnemyPools[Index]->GetStaticMesh());
        for(int32 Slot=0;Slot<EnemyHitPools[Index]->GetNumMaterials();++Slot)EnemyHitPools[Index]->SetMaterial(Slot,UPaxMaterialLibrary::CreateStarInstance(this,FLinearColor::White,1.8f));
    }
    // Rigged enemies animate in bounded pools on this Actor; the ISM pool above
    // stays as the fallback whenever a skeletal mesh or clip is unavailable.
    EnemySkeletonMeshes.SetNum(8);EnemyIdle.SetNum(8);EnemyMove.SetNum(8);EnemyAttack.SetNum(8);EnemyHit.SetNum(8);EnemyDeath.SetNum(8);
    for(int32 Id=1;Id<=7;++Id)
    {
        EnemySkeletonMeshes[Id]=Cast<USkeletalMesh>(PaxSectorSurvivalAssets::EnemySkeletalMesh(Id).TryLoad());
        EnemyIdle[Id]=Cast<UAnimSequence>(PaxSectorSurvivalAssets::EnemyClip(Id,TEXT("Idle")).TryLoad());
        EnemyMove[Id]=Cast<UAnimSequence>(PaxSectorSurvivalAssets::EnemyClip(Id,TEXT("Move")).TryLoad());
        EnemyAttack[Id]=Cast<UAnimSequence>(PaxSectorSurvivalAssets::EnemyClip(Id,TEXT("Attack")).TryLoad());
        EnemyHit[Id]=Cast<UAnimSequence>(PaxSectorSurvivalAssets::EnemyClip(Id,TEXT("Hit")).TryLoad());
        EnemyDeath[Id]=Cast<UAnimSequence>(PaxSectorSurvivalAssets::EnemyClip(Id,TEXT("Death")).TryLoad());
    }
    AmbientDust=Cast<UNiagaraSystem>(PaxSectorSurvivalAssets::AmbientDustEffect().TryLoad());
    if(AmbientDust&&GetRootComponent())
        if(auto* Dust=UNiagaraFunctionLibrary::SpawnSystemAttached(AmbientDust,GetRootComponent(),NAME_None,FVector(0,0,140),FRotator::ZeroRotator,EAttachLocation::KeepRelativeOffset,false))
            Dust->SetWorldScale3D(FVector(26.));
    for(int32 Id=0;Id<ProjectilePools.Num();++Id)
    {
        auto* Pool=ProjectilePools[Id].Get();Pool->SetStaticMesh(Sphere);
        Pool->SetMaterial(0,UPaxMaterialLibrary::CreateStarInstance(this,Id==0?FLinearColor(1.f,.17f,.1f):FPaxSharedCombatPresentation::Style(FPaxSurvivalShipPresentation::WeaponKind(Id)).Color,2.f));
    }
    LootPool->SetStaticMesh(Sphere);LootPool->SetMaterial(0,UPaxMaterialLibrary::CreateStarInstance(this,FLinearColor(.15f,.95f,.75f),1.4f));
    FlashPool->SetStaticMesh(Sphere);FlashPool->SetMaterial(0,UPaxMaterialLibrary::CreateStarInstance(this,FLinearColor::White,2.f));
    Floor->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Plane.Plane")));
    Floor->SetRelativeScale3D(FVector(163.84,122.88,1));Floor->SetRelativeLocation(FVector(0,0,-12));
    Floor->SetMaterial(0,UPaxMaterialLibrary::CreateStarInstance(this,FLinearColor(.006f,.010f,.026f),1.f));
    // This is scenery below the exact physical play floor. It is deliberately
    // darker, so a safety rim or shared-camera zoom never implies more arena.
    OutsideBackdrop->SetStaticMesh(Floor->GetStaticMesh());OutsideBackdrop->SetRelativeLocation(FVector(0,0,-32));
    OutsideBackdrop->SetRelativeScale3D(FVector(1200.,1200.,1.));
    OutsideBackdrop->SetMaterial(0,UPaxMaterialLibrary::CreateStarInstance(this,FLinearColor(.001f,.002f,.006f),1.f));
    auto* Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    BeamPaths->SetStaticMesh(Cube);ArcPaths->SetStaticMesh(Cube);
    const auto Energy=FPaxSharedCombatPresentation::Style(EPaxSharedCombatKind::Energy);
    BeamPaths->SetMaterial(0,UPaxMaterialLibrary::CreateStarInstance(this,Energy.Color,1.4f));
    ArcPaths->SetMaterial(0,UPaxMaterialLibrary::CreateStarInstance(this,Energy.Color,1.35f));
    SpawnWarnings->SetStaticMesh(Cube);SpawnWarnings->SetMaterial(0,UPaxMaterialLibrary::CreateStarInstance(this,FLinearColor(1.f,.10f,.065f),1.4f));
    AttackWarnings->SetStaticMesh(Cube);AttackWarnings->SetMaterial(0,UPaxMaterialLibrary::CreateStarInstance(this,FLinearColor(1.f,.25f,.045f),2.f));
    HostileRims->SetStaticMesh(Cube);HostileRims->SetMaterial(0,UPaxMaterialLibrary::CreateStarInstance(this,FLinearColor(.80f,.07f,.03f),1.1f));
    DeckLines->SetStaticMesh(Cube);BoundaryLines->SetStaticMesh(Cube);
    DeckLines->SetMaterial(0,UPaxMaterialLibrary::CreateStarInstance(this,FLinearColor(.014f,.032f,.064f),1.f));
    BoundaryLines->SetMaterial(0,UPaxMaterialLibrary::CreateStarInstance(this,FLinearColor(.045f,.28f,.42f),1.f));
    TArray<FTransform> Grid,Edges;
    for(int32 X=-8000;X<=8000;X+=1000)Grid.Add(FTransform(FRotator::ZeroRotator,FVector(X,0,-10),FVector(.025,122.88,.01)));
    for(int32 Y=-6000;Y<=6000;Y+=1000)Grid.Add(FTransform(FRotator::ZeroRotator,FVector(0,Y,-10),FVector(163.84,.025,.01)));
    for(double Sign:{-1.,1.})
    {
        Edges.Add(FTransform(FRotator::ZeroRotator,FVector(Sign*8192.,0,-8),FVector(.12,122.88,.025)));
        Edges.Add(FTransform(FRotator::ZeroRotator,FVector(0,Sign*6144.,-8),FVector(163.84,.12,.025)));
    }
    SetPool(DeckLines,Grid);SetPool(BoundaryLines,Edges);
    for(int32 Index=0;Index<PropPools.Num();++Index)
    {
        auto* Pool=PropPools[Index].Get();Pool->SetStaticMesh(Cast<UStaticMesh>(PaxSectorSurvivalAssets::PropMesh(Index+1).TryLoad()));
        TArray<FTransform> Instances;
        for(int32 Corner=0;Corner<4;++Corner)
        {const double X=(Corner&1?1.:-1.)*(7400.-Index*330.);const double Y=(Corner&2?1.:-1.)*(5300.-Index*90.);
         Instances.Add(FTransform(FRotator(0,Corner*90.+Index*15.,0),FVector(X,Y,0),FVector(1.)));}
        SetPool(Pool,Instances);
    }
    FireSounds.SetNum(16);HitSounds.SetNum(16);FireEffects.SetNum(16);HitEffects.SetNum(16);
    MuzzleDetailEffects.SetNum(16);ImpactDetailEffects.SetNum(16);DeathEffects.SetNum(16);TrailEffects.SetNum(16);
    for(int32 Id=1;Id<=15;++Id)
    {
        FireSounds[Id]=Cast<USoundBase>(PaxSectorSurvivalAssets::FireSound(Id).TryLoad());
        HitSounds[Id]=Cast<USoundBase>(PaxSectorSurvivalAssets::HitSound(Id).TryLoad());
        FireEffects[Id]=Cast<UNiagaraSystem>(PaxSectorSurvivalAssets::FireEffect(Id).TryLoad());
        HitEffects[Id]=Cast<UNiagaraSystem>(PaxSectorSurvivalAssets::HitEffect(Id).TryLoad());
        MuzzleDetailEffects[Id]=Cast<UNiagaraSystem>(PaxSectorSurvivalAssets::MuzzleDetailEffect(Id).TryLoad());
        ImpactDetailEffects[Id]=Cast<UNiagaraSystem>(PaxSectorSurvivalAssets::ImpactDetailEffect(Id).TryLoad());
        DeathEffects[Id]=Cast<UNiagaraSystem>(PaxSectorSurvivalAssets::DeathEffect(Id).TryLoad());
        TrailEffects[Id]=Cast<UNiagaraSystem>(PaxSectorSurvivalAssets::TrailEffect(Id).TryLoad());
    }
    ShieldEffect=Cast<UNiagaraSystem>(PaxSectorSurvivalAssets::ShieldEffect().TryLoad());
    TracerEffect=Cast<UNiagaraSystem>(PaxSectorSurvivalAssets::TracerEffect().TryLoad());
}
void APaxSectorSurvivalVisuals::UpdateBoundaryPresentation()
{
    auto* Instance=GetGameInstance();auto* Local=Instance?Instance->GetFirstGamePlayer():nullptr;
    auto* PC=Local?Cast<APaxSectorSurvivalPlayerController>(Local->PlayerController.Get()):nullptr;
    const auto* Pawn=PC?Cast<APaxSectorSurvivalPawn>(PC->GetPawn()):nullptr;
    if(!Pawn)return;
    int32 Width=0,Height=0;PC->GetViewportSize(Width,Height);
    const double Stroke=FMath::Clamp(double(Pawn->GetSurvivalCamera()->OrthoWidth)/FMath::Max(1,Width)*1.6,12.,90.);
    if(FMath::Abs(Stroke-PresentedBoundaryWidth)<.25)return;
    PresentedBoundaryWidth=Stroke;
    TArray<FTransform> Edges;Edges.Reserve(4);
    for(double Sign:{-1.,1.})
    {
        Edges.Add(FTransform(FRotator::ZeroRotator,FVector(Sign*8192.,0,-8),FVector(Stroke/100.,122.88,.025)));
        Edges.Add(FTransform(FRotator::ZeroRotator,FVector(0,Sign*6144.,-8),FVector(163.84,Stroke/100.,.025)));
    }
    SetPool(BoundaryLines,Edges);
}
USkeletalMeshComponent* APaxSectorSurvivalVisuals::AcquireEnemySkeleton(int32 Type,int32 EnemyId)
{
    if(!EnemySkeletonMeshes.IsValidIndex(Type)||!EnemySkeletonMeshes[Type])return nullptr;
    const int32 Count=7*SkinnedEnemySlots;
    if(EnemySkeletons.Num()<Count)EnemySkeletons.SetNum(Count);
    if(EnemyAnimStates.Num()<Count)EnemyAnimStates.SetNumZeroed(Count);
    if(const int32* Existing=EnemySkeletonSlots.Find(EnemyId))
        return Existing&&EnemySkeletons.IsValidIndex(*Existing)?EnemySkeletons[*Existing].Get():nullptr;
    const int32 Base=(Type-1)*SkinnedEnemySlots;
    for(int32 Offset=0;Offset<SkinnedEnemySlots;++Offset)
    {
        const int32 Slot=Base+Offset;
        if(EnemySkeletonSlots.FindKey(Slot))continue;
        bool bDying=false;for(const auto& Death:EnemyDeathPoses)if(Death.Slot==Slot){bDying=true;break;}
        if(bDying)continue;
        auto* Component=EnemySkeletons[Slot].Get();
        if(!Component)
        {
            Component=NewObject<USkeletalMeshComponent>(this);
            Component->SetupAttachment(GetRootComponent());
            Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Component->SetCanEverAffectNavigation(false);Component->SetGenerateOverlapEvents(false);
            Component->SetCastShadow(false);Component->SetReceivesDecals(false);
            Component->RegisterComponent();
            for(int32 Material=0;Material<Component->GetNumMaterials();++Material)
                Component->SetMaterial(Material,EnemyPools[Type-1]->GetMaterial(0));
            if(!SkeletalTypesLogged.Contains(Type))
            {
                SkeletalTypesLogged.Add(Type);
                UE_LOG(LogTemp,Display,TEXT("PaxSurvivalSkeletal type=%d mesh=%s idle=%s"),Type,
                    *GetNameSafe(EnemySkeletonMeshes[Type]),*GetNameSafe(EnemyIdle[Type]));
            }
            EnemySkeletons[Slot]=Component;
        }
        Component->SetSkeletalMeshAsset(EnemySkeletonMeshes[Type]);
        Component->SetVisibility(true);Component->SetComponentTickEnabled(true);
        EnemyAnimStates[Slot]=255;
        EnemySkeletonSlots.Add(EnemyId,Slot);
        return Component;
    }
    return nullptr;
}
void APaxSectorSurvivalVisuals::ReleaseEnemySkeleton(int32 Slot,bool bDeath)
{
    auto* Component=EnemySkeletons.IsValidIndex(Slot)?EnemySkeletons[Slot].Get():nullptr;
    if(!Component)return;
    const int32 Type=Slot/SkinnedEnemySlots+1;
    if(bDeath&&EnemyDeath.IsValidIndex(Type))
        if(auto* Clip=EnemyDeath[Type].Get())
        {
            EnemyAnimStates[Slot]=4;Component->PlayAnimation(Clip,false);
            EnemyDeathPoses.Add(FEnemyDeathPose{Slot,1.1f});return;
        }
    Component->Stop();Component->SetVisibility(false);Component->SetComponentTickEnabled(false);
}
void APaxSectorSurvivalVisuals::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);if(!GetWorld())return;
    const auto* State=GetWorld()->GetGameState<APaxSectorSurvivalGameState>();if(!State)return;
    UpdateBoundaryPresentation();
    if(PresentedRunGeneration!=State->RunGeneration)
    {PresentedRunGeneration=State->RunGeneration;LastEventSequence=0;SmoothedEnemies.Reset();SmoothedProjectiles.Reset();EnemyFacing.Reset();EnemyHitSeconds.Reset();EnemyAttackSeconds.Reset();
     RigidDebris.Clear();PreviousEnemyDefinitions.Reset();
     for(const TObjectPtr<USkeletalMeshComponent>& Component:EnemySkeletons)if(Component){Component->Stop();Component->SetVisibility(false);Component->SetComponentTickEnabled(false);}
     EnemySkeletonSlots.Reset();EnemyAnimStates.Reset();EnemyDeathPoses.Reset();FlashPool->ClearInstances();WeaponPaths.Reset();ArcChains.Reset();BeamPaths->ClearInstances();ArcPaths->ClearInstances();SpawnWarnings->ClearInstances();AttackWarnings->ClearInstances();HostileRims->ClearInstances();for(const auto& Pool:EnemyHitPools)Pool->ClearInstances();HitStopFrames=0;NextHitStopSeconds=0.;}
    for(auto It=EnemyHitSeconds.CreateIterator();It;++It){It.Value()-=FMath::Max(0.f,DeltaSeconds);if(It.Value()<=0.f)It.RemoveCurrent();}
    for(auto It=EnemyAttackSeconds.CreateIterator();It;++It){It.Value()-=FMath::Max(0.f,DeltaSeconds);if(It.Value()<=0.f)It.RemoveCurrent();}
    for(auto It=EnemyDeathPoses.CreateIterator();It;++It)
    {
        It->Remaining-=FMath::Max(0.f,DeltaSeconds);if(It->Remaining>0.f)continue;
        if(EnemySkeletons.IsValidIndex(It->Slot))
            if(auto* Component=EnemySkeletons[It->Slot].Get())
            {Component->Stop();Component->SetVisibility(false);Component->SetComponentTickEnabled(false);}
        It.RemoveCurrent();
    }
    if(State->Phase!=EPaxSurvivalNetPhase::Wave)EnemyHitSeconds.Reset();
    if(State->Phase!=EPaxSurvivalNetPhase::Wave){EnemyAttackSeconds.Reset();EnemyDeathPoses.Reset();}
    RigidDebris.Advance(DeltaSeconds);
    PresentEvents(*State);
    UpdateWeaponPaths(DeltaSeconds,*State);
    UpdateSpawnWarnings(*State);
    UpdateAttackWarnings(*State);
    const bool bHeld=HitStopFrames>0;if(bHeld)--HitStopFrames;
    // Bounded per-frame trail budget keeps heavy rounds readable without a plume storm.
    TrailBudget=2;
    TArray<FTransform> Enemies[7],Hits[7],Projectiles[16],Loot,Rims;
    Rims.Reserve(FMath::Min(State->Enemies.Num(),int32(FPaxSectorSurvival::EnemyCap))*12);
    TSet<int32> LiveEnemies,LiveProjectiles;
    const bool bTrackDebrisVictims=RigidDebris.HasMeshes();
    PreviousEnemyDefinitions.Reset();
    const float Alpha=bHeld?0.f:FMath::Clamp(DeltaSeconds*24.f,0.f,1.f);
    for(const auto& Enemy:State->Enemies)
    {
        if(Enemy.DefinitionId<1||Enemy.DefinitionId>7||Enemy.Health<=0)continue;
        const FVector Target=FVector(Enemy.Position);const auto* Definition=FPaxSurvivalCatalog::Enemy(Enemy.DefinitionId);
        if(!Definition)continue;
        if(bTrackDebrisVictims) { PreviousEnemyDefinitions.Add(Enemy.Id,Enemy.DefinitionId); }
        FVector* Existing=SmoothedEnemies.Find(Enemy.Id);const FVector Position=Existing?FMath::Lerp(*Existing,Target,Alpha):Target;
        const FVector Motion=Existing?Target-*Existing:FVector(1,0,0);SmoothedEnemies.Add(Enemy.Id,Position);LiveEnemies.Add(Enemy.Id);
        auto* Pool=EnemyPools[Enemy.DefinitionId-1].Get();const double Scale=Definition->Radius/Extent(Pool);
        float& Yaw=EnemyFacing.FindOrAdd(Enemy.Id);if(Motion.SizeSquared()>1.)Yaw=Motion.Rotation().Yaw;
        const double Beat=GetWorld()->GetTimeSeconds()*4.+Enemy.Id*.73;
        const FRotator Rotation(FMath::Sin(Beat)*1.5,Yaw,FMath::Cos(Beat)*2.5);
        const FBox MeshBounds=Pool->GetStaticMesh()?Pool->GetStaticMesh()->GetBoundingBox():FBox(FVector(-1),FVector(1));
        const double Altitude=FMath::Max(35.,MeshBounds.GetExtent().Z*Scale+12.)+FMath::Sin(Beat)*5.;
        const FVector Center=Position+FVector(0,0,Altitude)-Rotation.RotateVector(MeshBounds.GetCenter()*Scale);
        const FTransform Pose(Rotation,Center,FVector(Scale));
        if(auto* Skinned=AcquireEnemySkeleton(Enemy.DefinitionId,Enemy.Id))
        {
            const FBox SkinnedBounds=EnemySkeletonMeshes[Enemy.DefinitionId]->GetBounds().GetBox();
            const double SkinnedScale=Definition->Radius/FMath::Max(1.,double(SkinnedBounds.GetExtent().GetMax()));
            const double SkinnedAltitude=FMath::Max(35.,SkinnedBounds.GetExtent().Z*SkinnedScale+12.)+FMath::Sin(Beat)*5.;
            Skinned->SetWorldLocationAndRotation(Position+FVector(0,0,SkinnedAltitude)-Rotation.RotateVector(SkinnedBounds.GetCenter()*SkinnedScale),Rotation);
            Skinned->SetWorldScale3D(FVector(SkinnedScale));
            const int32 Slot=EnemySkeletonSlots.FindRef(Enemy.Id);
            const bool bBossTelegraph=Enemy.DefinitionId==6&&Enemy.AttackWindupTicks>0;
            const uint8 Wanted=EnemyHitSeconds.Contains(Enemy.Id)?3:(bBossTelegraph||EnemyAttackSeconds.FindRef(Enemy.Id)>0.f)?2:Motion.SizeSquared()>1.?1:0;
            if(EnemyAnimStates.IsValidIndex(Slot)&&EnemyAnimStates[Slot]!=Wanted)
            {
                EnemyAnimStates[Slot]=Wanted;
                auto* Clip=Wanted==3?EnemyHit[Enemy.DefinitionId].Get():Wanted==2?EnemyAttack[Enemy.DefinitionId].Get():Wanted==1?EnemyMove[Enemy.DefinitionId].Get():EnemyIdle[Enemy.DefinitionId].Get();
                if(Clip)Skinned->PlayAnimation(Clip,true);
            }
        }
        else Enemies[Enemy.DefinitionId-1].Add(Pose);
        if(EnemyHitSeconds.Contains(Enemy.Id))
        {auto Flash=Pose;Flash.AddToTranslation(FVector(0,0,2.));Hits[Enemy.DefinitionId-1].Add(Flash);}
        // A stable hostile perimeter survives the momentary white hit flash.
        // Radius follows the actual authoritative enemy radius, not hull length.
        if(State->Phase==EPaxSurvivalNetPhase::Wave&&Rims.Num()<FPaxSectorSurvival::EnemyCap*12)
            for(int32 Segment=0;Segment<12;++Segment)
            {
                const double A=Segment*2.*UE_PI/12.,B=(Segment+1)*2.*UE_PI/12.,Radius=Definition->Radius*1.05;
                const FVector From=Position+FVector(FMath::Cos(A)*Radius,FMath::Sin(A)*Radius,5.),To=Position+FVector(FMath::Cos(B)*Radius,FMath::Sin(B)*Radius,5.);
                const FVector Delta=To-From;Rims.Add(FTransform(Delta.Rotation(),(From+To)*.5,FVector(Delta.Size()/100.,.075,.02)));
            }
    }
    for(const auto& Projectile:State->Projectiles)
    {
        const int32 Pool=Projectile.bHostile?0:FMath::Clamp(Projectile.DefinitionId,1,15);
        const FVector Target=FVector(Projectile.Position);FVector* Existing=SmoothedProjectiles.Find(Projectile.Id);
        const FVector Position=Existing?FMath::Lerp(*Existing,Target,Alpha):Target;
        SmoothedProjectiles.Add(Projectile.Id,Position);LiveProjectiles.Add(Projectile.Id);
        const auto* Definition=Projectile.bHostile?nullptr:FPaxSurvivalCatalog::Weapon(Projectile.DefinitionId);
        const bool bHeavy=Definition&&(Definition->Pattern==EPaxSurvivalWeaponPattern::Torpedo||Definition->Pattern==EPaxSurvivalWeaponPattern::Plasma);
        const bool bArea=Definition&&(Definition->Pattern==EPaxSurvivalWeaponPattern::Mine||Definition->Pattern==EPaxSurvivalWeaponPattern::Well);
        // Collision forgiveness is not a projectile's visible thickness.
        const double Radius=bArea?FMath::Clamp(Projectile.Radius,40,110):bHeavy?FMath::Clamp(Projectile.Radius,35,60):FMath::Clamp(Projectile.Radius,12,24);
        const double Scale=Radius/Extent(ProjectilePools[Pool]);
        FVector Shape(Scale*1.7,Scale*.65,Scale*.65);
        if(!Projectile.bHostile)if(const auto* Weapon=FPaxSurvivalCatalog::Weapon(Projectile.DefinitionId))
            if(Weapon->Pattern==EPaxSurvivalWeaponPattern::Mine||Weapon->Pattern==EPaxSurvivalWeaponPattern::Well)Shape=FVector(Scale,Scale,Scale*.3);
        Projectiles[Pool].Add(FTransform(FVector(Projectile.Velocity).Rotation(),Position,Shape));
        if(!Projectile.bHostile&&bHeavy&&TrailBudget>0&&TrailEffects.IsValidIndex(Projectile.DefinitionId))
            if(auto* TrailSystem=TrailEffects[Projectile.DefinitionId].Get())
            {
                if(auto* Trail=UNiagaraFunctionLibrary::SpawnSystemAtLocation(this,TrailSystem,Position,
                    FVector(Projectile.Velocity).Rotation(),FVector(1.),true,true,ENCPoolMethod::AutoRelease,true))
                {Trail->SetVariableVec3(TEXT("User.End"),Position);}
                --TrailBudget;
            }
    }
    for(auto It=EnemySkeletonSlots.CreateIterator();It;++It)
        if(!LiveEnemies.Contains(It.Key())){ReleaseEnemySkeleton(It.Value(),State->Phase==EPaxSurvivalNetPhase::Wave);It.RemoveCurrent();}
    for(auto It=SmoothedEnemies.CreateIterator();It;++It)if(!LiveEnemies.Contains(It.Key()))It.RemoveCurrent();
    for(auto It=EnemyFacing.CreateIterator();It;++It)if(!LiveEnemies.Contains(It.Key()))It.RemoveCurrent();
    for(auto It=SmoothedProjectiles.CreateIterator();It;++It)if(!LiveProjectiles.Contains(It.Key()))It.RemoveCurrent();
    for(int32 Index=0;Index<7;++Index){SetPool(EnemyPools[Index],Enemies[Index]);SetPool(EnemyHitPools[Index],Hits[Index]);}
    if(!Rims.IsEmpty()||HostileRims->GetInstanceCount()>0)SetPool(HostileRims,Rims);
    for(int32 Index=0;Index<16;++Index)SetPool(ProjectilePools[Index],Projectiles[Index]);
    for(const auto& Pickup:State->Loot)Loot.Add(FTransform(FRotator::ZeroRotator,FVector(Pickup.Position),FVector(.35,.35,.16)));
    SetPool(LootPool,Loot);
    FlashSeconds-=DeltaSeconds;if(FlashSeconds<=0.f&&FlashPool->GetInstanceCount()>0)FlashPool->ClearInstances();
}
void APaxSectorSurvivalVisuals::PresentEvents(const APaxSectorSurvivalGameState& State)
{
    auto* PC=GetWorld()?Cast<APaxSectorSurvivalPlayerController>(GetWorld()->GetFirstPlayerController()):nullptr;
    auto* Pawn=PC?Cast<APaxSectorSurvivalPawn>(PC->GetPawn()):nullptr;
    const FVector ViewOrigin=Pawn?Pawn->GetActorLocation():FVector::ZeroVector;
    const auto* Settings=UPaxGameUserSettings::GetPaxSettings();
    auto* SharedAudio=UPaxGameAudioSubsystem::Get(this);
    const float Gain=Settings?UPaxGameAudioSubsystem::DbToLinear(Settings->GetAudioGainDb(EPaxAudioBus::Master)+Settings->GetAudioGainDb(EPaxAudioBus::SFX)):1.f;
    int32 EffectBudget=20,FireVoices=3,HitVoices=4;
    for(const auto& Event:State.Events)
    {
        if(Event.ServerTick>State.ServerTick)continue;
        if(Event.Sequence<=LastEventSequence)continue;LastEventSequence=Event.Sequence;
        // Late joiners do not replay an old wall of effects and sounds.
        if(Event.ServerTick+15<State.ServerTick||FVector::DistSquared(ViewOrigin,FVector(Event.Position))>FMath::Square(5500.))continue;
        const auto Kind=static_cast<EPaxSurvivalEventKind>(Event.Kind);
        const bool bShot=Kind==EPaxSurvivalEventKind::Shot,bHit=Kind==EPaxSurvivalEventKind::Hit||Kind==EPaxSurvivalEventKind::Kill;
        if(Kind==EPaxSurvivalEventKind::AbilityActivated)
        {
            const int32 AbilityId=FMath::Clamp(Event.DefinitionId,1,3);
            const FLinearColor Tint=AbilityId==1?FLinearColor(.20f,.78f,1.f):AbilityId==2
                ?FLinearColor(.28f,1.f,.54f):FLinearColor(.76f,.39f,1.f);
            const FVector Start=FVector(Event.Position),End=FVector(Event.OtherPosition);
            if(AbilityId==3)
            {
                AddWeaponPath(Start,End,false,Event.Sequence,.32f);
                if(TracerEffect&&EffectBudget>0)
                    if(auto* Lance=UNiagaraFunctionLibrary::SpawnSystemAtLocation(this,TracerEffect,Start,(End-Start).Rotation(),FVector(1.),true,true,ENCPoolMethod::AutoRelease,true))
                    {Lance->SetVariableLinearColor(TEXT("User.Color"),Tint);Lance->SetVariableVec3(TEXT("User.Start"),Start);Lance->SetVariableVec3(TEXT("User.End"),End);--EffectBudget;}
            }
            else
            {
                const double Radius=FVector::Dist2D(Start,End);
                for(int32 Ring=0;Ring<2;++Ring)
                {
                    const double R=Radius*(Ring==0?1.:.68);
                    for(int32 Segment=0;Segment<16;++Segment)
                    {
                        const double A=Segment*2.*UE_PI/16.,B=(Segment+1)*2.*UE_PI/16.;
                        const FVector From=Start+FVector(FMath::Cos(A)*R,FMath::Sin(A)*R,54.+Ring*7.);
                        const FVector To=Start+FVector(FMath::Cos(B)*R,FMath::Sin(B)*R,54.+Ring*7.);
                        AddWeaponPath(From,To,true,Event.Sequence+uint64(Ring*16+Segment),.46f);
                    }
                }
                if(ShieldEffect&&EffectBudget>0)
                    if(auto* Pulse=UNiagaraFunctionLibrary::SpawnSystemAtLocation(this,ShieldEffect,Start,FRotator::ZeroRotator,FVector(FMath::Clamp(Radius/260.,2.,12.)),true,true,ENCPoolMethod::AutoRelease,true))
                    {Pulse->SetVariableLinearColor(TEXT("User.Color"),Tint);Pulse->SetVariableVec3(TEXT("User.End"),End);--EffectBudget;}
            }
            if(SharedAudio&&Gain>.0001f)
                SharedAudio->PlayCue(AbilityId==1?EPaxAudioCue::ShieldImpact:AbilityId==2?EPaxAudioCue::FirePlasma:EPaxAudioCue::FireEnergy,
                    TEXT("CombatAbility"),Event.PlayerId);
            continue;
        }
        if(Kind==EPaxSurvivalEventKind::Kill)
        {
            // In a kill receipt DefinitionId is the weapon. The previous rendered
            // roster supplies the victim's species without changing replication.
            const int32 VictimType=PreviousEnemyDefinitions.FindRef(Event.EntityId);
            if(VictimType>=1&&VictimType<=UE_ARRAY_COUNT(EnemyDebrisFactions))
            {
                if(const auto* Victim=FPaxSurvivalCatalog::Enemy(VictimType))
                {
                    const double Radius=Victim->Radius;
                    const FVector Origin=FVector(Event.Position)+FVector(0.,0.,FMath::Max(35.,Radius*.42));
                    RigidDebris.Burst(EnemyDebrisFactions[VictimType-1],Origin,Radius,Event.Sequence);
                }
            }
        }
        const int32 Weapon=FMath::Clamp(Event.DefinitionId,1,15);
        if(Kind==EPaxSurvivalEventKind::Hit&&Event.EntityId>0)EnemyHitSeconds.Add(Event.EntityId,.09f);
        if(Kind==EPaxSurvivalEventKind::Shot&&Event.PlayerId<=0&&Event.EntityId>0)EnemyAttackSeconds.Add(Event.EntityId,.42f);
        const auto WeaponStyle=FPaxSharedCombatPresentation::Style(Event.PlayerId>0?FPaxSurvivalShipPresentation::WeaponKind(Weapon):EPaxSharedCombatKind::Energy);
        if(Event.PlayerId>0)
            if(const auto* Definition=FPaxSurvivalCatalog::Weapon(Event.DefinitionId))
            {
                if(bShot&&Definition->Pattern==EPaxSurvivalWeaponPattern::Beam)
                    AddWeaponPath(FVector(Event.Position),FVector(Event.OtherPosition),false,Event.Sequence);
                else if(Kind==EPaxSurvivalEventKind::Hit&&Definition->Pattern==EPaxSurvivalWeaponPattern::Arc)
                {
                    const int32 Key=Event.PlayerId*32+Event.DefinitionId;
                    const FArcChain* Previous=ArcChains.Find(Key);
                    const FVector Start=Previous&&Previous->Tick==Event.ServerTick?Previous->End:FVector(Event.OtherPosition);
                    AddWeaponPath(Start,FVector(Event.Position),true,Event.Sequence);
                    ArcChains.Add(Key,FArcChain{Event.ServerTick,FVector(Event.Position)});
                }
            }
        if(bShot||bHit)
        {
            if(EffectBudget>0)
            {
                const bool bShieldHit=bHit&&Event.EntityId==0&&State.FindPlayer(Event.PlayerId)&&State.FindPlayer(Event.PlayerId)->MaxShield>0;
                FVector Location(Event.Position);const FVector End(Event.OtherPosition);
                if(bShot&&Pawn&&Event.PlayerId==PC->GetLocalSurvivalPlayerId())
                {FTransform Muzzle;if(Pawn->GetWeaponMuzzle(Weapon,Muzzle))Location=Muzzle.GetLocation();}
                UNiagaraSystem* Effect=bShieldHit?ShieldEffect.Get():bShot?(FireEffects.IsValidIndex(Weapon)?FireEffects[Weapon].Get():nullptr):(HitEffects.IsValidIndex(Weapon)?HitEffects[Weapon].Get():nullptr);
                if(Effect)
                {
                    if(auto* Component=UNiagaraFunctionLibrary::SpawnSystemAtLocation(this,Effect,Location,(End-Location).Rotation(),FVector(1.),true,true,ENCPoolMethod::AutoRelease,true))
                    {Component->SetVariableLinearColor(TEXT("User.Color"),WeaponStyle.Color);Component->SetVariableVec3(TEXT("User.End"),End);}
                    --EffectBudget;
                }
                // Additive high-count layer: sparks, smoke, debris and a shockwave
                // behind the established one-shot. Never starves the base effect.
                const bool bKill=Kind==EPaxSurvivalEventKind::Kill;
                UNiagaraSystem* Detail=bShieldHit?nullptr:bKill
                    ?(DeathEffects.IsValidIndex(Weapon)?DeathEffects[Weapon].Get():nullptr)
                    :bShot?(MuzzleDetailEffects.IsValidIndex(Weapon)?MuzzleDetailEffects[Weapon].Get():nullptr)
                    :(ImpactDetailEffects.IsValidIndex(Weapon)?ImpactDetailEffects[Weapon].Get():nullptr);
                if(Detail&&EffectBudget>1)
                {
                    if(auto* Extra=UNiagaraFunctionLibrary::SpawnSystemAtLocation(this,Detail,Location,(End-Location).Rotation(),FVector(1.),true,true,ENCPoolMethod::AutoRelease,true))
                    {Extra->SetVariableLinearColor(TEXT("User.Color"),WeaponStyle.Color);Extra->SetVariableVec3(TEXT("User.End"),End);}
                    --EffectBudget;
                }
                if(bShot&&Event.PlayerId>0&&TracerEffect&&EffectBudget>0)
                    if(const auto* Definition=FPaxSurvivalCatalog::Weapon(Weapon))
                        if(Definition->Pattern==EPaxSurvivalWeaponPattern::Beam||Definition->Pattern==EPaxSurvivalWeaponPattern::Burst)
                        {
                            if(auto* Tracer=UNiagaraFunctionLibrary::SpawnSystemAtLocation(this,TracerEffect,FVector(Event.Position),(FVector(Event.OtherPosition)-FVector(Event.Position)).Rotation(),FVector(1.),true,true,ENCPoolMethod::AutoRelease,true))
                            {Tracer->SetVariableVec3(TEXT("User.Start"),FVector(Event.Position));Tracer->SetVariableVec3(TEXT("User.End"),FVector(Event.OtherPosition));}
                            --EffectBudget;
                        }
            }
            const auto& Sounds=bShot?FireSounds:HitSounds;int32& Voices=bShot?FireVoices:HitVoices;
            if(Voices>0&&Gain>.0001f)
            {
                const EPaxAudioCue Cue=bShot?WeaponStyle.Cue:Kind==EPaxSurvivalEventKind::Kill?EPaxAudioCue::ShipExplosion:EPaxAudioCue::HullImpact;
                if(SharedAudio)SharedAudio->PlayCue(Cue,bShot?TEXT("CombatFire"):TEXT("CombatImpact"),Event.EntityId>0?Event.EntityId:Event.PlayerId);
                else if(Sounds.IsValidIndex(Weapon)&&Sounds[Weapon])UGameplayStatics::PlaySoundAtLocation(this,Sounds[Weapon],FVector(Event.Position),Gain*(bShot?.65f:.8f),PaxSectorSurvivalAssets::PitchForEvent(int32(Event.Sequence)));
                --Voices;
            }
        }
        if(bHit)
        {
            FlashPool->AddInstance(FTransform(FRotator::ZeroRotator,FVector(Event.Position),FVector(Event.bHeavy?1.:.45)),false);FlashSeconds=.045f;
            if(FlashPool->GetInstanceCount()>24)FlashPool->RemoveInstance(0);
            if(Pawn&&Event.PlayerId==PC->GetLocalSurvivalPlayerId())
            {
                const double Now=GetWorld()->GetTimeSeconds();
                if(Now>=NextHitStopSeconds){HitStopFrames=Event.bHeavy?3:2;Pawn->AddHitStop(HitStopFrames);NextHitStopSeconds=Now+.1;}
                if(Event.bHeavy&&Event.EntityId==0)Pawn->AddHeavyImpact(12.f);
            }
        }
    }
}
void APaxSectorSurvivalVisuals::UpdateSpawnWarnings(const APaxSectorSurvivalGameState& State)
{
    TArray<FTransform> Lines;
    if(State.Phase==EPaxSurvivalNetPhase::Wave)
    {
        const int32 Count=FMath::Min(State.SpawnTelegraphs.Num(),int32(FPaxSectorSurvival::SpawnTelegraphCap));Lines.Reserve(Count*24);
        for(int32 Index=0;Index<Count;++Index)
        {
            const auto& Warning=State.SpawnTelegraphs[Index];
            const auto* Enemy=FPaxSurvivalCatalog::Enemy(Warning.DefinitionId);
            if(!Enemy||Warning.ArrivalTick<=State.ServerTick)continue;
            const double Remaining=FMath::Clamp(double(Warning.ArrivalTick-State.ServerTick)/FPaxSectorSurvival::SpawnTelegraphTicks,0.,1.);
            const double Radius=Enemy->Radius*(1.+Remaining*.3);const FVector Center=FVector(Warning.Position)+FVector(0,0,6.);
            for(int32 Segment=0;Segment<24;++Segment)
            {
                const double A=Segment*2.*UE_PI/24.,B=(Segment+1)*2.*UE_PI/24.;
                const FVector From=Center+FVector(FMath::Cos(A)*Radius,FMath::Sin(A)*Radius,0.),To=Center+FVector(FMath::Cos(B)*Radius,FMath::Sin(B)*Radius,0.);
                const FVector Delta=To-From;
                Lines.Add(FTransform(Delta.Rotation(),(From+To)*.5,FVector(Delta.Size()/100.,.075,.02)));
            }
        }
    }
    if(!Lines.IsEmpty()||SpawnWarnings->GetInstanceCount()>0)SetPool(SpawnWarnings,Lines);
}
void APaxSectorSurvivalVisuals::UpdateAttackWarnings(const APaxSectorSurvivalGameState& State)
{
    AttackWarningInstances.Reset();
    if(State.Phase==EPaxSurvivalNetPhase::Wave)
    {
        for(const auto& Enemy:State.Enemies)
        {
            if(Enemy.DefinitionId!=6||Enemy.AttackWindupTicks<=0)continue;
            const FVector Aim=FVector(Enemy.AttackDirection).GetSafeNormal2D();
            if(Aim.IsNearlyZero())continue;
            const double Pulse=.88+.12*FMath::Sin(double(State.ServerTick)*.48);
            const FVector Start=FVector(Enemy.Position)+FVector(0,0,48.);
            for(int32 Index=0;Index<3;++Index)
            {
                const double Spread=(Index-1)*.26;
                const FVector Direction=FVector(Aim.X-Aim.Y*Spread,Aim.Y+Aim.X*Spread,0.).GetSafeNormal();
                const FVector End=Start+Direction*4300.;
                const FVector Delta=End-Start;
                const double Width=(Index==1?20.:12.)*Pulse;
                AttackWarningInstances.Add(FTransform(Delta.Rotation(),(Start+End)*.5,
                    FVector(Delta.Size()/100.,Width/100.,.025)));
            }
        }
    }
    SetPool(AttackWarnings,AttackWarningInstances);
}
void APaxSectorSurvivalVisuals::AddWeaponPath(FVector Start,FVector End,bool bArc,uint64 Seed,float Duration)
{
    Start.Z=End.Z=75.;if(FVector::DistSquared(Start,End)<1.)return;
    if(WeaponPaths.Num()>=64)WeaponPaths.RemoveAt(0,1,EAllowShrinking::No);
    FWeaponPath Path;Path.Start=Start;Path.End=End;Path.bArc=bArc;Path.Seed=Seed;
    Path.Remaining=Duration>0.f?FMath::Clamp(Duration,.08f,1.5f):bArc?.14f:.11f;
    WeaponPaths.Add(Path);
}
void APaxSectorSurvivalVisuals::UpdateWeaponPaths(float DeltaSeconds,const APaxSectorSurvivalGameState& State)
{
    if(State.Phase!=EPaxSurvivalNetPhase::Wave){WeaponPaths.Reset();ArcChains.Reset();}
    for(auto It=ArcChains.CreateIterator();It;++It)if(It.Value().Tick+15<State.ServerTick)It.RemoveCurrent();
    BeamInstances.Reset();ArcInstances.Reset();
    const auto Segment=[](TArray<FTransform>& Instances,const FVector& A,const FVector& B,double Width)
    {
        const FVector Delta=B-A;const double Length=Delta.Size();if(Length<.01)return;
        Instances.Add(FTransform(Delta.Rotation(),(A+B)*.5,FVector(Length/100.,Width/100.,Width/100.)));
    };
    for(int32 Index=WeaponPaths.Num()-1;Index>=0;--Index)
    {
        auto& Path=WeaponPaths[Index];
        if(Path.bFirstFrame)Path.bFirstFrame=false;else Path.Remaining-=FMath::Clamp(DeltaSeconds,0.f,.25f);
        if(Path.Remaining<=0.f){WeaponPaths.RemoveAt(Index,1,EAllowShrinking::No);continue;}
    }
    // Preserve event order so each chain's actual first/last endpoints remain inspectable.
    for(const auto& Path:WeaponPaths)
    {
        if(!Path.bArc){Segment(BeamInstances,Path.Start,Path.End,10.);continue;}
        const FVector Delta=Path.End-Path.Start;
        const FVector Side=FVector(-Delta.Y,Delta.X,0.).GetSafeNormal();
        const double Bend=FMath::Min(38.,Delta.Size()*.075)*(Path.Seed&1?1.:-1.);
        const FVector First=Path.Start+Delta/3.+Side*Bend,Second=Path.Start+Delta*2./3.-Side*Bend;
        Segment(ArcInstances,Path.Start,First,12.);Segment(ArcInstances,First,Second,12.);Segment(ArcInstances,Second,Path.End,12.);
    }
    SetPool(BeamPaths,BeamInstances);SetPool(ArcPaths,ArcInstances);
}
