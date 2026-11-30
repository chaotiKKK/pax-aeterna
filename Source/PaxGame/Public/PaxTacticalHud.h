#pragma once
#include "CoreMinimal.h"
class UPaxAppShellWidget;
class UPaxCampaignSubsystem;
class UOverlay;
class UPaxTacticalHudWidget;
/** Call once while building the shell, before confirmation/outcome overlays. */
PAXGAME_API UPaxTacticalHudWidget* BuildPaxTacticalHud(UPaxAppShellWidget* Shell,UOverlay* Overlay,UPaxCampaignSubsystem* Session);
