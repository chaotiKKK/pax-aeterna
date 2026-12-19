#pragma once
#include "CoreMinimal.h"
#include "PaxGameUserSettings.h"
#include "PaxUiTestSettings.generated.h"

/** Redirect UI preference persistence to one isolated test file. */
UCLASS(Transient)
class UPaxUiTestSettings : public UPaxGameUserSettings
{
    GENERATED_BODY()
public:
    FString IsolatedFile;
    int32 SaveCount=0;
    int32 SafeGraphicsApplyCount=0;
    virtual void SaveSettings() override;
    virtual void ApplySafeGraphicsMode() override;
};

class UPaxAppShellWidget;

/** Drive the same one-shot frame commit in synchronous Slate fixtures. */
struct FPaxScreenSwitchTestAccess
{
    static void BeginFrame(UPaxAppShellWidget& Shell);
};
