using UnrealBuildTool;
using System.Collections.Generic;

public class PaxAeterna : TargetInfo
{
	public PaxAeterna(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.V2;
		ExtraModuleNames.AddRange(new string[] { "PaxSim", "PaxGame" });
	}
}

public class PaxAeternaEditor : TargetInfo
{
	public PaxAeternaEditor(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V2;
		ExtraModuleNames.AddRange(new string[] { "PaxSim", "PaxGame", "PaxEditor", "PaxTests" });
	}
}
