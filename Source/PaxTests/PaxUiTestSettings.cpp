#include "PaxUiTestSettings.h"
#include "PaxAppShellWidget.h"

void FPaxScreenSwitchTestAccess::BeginFrame(UPaxAppShellWidget& Shell)
{
    Shell.CommitPendingScreenSwitch();
}

void UPaxUiTestSettings::SaveSettings()
{
    ++SaveCount;
    if (!IsolatedFile.IsEmpty()) {SaveConfig(CPF_Config,*IsolatedFile);}
}

void UPaxUiTestSettings::ApplySafeGraphicsMode()
{
    SetFullscreenMode(EWindowMode::Windowed);
    SetScreenResolution(FIntPoint(1280, 720));
    SetOverallScalabilityLevel(0);
    SetVSyncEnabled(true);
    SetFrameRateLimit(60.f);
    ++SafeGraphicsApplyCount;
}
