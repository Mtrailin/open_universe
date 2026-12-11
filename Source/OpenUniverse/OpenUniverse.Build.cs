// OpenUniverse.Build.cs -- game module build rules.
// NOT COMPILED HERE. Needs a UE 5.8 build machine.

using UnrealBuildTool;

public class OpenUniverse : ModuleRules
{
	public OpenUniverse(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"VoxelWorldCore",
			"VoxelDataIngest"
		});
	}
}
