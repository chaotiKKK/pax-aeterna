using System.IO;
using UnrealBuildTool;

public class PaxNet : ModuleRules
{
	public PaxNet(ReadOnlyTargetRules Target) : base(Target)
	{
		PrivateDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "Launch", "PaxSim" });

		// PaxNet haelt seine Header auf Modulebene (engine-frei), analog PaxSim.
		PublicIncludePaths.Add(ModuleDirectory);

		if (!Target.bUsePCHFiles)
		{
			ForceIncludeFiles.Add(Path.Combine(EngineDirectory, "Source", "Runtime", "Core", "Public", "CoreTypes.h"));
		}
	}
}