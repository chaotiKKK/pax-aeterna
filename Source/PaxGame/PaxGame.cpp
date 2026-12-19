#include "PaxGame.h"
#include "Modules/ModuleManager.h"
#include "Private/PaxBenchmark.h"
#include "Private/PaxCampaignLanTest.h"
#include "Private/PaxCampaignBenchmark.h"
#include "PaxRuntimeAssetAudit.h"
#include "PaxAudioDeviceAudit.h"
#include "Private/PaxPresentationCapture.h"
#include "PaxSectorSurvivalQaBootstrap.h"
#include "Private/PaxGamepadHardwareProbe.h"
#include "Private/PaxSurvivalUiTour.h"
#include "Private/PaxResearchGoalCheck.h"
#include "PaxStartupGuard.h"

void FPaxGameModule::StartupModule() { FPaxStartupGuard::BeginProcessStartup(); if(StartPaxSurvivalUiTour())return; StartPaxBenchmark(); StartPaxCampaignLanTest(); StartPaxCampaignBenchmark(); StartPaxRuntimeAssetAudit(); StartPaxPresentationCapture(); StartPaxAudioDeviceAudit(); StartPaxSectorSurvivalQaBootstrap(); StartPaxGamepadHardwareProbe(); StartPaxResearchGoalCheck(); }
void FPaxGameModule::ShutdownModule() { StopPaxSurvivalUiTour(); StopPaxResearchGoalCheck(); StopPaxGamepadHardwareProbe(); StopPaxSectorSurvivalQaBootstrap(); StopPaxAudioDeviceAudit(); StopPaxPresentationCapture(); StopPaxRuntimeAssetAudit(); StopPaxCampaignBenchmark(); StopPaxCampaignLanTest(); StopPaxBenchmark(); FPaxStartupGuard::MarkCleanExit(); }

IMPLEMENT_MODULE(FPaxGameModule, PaxGame);
