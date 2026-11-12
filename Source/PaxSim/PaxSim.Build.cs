using UnrealBuildTool;

public class PaxSim : ModuleRules
{
	public PaxSim(ReadOnlyTargetRules Target) : base(Target)
	{
		PrivateDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "Launch" });

		// PaxSim haelt seine Header auf Modulebene (kein Public-Ordner, engine-frei).
		// UBT nimmt das Modulverzeichnis sonst nur in die privaten Include-Pfade auf –
		// nachgeschaltete Module (PaxGame/PaxTests) koennen die Header dann nicht inkludieren.
		PublicIncludePaths.Add(ModuleDirectory);
	}
}
