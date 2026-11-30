#include "PaxSectorSurvivalPawn.h"
#include "PaxSectorSurvivalGameState.h"
#include "PaxSectorSurvivalPlayerController.h"
#include "PaxSectorSurvivalAssets.h"
#include "PaxSurvivalShipPresentation.h"
#include "PaxShipVisualComponent.h"
#include "PaxSurvivalSharedCamera.h"
#include "FPaxSectorSurvival.h"
#include "PaxSurvivalDangerFeedback.h"
#include "PaxRenderSettings.h"
#include "PaxUiTheme.h"
#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PaxMaterialLibrary.h"
#include "Animation/AnimationAsset.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Net/UnrealNetwork.h"

APaxSectorSurvivalPawn::APaxSectorSurvivalPawn()
{
    PrimaryActorTick.bCanEverTick=true;bReplicates=true;SetReplicateMovement(false);
    auto* Root=CreateDefaultSubobject<USceneComponent>(TEXT("SurvivalPawnRoot"));SetRootComponent(Root);
    ShipVisual=CreateDefaultSubobject<UPaxShipVisualComponent>(TEXT("SurvivalShipVisual"));ShipVisual->SetupAttachment(Root);
    IdentityRing=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("SurvivalPlayerIdentityRing"));IdentityRing->SetupAttachment(Root);
    IdentityRing->SetMobility(EComponentMobility::Movable);IdentityRing->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    IdentityRing->SetGenerateOverlapEvents(false);IdentityRing->SetCanEverAffectNavigation(false);IdentityRing->SetCastShadow(false);
    Body=CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("SurvivalBody"));Body->SetupAttachment(Root);
    StaticBody=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SurvivalStaticBody"));StaticBody->SetupAttachment(Root);
    Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);StaticBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Camera=CreateDefaultSubobject<UCameraComponent>(TEXT("SurvivalCamera"));Camera->SetupAttachment(Root);
    Camera->SetRelativeLocation(FVector(-174.604,0,5000));Camera->SetRelativeRotation(FRotator(-88,0,0));
    Camera->ProjectionMode=ECameraProjectionMode::Orthographic;Camera->OrthoWidth=8000.f;
    Camera->bConstrainAspectRatio=false;Camera->OrthoNearClipPlane=1.f;Camera->OrthoFarClipPlane=12000.f;
    // UE's automatic plane correction also recenters the rendered view on the
    // pawn, discarding the edge clamp. This camera owns its clip planes/pose.
    Camera->bAutoCalculateOrthoPlanes=false;Camera->bUpdateOrthoPlanes=false;
    // The unconstrained Ortho path still performs near-plane correction. Do
    // not let its height heuristic move a wide shared camera onto the floor.
    Camera->SetUseCameraHeightAsViewTarget(false);
    Camera->bOverrideAspectRatioAxisConstraint=true;
    Camera->SetAspectRatioAxisConstraint(EAspectRatioAxisConstraint::AspectRatio_MaintainXFOV);
    Camera->PostProcessSettings.bOverride_AutoExposureMethod=true;
    Camera->PostProcessSettings.AutoExposureMethod=EAutoExposureMethod::AEM_Manual;
    Camera->PostProcessSettings.bOverride_AutoExposureApplyPhysicalCameraExposure=true;
    Camera->PostProcessSettings.AutoExposureApplyPhysicalCameraExposure=false;
    Camera->PostProcessSettings.bOverride_AutoExposureBias=true;
    Camera->PostProcessSettings.AutoExposureBias=0.f;
    Camera->PostProcessSettings.bOverride_MotionBlurAmount=true;
    Camera->PostProcessSettings.MotionBlurAmount=0.f;
    Camera->PostProcessSettings.bOverride_BloomIntensity=true;
    Camera->PostProcessSettings.BloomIntensity=.18f;
    // The arena authors its own lens. Low-hull feedback is added on top of this
    // identical base, so the warning can never be confused with a grading change.
    AuthoredVignette=UPaxRenderSettingsLibrary::Get().Vignette;
    Camera->PostProcessSettings.bOverride_VignetteIntensity=true;
    Camera->PostProcessSettings.VignetteIntensity=AuthoredVignette;
    Camera->PostProcessSettings.bOverride_VignetteColor=true;
    Camera->PostProcessSettings.VignetteColor=FLinearColor::Black;
    LoadedWeaponIds.Init(0,6);
    for(int32 Index=0;Index<6;++Index)
    {
        auto* Mesh=CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("SurvivalWeapon%d"),Index));
        Mesh->SetupAttachment(Body);Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetRelativeLocation(FVector(75,Index%2==0?-70:70,60+Index/2*22));WeaponMeshes.Add(Mesh);
    }
}
void APaxSectorSurvivalPawn::AssignPlayer(int32 Id)
{if(HasAuthority()){SurvivalPlayerId=Id;ForceNetUpdate();}}
void APaxSectorSurvivalPawn::LoadPresentation(const FPaxSurvivalNetPlayer& Player)
{
    const int32 Archetype=Player.ArchetypeId;
    LoadedArchetype=Archetype;
    if(!IdentityRing->GetStaticMesh())
    {
        IdentityRing->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
        IdentityRing->SetMaterial(0,UPaxMaterialLibrary::CreateStarInstance(this,FLinearColor(.035f,.85f,1.f),1.6f));
        for(int32 Segment=0;Segment<24;++Segment)
        {
            const double A=Segment*2.*UE_PI/24.,B=(Segment+1)*2.*UE_PI/24.;
            const FVector From(FMath::Cos(A)*150.,FMath::Sin(A)*150.,8.),To(FMath::Cos(B)*150.,FMath::Sin(B)*150.,8.);
            const FVector Delta=To-From;IdentityRing->AddInstance(FTransform(Delta.Rotation(),(From+To)*.5,FVector(Delta.Size()/100.,.10,.025)));
        }
    }
    CanonicalWeaponIds.Reset();for(const auto& Weapon:Player.Weapons)CanonicalWeaponIds.Add(Weapon.WeaponId);
    FPaxResolvedShipVisual Recipe;FString Error;
    bUsingCanonical=FPaxSurvivalShipPresentation::ResolvePlayer(Archetype,CanonicalWeaponIds,Recipe,Error)
        &&ShipVisual->SetDesign(Recipe.HullId,Recipe.CoreId,[&Recipe](){TArray<int32> Modules;for(const auto& Part:Recipe.Parts)if(Part.DesignSlotIndex!=INDEX_NONE)Modules.Add(Part.ModuleId);return Modules;}(),FLinearColor(.16f,.66f,.95f));
    if(bUsingCanonical)
    {
        ShipVisual->SetDisplayMaxDimension(280.f);
        const FVector Center=ShipVisual->GetLocalVisualBounds().GetCenter()*ShipVisual->GetRelativeScale3D();
        ShipVisual->SetRelativeLocation(FVector(-Center.X,-Center.Y,35.-Center.Z));
        // These MIDs belong to this arena assembly; campaign and designer
        // materials retain their own faction binding and authored textures.
        for(const auto& Part:ShipVisual->GetMeshes())for(int32 Slot=0;Slot<Part->GetNumMaterials();++Slot)
        {
            auto* Material=Cast<UMaterialInstanceDynamic>(Part->GetMaterial(Slot));
            if(!Material)Material=Part->CreateDynamicMaterialInstance(Slot);
            if(Material)
            {
                const FLinearColor Tint(.11f,.40f,.52f);
                Material->SetVectorParameterValue(TEXT("BaseColor"),Tint);Material->SetVectorParameterValue(TEXT("Color"),Tint);
                Material->SetScalarParameterValue(TEXT("TeamTintStrength"),.72f);
                Material->SetScalarParameterValue(TEXT("Metallic"),.4f);Material->SetScalarParameterValue(TEXT("Roughness"),1.25f);Material->SetScalarParameterValue(TEXT("AccentStrength"),1.6f);
            }
        }
        Body->SetSkeletalMesh(nullptr);StaticBody->SetStaticMesh(nullptr);IdleAnimation=nullptr;MoveAnimation=nullptr;
        Body->SetVisibility(false);StaticBody->SetVisibility(false);return;
    }
    ShipVisual->Clear();ShipVisual->SetVisibility(false,true);
    auto* Mesh=Cast<USkeletalMesh>(PaxSectorSurvivalAssets::PlayerMesh(Archetype).TryLoad());
    Body->SetSkeletalMesh(Mesh);Body->SetVisibility(Mesh!=nullptr);
    auto* Fallback=Mesh?nullptr:Cast<UStaticMesh>(PaxSectorSurvivalAssets::PlayerStaticFallback(Archetype).TryLoad());
    StaticBody->SetStaticMesh(Fallback);StaticBody->SetVisibility(Fallback!=nullptr);
    IdleAnimation=Cast<UAnimationAsset>(PaxSectorSurvivalAssets::PlayerIdle(Archetype).TryLoad());
    MoveAnimation=Cast<UAnimationAsset>(PaxSectorSurvivalAssets::PlayerMove(Archetype).TryLoad());
    if(Mesh&&IdleAnimation)Body->PlayAnimation(IdleAnimation,true);
}
void APaxSectorSurvivalPawn::AddHeavyImpact(float Strength)
{ShakeSeconds=.18f;ShakeStrength=FMath::Clamp(Strength,4.f,25.f);}
void APaxSectorSurvivalPawn::AddHitStop(int32 Frames)
{HitStopFrames=FMath::Max(HitStopFrames,FMath::Clamp(Frames,2,4));}
void APaxSectorSurvivalPawn::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);if(!GetWorld()||GetNetMode()==NM_DedicatedServer)return;
    const auto* State=GetWorld()->GetGameState<APaxSectorSurvivalGameState>();
    const auto* Player=State?State->FindPlayer(SurvivalPlayerId):nullptr;
    if(!Player)
    {
        IdentityRing->SetVisibility(false);ShipVisual->SetVisibility(false,true);Body->SetVisibility(false);StaticBody->SetVisibility(false);
        // No pilot means no low-hull story; restore the authored lens instead of
        // leaving the last warning colour on an empty spectator view.
        DangerSeconds=0.f;
        Camera->PostProcessSettings.VignetteIntensity=AuthoredVignette;
        Camera->PostProcessSettings.VignetteColor=FLinearColor::Black;
        return;
    }
    if(PresentedRunGeneration!=State->RunGeneration)
    {PresentedRunGeneration=State->RunGeneration;LastSnapshotTick=MAX_uint64;Correction=FVector::ZeroVector;HitStopFrames=0;ShakeSeconds=0.f;DangerSeconds=0.f;bHasSharedCameraFrame=false;SharedCameraWidth=8000.f;SetActorLocation(FVector(Player->Position));}
    TArray<int32> Weapons;for(const auto& Weapon:Player->Weapons)Weapons.Add(Weapon.WeaponId);
    if(Player->ArchetypeId!=LoadedArchetype||Weapons!=CanonicalWeaponIds)LoadPresentation(*Player);
    const bool bVisible=Player->bConnected&&!Player->bWaitingToJoin;
    IdentityRing->SetVisibility(bVisible);
    ShipVisual->SetVisibility(bVisible&&bUsingCanonical,true);
    Body->SetVisibility(bVisible&&!bUsingCanonical&&Body->GetSkeletalMeshAsset()!=nullptr);
    StaticBody->SetVisibility(bVisible&&!bUsingCanonical&&StaticBody->GetStaticMesh()!=nullptr);
    // Presentation only: the authority keeps hull and death. The warning breathes
    // during live waves, holds steady while paused or downed, and never runs
    // during reduced motion. Guest cameras are inactive and simply stay ready.
    const float HullFraction=Player->MaxHealth>0
        ?FMath::Clamp(float(Player->Health)/float(Player->MaxHealth),0.f,1.f):0.f;
    const bool bDangerPulse=FPaxUiTheme::MotionEnabled()&&State->Phase==EPaxSurvivalNetPhase::Wave
        &&!State->bSoloPaused&&!Player->bDowned;
    if(bDangerPulse)DangerSeconds+=FMath::Max(0.f,DeltaSeconds);
    else if(FPaxSurvivalDangerFeedback::Severity(HullFraction)<=0.f)DangerSeconds=0.f;
    Camera->PostProcessSettings.VignetteIntensity=FPaxSurvivalDangerFeedback::VignetteIntensity(
        HullFraction,DangerSeconds,bDangerPulse,AuthoredVignette);
    Camera->PostProcessSettings.VignetteColor=FPaxSurvivalDangerFeedback::VignetteTint(HullFraction);
    auto* PC=Cast<APaxSectorSurvivalPlayerController>(GetController());
    const bool bLocal=PC&&PC->IsLocalController();
    const FVector Old=GetActorLocation();
    if(LastSnapshotTick!=State->ServerTick)
    {
        AuthoritativePosition=Player->Position;
        if(LastSnapshotTick==0||FVector::DistSquared(Old,AuthoritativePosition)>FMath::Square(750.))
        {SetActorLocation(AuthoritativePosition);Correction=FVector::ZeroVector;}
        else Correction=AuthoritativePosition-Old;
        LastSnapshotTick=State->ServerTick;
    }
    if(bLocal&&bVisible&&!Player->bDowned&&!State->bSoloPaused&&State->Phase==EPaxSurvivalNetPhase::Wave)
    {
        const FVector2D Input=PC->GetMoveInput();
        FVector Next=GetActorLocation()+FVector(Input.X,Input.Y,0.)*Player->MoveSpeed*30.*FMath::Min(DeltaSeconds,.05f);
        const FVector Adjustment=Correction.GetClampedToMaxSize(1200.*DeltaSeconds);
        Next+=Adjustment;Correction-=Adjustment;
        Next.X=FMath::Clamp(Next.X,-8192.,8192.);Next.Y=FMath::Clamp(Next.Y,-6144.,6144.);SetActorLocation(Next);
    }
    else SetActorLocation(FMath::VInterpTo(GetActorLocation(),FVector(Player->Position),DeltaSeconds,20.f));
    const FVector Motion=GetActorLocation()-Old;const bool bNowMoving=Motion.SizeSquared()>1.;
    if(bNowMoving!=bMoving)
    {bMoving=bNowMoving;if(auto* Animation=bMoving?MoveAnimation.Get():IdleAnimation.Get())Body->PlayAnimation(Animation,true);}
    FVector FacingDirection=Motion;
    for(int32 Index=State->Events.Num()-1;Index>=0;--Index)
    {
        const auto& Event=State->Events[Index];if(Event.ServerTick>State->ServerTick)continue;
        if(Event.ServerTick+10<State->ServerTick)break;
        if(Event.Kind==uint8(EPaxSurvivalEventKind::Shot)&&Event.PlayerId==SurvivalPlayerId)
        {FacingDirection=FVector(Event.OtherPosition)-FVector(Event.Position);break;}
    }
    if(!FacingDirection.IsNearlyZero())
    {
        const FRotator Facing(0.,FMath::RadiansToDegrees(FMath::Atan2(FacingDirection.Y,FacingDirection.X)),0.);
        Body->SetRelativeRotation(Facing);StaticBody->SetRelativeRotation(Facing);
        auto ShipFacing=FMath::RInterpTo(ShipVisual->GetRelativeRotation(),Facing,DeltaSeconds,16.f);
        if(HitStopFrames==0){ShipFacing.Roll=bNowMoving?FMath::Sin(GetWorld()->GetTimeSeconds()*5.)*2.5f:0.f;ShipVisual->SetRelativeRotation(ShipFacing);}
    }
    Body->bPauseAnims=HitStopFrames>0;
    if(HitStopFrames>0)--HitStopFrames;
    for(int32 Index=0;Index<WeaponMeshes.Num();++Index)
    {
        const bool bArmed=bVisible&&!bUsingCanonical&&!Player->bDowned&&Player->Weapons.IsValidIndex(Index);
        auto* Mesh=WeaponMeshes[Index].Get();Mesh->SetVisibility(bArmed);
        if(bArmed)
        {
            const auto Path=PaxSectorSurvivalAssets::WeaponMesh(Player->Weapons[Index].WeaponId);
            if(LoadedWeaponIds[Index]!=Player->Weapons[Index].WeaponId)
            {Mesh->SetStaticMesh(Cast<UStaticMesh>(Path.TryLoad()));LoadedWeaponIds[Index]=Player->Weapons[Index].WeaponId;}
        }
    }
    if(bLocal)
    {
        auto* Instance=GetGameInstance();
        const bool bShared=State->bLocalCoop&&Instance&&Instance->GetNumLocalPlayers()>1;
        if(bShared&&PC->GetLocalPlayer()!=Instance->GetFirstGamePlayer())
        {
            // The guest still predicts its own pawn, but has no rendered camera.
            Camera->SetActive(false);return;
        }
        Camera->SetActive(true);
        ShakeSeconds=FMath::Max(0.f,ShakeSeconds-DeltaSeconds);
        const double Time=GetWorld()->GetTimeSeconds();
        const double Amplitude=ShakeSeconds/.18*ShakeStrength;
        int32 Width=1920,Height=1080;PC->GetViewportSize(Width,Height);
        const FIntPoint ViewportSize(Width,Height);
        auto Frame=FPaxSurvivalSharedCamera::Solo(GetActorLocation(),ViewportSize);
        if(bShared)
        {
            TArray<FVector> Positions;Positions.Reserve(2);
            for(auto* Local:Instance->GetLocalPlayers())
            {
                auto* LocalPC=Local?Cast<APaxSectorSurvivalPlayerController>(Local->PlayerController.Get()):nullptr;
                if(!LocalPC||!LocalPC->IsLocalController())continue;
                const int32 Id=LocalPC->GetLocalSurvivalPlayerId();const auto* Live=State->FindPlayer(Id);
                if(!Live||!Live->bConnected||Live->bWaitingToJoin||Live->bDowned||Live->Health<=0)continue;
                const auto* LocalPawn=Cast<APaxSectorSurvivalPawn>(LocalPC->GetPawn());
                Positions.Add(LocalPawn&&LocalPawn->GetSurvivalPlayerId()==Id?LocalPawn->GetActorLocation():FVector(Live->Position));
                if(Positions.Num()==2)break;
            }
            Frame=FPaxSurvivalSharedCamera::Fit(Positions,ViewportSize,{SharedCameraCenter,SharedCameraWidth},DeltaSeconds,!bHasSharedCameraFrame);
            SharedCameraCenter=Frame.Center;SharedCameraWidth=Frame.OrthoWidth;bHasSharedCameraFrame=Positions.Num()>1;
        }
        else bHasSharedCameraFrame=false;
        Camera->OrthoWidth=Frame.OrthoWidth;
        Camera->SetRelativeLocation(Frame.Center-GetActorLocation()+FVector(-174.604+FMath::Sin(Time*83.)*Amplitude,FMath::Cos(Time*71.)*Amplitude,5000.));
    }
}
bool APaxSectorSurvivalPawn::GetWeaponMuzzle(int32 WeaponId,FTransform& OutWorld) const
{
    const int32 Index=CanonicalWeaponIds.IndexOfByKey(WeaponId);
    return bUsingCanonical&&Index!=INDEX_NONE&&ShipVisual->GetMuzzleTransform(Index,OutWorld);
}
void APaxSectorSurvivalPawn::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{Super::GetLifetimeReplicatedProps(OutLifetimeProps);DOREPLIFETIME(APaxSectorSurvivalPawn,SurvivalPlayerId);}
