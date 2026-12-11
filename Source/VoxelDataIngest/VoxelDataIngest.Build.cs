// VoxelDataIngest.Build.cs -- data-source module build rules.
// Depends on VoxelWorldCore for VoxelDataPacket.h and VoxelDataSource.h
// (every ingest .cpp includes them). The dependency-free heightfield core
// (VoxelHeightfield.h/.cpp) lives in this module and has no UE includes.
// NOT COMPILED HERE. Needs a UE 5.8 build machine.

using UnrealBuildTool;

public class VoxelDataIngest : ModuleRules
{
	public VoxelDataIngest(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"VoxelWorldCore"
		});
	}
}
