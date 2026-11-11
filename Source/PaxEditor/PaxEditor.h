#pragma once
#include "Modules/ModuleManager.h"

class FPaxEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;
};
