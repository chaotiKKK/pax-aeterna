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

void FPaxGameModule::StartupModule() { if(StartPaxSurvivalUiTour())return; StartPaxBenchmark(); StartPaxCampaignLanTest(); StartPaxCampaignBenchmark(); StartPaxRuntimeAssetAudit(); StartPaxPresentationCapture(); StartPaxAudioDeviceAudit(); StartPaxSectorSurvivalQaBootstrap(); StartPaxGamepadHardwareProbe(); }
void FPaxGameModule::ShutdownModule() { StopPaxSurvivalUiTour(); StopPaxGamepadHardwareProbe(); StopPaxSectorSurvivalQaBootstrap(); StopPaxAudioDeviceAudit(); StopPaxPresentationCapture(); StopPaxRuntimeAssetAudit(); StopPaxCampaignBenchmark(); StopPaxCampaignLanTest(); StopPaxBenchmark(); }

IMPLEMENT_MODULE(FPaxGameModule, PaxGame);
