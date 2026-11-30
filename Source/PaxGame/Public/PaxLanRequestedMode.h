#pragma once

#include "CoreMinimal.h"

namespace PaxLanRequestedMode
{
enum class EMode { Campaign, SectorSurvival };

inline constexpr TCHAR Option[]=TEXT("PaxRequestedMode");

inline const TCHAR* Name(EMode Mode)
{
    return Mode==EMode::Campaign?TEXT("Campaign"):TEXT("SectorSurvival");
}

inline FString ForJoin(const FString& Address,EMode Mode)
{
    return Address+TEXT("?")+Option+TEXT("=")+Name(Mode);
}
}
