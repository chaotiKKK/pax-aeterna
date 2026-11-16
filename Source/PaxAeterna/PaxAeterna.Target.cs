using UnrealBuildTool;
using System.Collections.Generic;

public class PaxAeternaTarget : TargetRules
{
	public PaxAeternaTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		BuildEnvironment = TargetBuildEnvironment.Shared;
		LaunchModuleName = "PaxAeterna";
		ExtraModuleNames.AddRange(new string[] { "PaxAeterna", "PaxSim", "PaxGame", "PaxNet" });
	}
}
