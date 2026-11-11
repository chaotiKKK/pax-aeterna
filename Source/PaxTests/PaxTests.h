#pragma once
#include "Modules/ModuleManager.h"

class FPaxTestsModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;
};
