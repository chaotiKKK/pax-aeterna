using UnrealBuildTool;
using System.Collections.Generic;

public class PaxAeternaEditorTarget : TargetRules
{
	public PaxAeternaEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		BuildEnvironment = TargetBuildEnvironment.Shared;
		ExtraModuleNames.AddRange(new string[] { "PaxSim", "PaxGame", "PaxEditor", "PaxTests" });
	}
}
