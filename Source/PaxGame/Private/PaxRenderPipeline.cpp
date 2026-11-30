#include "PaxRenderPipeline.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "PaxMaterialLibrary.h"

namespace
{
 void Configure(FPostProcessSettings& S)
 {
  const FPaxRenderSettings& R = UPaxRenderSettingsLibrary::Get();
  S.bOverride_BloomIntensity = S.bOverride_BloomThreshold = true;
  S.BloomIntensity = R.BloomIntensity; S.BloomThreshold = R.BloomThreshold;
  S.bOverride_AutoExposureMethod = S.bOverride_AutoExposureBias = true;
  S.AutoExposureMethod = EAutoExposureMethod::AEM_Manual; S.AutoExposureBias = 0.0f;
  S.bOverride_AutoExposureApplyPhysicalCameraExposure = true; S.AutoExposureApplyPhysicalCameraExposure = true;
  S.bOverride_CameraISO = S.bOverride_CameraShutterSpeed = S.bOverride_DepthOfFieldFstop = true;
  S.CameraISO = 100.0f; S.CameraShutterSpeed = 1.0f;
  // EV100=log2(N*N/t*100/ISO), t=1s and ISO=100.
  S.DepthOfFieldFstop = FMath::Sqrt(FMath::Pow(2.0f, R.ExposureEV100));
  S.bOverride_DepthOfFieldFocalDistance = true; S.DepthOfFieldFocalDistance = 0.0f;
  S.bOverride_VignetteIntensity = true; S.VignetteIntensity = R.Vignette;
  S.bOverride_ColorSaturation = S.bOverride_ColorContrast = true;
  S.ColorSaturation = FVector4(R.Saturation, R.Saturation, R.Saturation, 1.0);
  S.ColorContrast = FVector4(R.Contrast, R.Contrast, R.Contrast, 1.0);
  S.bOverride_MotionBlurAmount = true; S.MotionBlurAmount = 0.0f;
 }
}
APaxRenderPipelineActor::APaxRenderPipelineActor()
{
 USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("RenderRoot")); SetRootComponent(Root);
 PostProcess = CreateDefaultSubobject<UPostProcessComponent>(TEXT("PostProcess"));
 PostProcess->SetupAttachment(Root); PostProcess->bUnbound = true; PostProcess->Priority = 10.0f; PostProcess->BlendWeight = 1.0f;
 SkyStars = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("SkyStars"));
 SkyStars->SetupAttachment(Root); SkyStars->SetMobility(EComponentMobility::Movable);
 SkyStars->SetCollisionEnabled(ECollisionEnabled::NoCollision); SkyStars->SetCastShadow(false);
 PrimaryActorTick.bCanEverTick = false; ApplySettings();
}
APaxRenderPipelineActor* APaxRenderPipelineActor::SpawnFor(UWorld* World)
{
 if (!World) { return nullptr; }
 if (TActorIterator<APaxRenderPipelineActor> It(World); It)
 { It->ApplySettings(); It->BuildBackdrop(); return *It; }
 APaxRenderPipelineActor* Pipeline = World->SpawnActor<APaxRenderPipelineActor>();
 if (Pipeline) { Pipeline->ApplySettings(); Pipeline->BuildBackdrop(); }
 return Pipeline;
}
void APaxRenderPipelineActor::ApplySettings()
{
 if (PostProcess) { Configure(PostProcess->Settings); }
 // Orbital vacuum needs no full-screen volumetric ground-fog pass.
 if (UWorld* World = GetWorld()) { for (TActorIterator<AExponentialHeightFog> It(World); It; ++It)
  { if (UExponentialHeightFogComponent* Fog = It->GetComponent()) { Fog->SetVolumetricFog(false); Fog->SetFogDensity(0.0f); } } }
}
void APaxRenderPipelineActor::ApplyToCapture(USceneCaptureComponent2D* Capture)
{ if (Capture) { Configure(Capture->PostProcessSettings); Capture->PostProcessBlendWeight = 1.0f; } }
void APaxRenderPipelineActor::FrameBackdrop(const FVector& Focus,double CameraDistance)
{
 const bool Valid=!Focus.ContainsNaN()&&FMath::IsFinite(CameraDistance)&&CameraDistance>0.;
 const FVector Center=Valid?Focus:FVector::ZeroVector;
 const double Scale=Valid?FMath::Clamp(CameraDistance/110000.,1.,512.):1.;
 if (!GetActorLocation().Equals(Center,.01)) {SetActorLocation(Center);}
 if (!GetActorScale3D().Equals(FVector(Scale),.00001)) {SetActorScale3D(FVector(Scale));}
}
void APaxRenderPipelineActor::BuildBackdrop()
{
 if (!SkyStars || SkyStars->GetInstanceCount() > 0) { return; }
 SkyStars->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
 SkyStars->SetMaterial(0, UPaxMaterialLibrary::CreateStarInstance(this, FLinearColor(.65f, .77f, 1.0f), 6.0f));
 FRandomStream Random(197711);
 for (int32 Index = 0; Index < 1100; ++Index)
 {
  const float X=Random.FRandRange(-180000.f,180000.f);
  const float Scatter=Random.FRandRange(-1.f,1.f);
  const float Y=Index<750 ? Scatter*180000.f : X*.32f+FMath::Sin(X/68000.f)*18000.f+Scatter*FMath::Abs(Scatter)*39000.f;
  const float Depth=Random.FRandRange(-35000.f,-28000.f);
  const float Radius=Random.FRandRange(.2f,1.45f);
  SkyStars->AddInstance(FTransform(FRotator::ZeroRotator,FVector(X,Y,Depth),FVector(Radius)));
 }
 UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
 if (auto* DustMaterial = UPaxMaterialLibrary::LoadMaster(TEXT("M_PaxGalacticDust")); Plane && DustMaterial)
 {
  auto* Dust = NewObject<UStaticMeshComponent>(this, TEXT("GalacticDust"));
  Dust->SetupAttachment(GetRootComponent());
  Dust->SetMobility(EComponentMobility::Movable);
  Dust->SetStaticMesh(Plane);
  Dust->SetMaterial(0, DustMaterial);
  Dust->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  Dust->SetCanEverAffectNavigation(false);
  Dust->SetCastShadow(false);
  Dust->SetRelativeLocation(FVector(0, 0, -56000));
  Dust->SetRelativeRotation(FRotator(0, -18, 0));
  Dust->SetRelativeScale3D(FVector(3500, 2400, 1));
  Dust->RegisterComponent();
 }
 for (int32 Index = 0; Index < 3; ++Index)
 {
  UStaticMeshComponent* Nebula = NewObject<UStaticMeshComponent>(this);
  Nebula->SetupAttachment(GetRootComponent()); Nebula->SetMobility(EComponentMobility::Movable);
  Nebula->SetCollisionEnabled(ECollisionEnabled::NoCollision); Nebula->SetCastShadow(false); Nebula->SetStaticMesh(Plane);
  Nebula->SetMaterial(0, UPaxMaterialLibrary::CreateNebulaInstance(this,
   Index == 1 ? FLinearColor(.54f,.20f,.87f) : FLinearColor(.10f,.41f,1.1f), .55f));
  Nebula->RegisterComponent();
  Nebula->SetRelativeLocation(FVector(-57000.f+Index*54000.f,-17000.f+Index*18500.f,-39000.f));
  Nebula->SetRelativeRotation(FRotator(0.f,24.f,0.f));
  Nebula->SetRelativeScale3D(FVector(1700.f,940.f,1.f));
 }
}
