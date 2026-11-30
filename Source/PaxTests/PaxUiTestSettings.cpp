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
