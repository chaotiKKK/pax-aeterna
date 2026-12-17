using UnrealBuildTool;

public class PaxGame : ModuleRules
{
	public PaxGame(ReadOnlyTargetRules Target) : base(Target)
	{
		PrivateDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "Launch", "PaxSim", "PaxNet", "InputCore", "ApplicationCore", "UMG", "Slate", "SlateCore" });
		if (Target.Platform == UnrealTargetPlatform.Win64)
		{
			PrivateDependencyModuleNames.Add("GameInputBase");
		}
		PrivateDependencyModuleNames.AddRange(new string[] { "HTTP", "Json" });
		if (Target.Platform == UnrealTargetPlatform.Win64 || Target.Platform == UnrealTargetPlatform.Android)
		{
			PrivateDependencyModuleNames.Add("OpenSSL");
			PrivateDependencyModuleNames.Add("zlib");
		}
		PrivateDependencyModuleNames.AddRange(new string[] { "RenderCore", "RHI", "EnhancedInput", "EngineSettings", "Niagara" });
	}
}
