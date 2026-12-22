#pragma once
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace PaxCampaignFlow
{
	inline bool IsEnabled(const UWorld* World)
	{
		return World && World->WorldType == EWorldType::Game
			&& !World->GetMapName().Contains(TEXT("DemoRound"))
			&& !FParse::Param(FCommandLine::Get(), TEXT("PaxBenchmark"));
	}
}
