using UnrealBuildTool;

public class PaxEditor : ModuleRules
{
	public PaxEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PrivateDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "Slate", "SlateCore", "PaxGame" });
	}
}
