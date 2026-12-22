#include "PaxGame.h"
#include "Modules/ModuleManager.h"
#include "Private/PaxBenchmark.h"
#include "Private/PaxCampaignLanTest.h"
#include "Private/PaxCampaignBenchmark.h"
#include "PaxRuntimeAssetAudit.h"
#include "PaxAudioDeviceAudit.h"
#include "Private/PaxPresentationCapture.h"
#include "Private/PaxResearchGoalCheck.h"
#include "PaxStartupGuard.h"

void FPaxGameModule::StartupModule() { FPaxStartupGuard::BeginProcessStartup(); StartPaxBenchmark(); StartPaxCampaignLanTest(); StartPaxCampaignBenchmark(); StartPaxRuntimeAssetAudit(); StartPaxPresentationCapture(); StartPaxAudioDeviceAudit(); StartPaxResearchGoalCheck(); }
void FPaxGameModule::ShutdownModule() { StopPaxResearchGoalCheck(); StopPaxAudioDeviceAudit(); StopPaxPresentationCapture(); StopPaxRuntimeAssetAudit(); StopPaxCampaignBenchmark(); StopPaxCampaignLanTest(); StopPaxBenchmark(); FPaxStartupGuard::MarkCleanExit(); }

IMPLEMENT_MODULE(FPaxGameModule, PaxGame);
