#include "PaxBenchmark.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMemory.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/EngineVersion.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "RenderTimer.h"
#include "DynamicRHI.h"
#include "RHIGlobals.h"
#include "PaxBattleSequence.h"

namespace
{
 struct FSample { double Frame, Game, Render, GPU; };
 FTSTicker::FDelegateHandle Handle;
 TArray<FSample> Samples;
 double Started = 0.0, Previous = 0.0;
 float Warmup = 10.0f, Seconds = 60.0f;
 FString BenchmarkOutput;
 bool bCaptured = false;
 TWeakObjectPtr<ACameraActor> FixedCamera;
 bool bProtocolInitialized = false;
 bool bSettingsApplied = false;
 double WaitingForSceneSince = 0.0;
 FString InitialProfile;

 FString EscapeJSON(FString Value)
 {
  Value.ReplaceInline(TEXT("\\"), TEXT("\\\\")); Value.ReplaceInline(TEXT("\""), TEXT("\\\""));
  Value.ReplaceInline(TEXT("\r"), TEXT("\\r")); Value.ReplaceInline(TEXT("\n"), TEXT("\\n"));
  return Value;
 }
 FString ProfileJSON(UWorld* World)
 {
  const FIntPoint Size = World->GetGameViewport()->Viewport->GetSizeXY();
  FString Profile = FString::Printf(TEXT("{\"viewportWidth\":%d,\"viewportHeight\":%d,\"engine\":\"%s\",\"cpu\":\"%s\",\"gpu\":\"%s\",\"settings\":{"),
   Size.X, Size.Y, *EscapeJSON(FEngineVersion::Current().ToString()), *EscapeJSON(FPlatformMisc::GetCPUBrand()), *EscapeJSON(GRHIAdapterName));
  bool bFirst = true;
  for (const TCHAR* Name : { TEXT("sg.ViewDistanceQuality"), TEXT("sg.AntiAliasingQuality"), TEXT("sg.ShadowQuality"),
   TEXT("sg.GlobalIlluminationQuality"), TEXT("sg.ReflectionQuality"), TEXT("sg.PostProcessQuality"), TEXT("sg.TextureQuality"),
   TEXT("sg.EffectsQuality"), TEXT("sg.FoliageQuality"), TEXT("sg.ShadingQuality"), TEXT("r.AntiAliasingMethod"),
   TEXT("r.ScreenPercentage"), TEXT("r.SecondaryScreenPercentage.GameViewport"), TEXT("r.DynamicRes.OperationMode"),
   TEXT("r.VSync"), TEXT("t.MaxFPS"), TEXT("r.Nanite") })
  {
   const IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(Name);
   Profile += FString::Printf(TEXT("%s\"%s\":\"%s\""), bFirst ? TEXT("") : TEXT(","), Name,
    Variable ? *EscapeJSON(Variable->GetString()) : TEXT("unavailable"));
   bFirst = false;
  }
  return Profile + TEXT("}}");
 }
 bool FailBenchmark(const TCHAR* Reason)
 {
  UE_LOG(LogTemp, Error, TEXT("PaxBenchmark invalid scenario: %s"), Reason);
  FPlatformMisc::RequestExitWithStatus(false, 2);
  return false;
 }
 bool NativeResolutionProfile()
 {
  for (const TCHAR* Name : { TEXT("r.ScreenPercentage"), TEXT("r.SecondaryScreenPercentage.GameViewport") })
  {
   const IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(Name);
   if (!Variable || !FMath::IsNearlyEqual(Variable->GetFloat(), 100.0f)) { return false; }
  }
  const IConsoleVariable* DynamicResolution = IConsoleManager::Get().FindConsoleVariable(TEXT("r.DynamicRes.OperationMode"));
  return DynamicResolution && DynamicResolution->GetInt() == 0;
 }
 double Percentile(TArray<double> Values, double P)
 {
  if (Values.IsEmpty()) { return 0.0; }
  Values.Sort();
  return Values[FMath::Clamp(FMath::CeilToInt((Values.Num() - 1) * P), 0, Values.Num() - 1)];
 }
 bool Tick(float)
 {
  const double Now = FPlatformTime::Seconds();
  if (WaitingForSceneSince == 0.0) { WaitingForSceneSince = Now; }
  UWorld* World = nullptr;
  if (GEngine) { for (const FWorldContext& Context : GEngine->GetWorldContexts())
   { if (Context.WorldType == EWorldType::Game && Context.World() && Context.World()->HasBegunPlay()) { World = Context.World(); break; } } }
  if (!World)
   { return Started == 0.0 && Now - WaitingForSceneSince < 60.0 ? true : FailBenchmark(TEXT("no active game world")); }
  if (!bSettingsApplied)
  {
   for (const TCHAR* Command : { TEXT("t.MaxFPS 0"), TEXT("r.VSync 0"), TEXT("r.ScreenPercentage 100"),
    TEXT("r.SecondaryScreenPercentage.GameViewport 100"), TEXT("r.DynamicRes.OperationMode 0"), TEXT("r.GPUStatsEnabled 1") })
    { GEngine->Exec(World, Command); }
   bSettingsApplied = true;
  }
  APlayerController* PC = World->GetFirstPlayerController();
  APaxBattleSequenceActor* Sequence = nullptr;
  int32 SequenceCount = 0;
  for (TActorIterator<APaxBattleSequenceActor> It(World); It; ++It) { Sequence = *It; ++SequenceCount; }
  UGameViewportClient* ViewportClient = World->GetGameViewport();
  const bool bSceneReady = SequenceCount == 1 && PC != nullptr && PC->PlayerCameraManager != nullptr
   && ViewportClient != nullptr && ViewportClient->Viewport != nullptr
   && ViewportClient->Viewport->GetSizeXY() == FIntPoint(1920, 1080);
  if (!bSceneReady)
  {
   if (Started > 0.0 || Now - WaitingForSceneSince >= 60.0)
    { return FailBenchmark(TEXT("requires exactly one battle, a camera controller and a 1920x1080 viewport")); }
   return true;
  }
  // Fixed protocol and replay interval; both baseline and candidate run this exact instrumentation.
  if (!bProtocolInitialized || !Sequence->IsPlaying())
  {
    const TArray<int32> A{120, 110, 100, 90, 80, 70, 60, 50};
    const TArray<int32> B{120, 105, 95, 82, 71, 63, 51, 42};
    Sequence->SetBattleLocation(FVector(0.f,0.f,2000.f));
    Sequence->BuildFromRounds(A, B, {}, {}, {});
    Sequence->SetSpeed(1.0f); Sequence->Play();
    Sequence->SetActorHiddenInGame(false);
    bProtocolInitialized = true;
  }
  if (!FixedCamera.IsValid())
  {
    FixedCamera = World->SpawnActor<ACameraActor>();
    if (!FixedCamera.IsValid()) { return FailBenchmark(TEXT("fixed camera could not be created")); }
    const FVector Location(-9000.f,-13000.f,11500.f), Focus(0.f,0.f,2000.f);
    FixedCamera->SetActorLocation(Location); FixedCamera->SetActorRotation((Focus-Location).Rotation());
    FixedCamera->GetCameraComponent()->SetFieldOfView(50.f);
  }
  PC->SetViewTarget(FixedCamera.Get());
  if (!bProtocolInitialized || !FixedCamera.IsValid() || PC->GetViewTarget() != FixedCamera.Get())
   { return FailBenchmark(TEXT("fixed protocol or camera was not installed")); }
  if (Started == 0.0)
  {
   if (!NativeResolutionProfile()) { return FailBenchmark(TEXT("native resolution profile was not applied")); }
   Started = Previous = Now;
   InitialProfile = ProfileJSON(World);
   UE_LOG(LogTemp, Display, TEXT("PaxBenchmark ready: scenario=Pax.Demo.FixedBattle.v2 warmup=%.1f seconds=%.1f output=%s profile=%s"),
    Warmup, Seconds, *BenchmarkOutput, *InitialProfile);
  }
  const double Elapsed = Now - Started;
  // Keep screenshot readback outside the measured interval.
  if (!bCaptured && Elapsed >= FMath::Max(0.0f, Warmup - 1.0f))
   { FScreenshotRequest::RequestScreenshot(BenchmarkOutput + TEXT(".png"), false, false); bCaptured = true; }
  if (Elapsed >= Warmup && Elapsed < Warmup + Seconds)
  {
   Samples.Add({ (Now - Previous) * 1000.0, FPlatformTime::ToMilliseconds(GGameThreadTime),
    FPlatformTime::ToMilliseconds(GRenderThreadTime), FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()) });
  }
  Previous = Now;
  if (Elapsed < Warmup + Seconds) { return true; }
  if (ProfileJSON(World) != InitialProfile) { return FailBenchmark(TEXT("rendering profile changed during measurement")); }
  FString CSV(TEXT("FrameMs,GameThreadMs,RenderThreadMs,GPUFrameMs\n"));
  TArray<double> Frames, Games, Renders, GPUs;
  double Total = 0.0;
  for (const FSample& S : Samples)
  {
   CSV += FString::Printf(TEXT("%.6f,%.6f,%.6f,%.6f\n"), S.Frame, S.Game, S.Render, S.GPU);
   Frames.Add(S.Frame); Games.Add(S.Game); Renders.Add(S.Render); if (S.GPU > 0.0) { GPUs.Add(S.GPU); } Total += S.Frame;
  }
  int32 Actors = 0;
  for (TActorIterator<AActor> It(World); It; ++It) { ++Actors; }
  const FString JSON = FString::Printf(TEXT("{\n\"scenario\":\"Pax.Demo.FixedBattle.v2\",\n\"profile\":%s,\n\"cameraLocation\":[-9000,-13000,11500],\n\"cameraFocus\":[0,0,2000],\n\"cameraFovDegrees\":50,\n\"samples\":%d,\n\"warmupSeconds\":%.3f,\n\"measuredSeconds\":%.3f,\n\"frameP50Ms\":%.6f,\n\"frameP95Ms\":%.6f,\n\"frameP99Ms\":%.6f,\n\"meanFps\":%.6f,\n\"gameP95Ms\":%.6f,\n\"renderP95Ms\":%.6f,\n\"gpuP95Ms\":%.6f,\n\"gpuValidSamples\":%d,\n\"actors\":%d,\n\"processUsedMiB\":%.3f,\n\"timingBoundary\":\"engine frame intervals; asynchronous CPU/GPU samples; offscreen is not display presentation timing\"\n}\n"),
   *InitialProfile,
   Samples.Num(), Warmup, Total / 1000.0, Percentile(Frames, .5), Percentile(Frames, .95), Percentile(Frames, .99),
   Total > 0.0 ? Samples.Num() * 1000.0 / Total : 0.0, Percentile(Games, .95), Percentile(Renders, .95), Percentile(GPUs, .95), GPUs.Num(), Actors,
   FPlatformMemory::GetStats().UsedPhysical / (1024.0 * 1024.0));
  IFileManager::Get().MakeDirectory(*FPaths::GetPath(BenchmarkOutput), true);
  const bool bCSV = FFileHelper::SaveStringToFile(CSV, *(BenchmarkOutput + TEXT(".csv")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
  const bool bJSON = FFileHelper::SaveStringToFile(JSON, *(BenchmarkOutput + TEXT(".json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
  UE_LOG(LogTemp, Display, TEXT("PaxBenchmark complete samples=%d CSV=%d JSON=%d"), Samples.Num(), bCSV, bJSON);
  FPlatformMisc::RequestExitWithStatus(false, bCSV && bJSON && Samples.Num() > 0 ? 0 : 2);
  return false;
 }
}
void StartPaxBenchmark()
{
 if (!FParse::Param(FCommandLine::Get(), TEXT("PaxBenchmark"))) { return; }
 FParse::Value(FCommandLine::Get(), TEXT("PaxBenchmarkWarmup="), Warmup);
 FParse::Value(FCommandLine::Get(), TEXT("PaxBenchmarkSeconds="), Seconds);
 Warmup = FMath::Clamp(Warmup, 1.0f, 60.0f); Seconds = FMath::Clamp(Seconds, 1.0f, 300.0f);
 BenchmarkOutput = FPaths::ProjectSavedDir() / TEXT("Benchmarks/Run");
 FParse::Value(FCommandLine::Get(), TEXT("PaxBenchmarkOutput="), BenchmarkOutput);
 Handle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Tick));
}
void StopPaxBenchmark() { if (Handle.IsValid()) { FTSTicker::GetCoreTicker().RemoveTicker(Handle); } }
