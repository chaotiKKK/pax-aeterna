#pragma once
#include "Modules/ModuleManager.h"

class FPaxSimModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;
};
