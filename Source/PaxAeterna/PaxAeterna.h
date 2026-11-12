#pragma once
#include "Modules/ModuleManager.h"

class FPaxAeternaModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;
};
