using UnrealBuildTool;

public class PaxAeterna : ModuleRules
{
	public PaxAeterna(ReadOnlyTargetRules Target) : base(Target)
	{
		PrivateDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "Launch", "InputCore" });
	}
}
