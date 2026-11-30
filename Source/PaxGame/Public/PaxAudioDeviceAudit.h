#pragma once
#include "CoreMinimal.h"

/** Explicit real-device diagnostics. Without its flag there is no ticker or playback. */
PAXGAME_API void StartPaxAudioDeviceAudit();
PAXGAME_API void StopPaxAudioDeviceAudit();
