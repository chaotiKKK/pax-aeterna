using UnrealBuildTool;

public class PaxTests : ModuleRules
{
	public PaxTests(ReadOnlyTargetRules Target) : base(Target)
	{
		PrivateDependencyModuleNames.AddRange(new string[] { "Core" });
	}
}
