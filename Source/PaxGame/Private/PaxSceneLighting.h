#pragma once

class UDirectionalLightComponent;
class USkyLightComponent;
class UWorld;

struct FPaxSceneLights
{
	UDirectionalLightComponent* Key = nullptr;
	UDirectionalLightComponent* Fill = nullptr;
	UDirectionalLightComponent* Rim = nullptr;
	USkyLightComponent* Sky = nullptr;
};

namespace PaxSceneLighting
{
	/** One world-owned rig for gameplay, reference stages and captures. */
	FPaxSceneLights EnsureForWorld(UWorld* World);
}
