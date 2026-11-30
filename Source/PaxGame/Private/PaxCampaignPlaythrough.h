#pragma once

#include "HAL/Platform.h"

#if PLATFORM_WINDOWS && !UE_BUILD_SHIPPING
bool StartPaxCampaignPlaythrough();
void StopPaxCampaignPlaythrough();
#endif
