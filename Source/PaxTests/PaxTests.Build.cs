using UnrealBuildTool;

public class PaxTests : ModuleRules
{
	public PaxTests(ReadOnlyTargetRules Target) : base(Target)
	{
		PrivateDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "UnrealEd", "PaxSim", "PaxGame", "PaxNet", "UMG", "InputCore", "SlateCore", "Json" });
		PrivateDependencyModuleNames.AddRange(new string[] { "RenderCore", "RHI", "Slate", "ApplicationCore", "Niagara", "HTTP", "EngineSettings" });
		if (Target.Platform == UnrealTargetPlatform.Win64)
		{
			PrivateDependencyModuleNames.Add("OpenSSL");
		}
	}
}
