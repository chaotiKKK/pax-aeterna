using UnrealBuildTool;

public class PaxSim : ModuleRules
{
	public PaxSim(ReadOnlyTargetRules Target) : base(Target)
	{
		PrivateDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "Launch" });
	}
}
