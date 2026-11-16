#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"

/**
 * Task 1 (M6): PaxNet-Modul (engine-freier Snapshot + Konvertierung).
 *
 * Enthaelt `FPaxNetSnapshot` und `UPaxNetLibrary`. Das Modul ist bewusst schlank:
 * keine UObject-Subsysteme, keine Netzwerk-Transports (das macht der GameMode).
 */
class PAXNET_API FPaxNetModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;
};