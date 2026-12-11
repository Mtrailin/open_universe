// OpenUniverse.Target.cs -- game target for the open_universe project.
// NOT COMPILED HERE. Needs a UE 5.8 build machine.

using UnrealBuildTool;

public class OpenUniverseTarget : TargetRules
{
	public OpenUniverseTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.V5;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new string[] { "OpenUniverse" });
	}
}
