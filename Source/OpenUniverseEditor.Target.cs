// OpenUniverseEditor.Target.cs -- editor target for the open_universe project.
// NOT COMPILED HERE. Needs a UE 5.8 build machine.

using UnrealBuildTool;

public class OpenUniverseEditorTarget : TargetRules
{
	public OpenUniverseEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V5;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new string[] { "OpenUniverse" });
	}
}
