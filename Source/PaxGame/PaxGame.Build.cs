using UnrealBuildTool;

public class PaxGame : ModuleRules
{
	public PaxGame(ReadOnlyTargetRules Target) : base(Target)
	{
		PrivateDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "Launch", "PaxSim", "PaxNet", "InputCore", "UMG", "Slate", "SlateCore" });
	}
}
