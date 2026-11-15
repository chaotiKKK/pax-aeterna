#include "PaxRenderSettings.h"

const FPaxRenderSettings& UPaxRenderSettingsLibrary::Get()
{
	// Task 1 (M7): Space-Opera-Look (Spec §3.2) – dunkle Leere, satte Farben, dezenter Glow.
	static const FPaxRenderSettings Settings;
	return Settings;
}