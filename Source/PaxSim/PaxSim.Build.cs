using System.IO;
using UnrealBuildTool;

public class PaxSim : ModuleRules
{
	public PaxSim(ReadOnlyTargetRules Target) : base(Target)
	{
		PrivateDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "Launch" });

		// PaxSim haelt seine Header auf Modulebene (kein Public-Ordner, engine-frei).
		// UBT nimmt das Modulverzeichnis sonst nur in die privaten Include-Pfade auf –
		// nachgeschaltete Module (PaxGame/PaxTests) koennen die Header dann nicht inkludieren.
		PublicIncludePaths.Add(ModuleDirectory);

		// Standalone CMake uses the same headers without Unreal's export macros.
		// Supply the platform definitions explicitly in Unreal's PCH-free builds.
		if (!Target.bUsePCHFiles)
		{
			ForceIncludeFiles.Add(Path.Combine(EngineDirectory, "Source", "Runtime", "Core", "Public", "CoreTypes.h"));
		}
	}
}
