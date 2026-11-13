#include "PaxEditor.h"
#include "PaxEditorCommand.h"
#include "Modules/ModuleManager.h"
#include "HAL/IConsoleManager.h"
#include "Logging/LogMacros.h"

void FPaxEditorModule::StartupModule()
{
	// Pax-Headless-Commands (M3 Task 8): Bootstrap der Graubild-Szene + Map-Screenshot.
	IConsoleManager& ConsoleManager = IConsoleManager::Get();
	ConsoleManager.RegisterConsoleCommand(TEXT("Pax.Bootstrap"), TEXT("Initialisiert die Graubild-Szene (Bootstrap)"), FConsoleCommandDelegate::CreateStatic(&FPaxEditorCommand::Bootstrap));
	ConsoleManager.RegisterConsoleCommand(TEXT("Pax.MapScreenshot"), TEXT("Erstellt ein Headless-Screenshot der Galaxiekarte (PNG)"), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&FPaxEditorCommand::ScreenshotMap));
}

void FPaxEditorModule::ShutdownModule() {}

IMPLEMENT_MODULE(FPaxEditorModule, PaxEditor);
