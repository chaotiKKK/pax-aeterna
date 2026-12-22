#pragma once

#include "CoreMinimal.h"

enum class EPaxAppScreen : uint8;

/** Context-sensitive help lines. Pure text, localized at call time; no campaign state involved. */
struct PAXGAME_API FPaxHelpContent
{
    static FString Title();
    /** Short view name for the current screen ("Gefecht", "Forschung", ...). */
    static FString Subtitle(EPaxAppScreen Screen);
    /** Five to six most important inputs of the current view, already localized. */
    static TArray<FString> Lines(EPaxAppScreen Screen);
};
