// VoxelWorldCore.Build.cs -- core voxel module build rules.
// Depends on nothing project-internal (VoxelDataIngest depends on this
// module, not the other way round, so there is no module cycle).
// ProceduralMeshComponent is needed because UVoxelVolumeComponent renders
// chunk meshes through UProceduralMeshComponent sections.
// NOT COMPILED HERE. Needs a UE 5.8 build machine.

using UnrealBuildTool;

public class VoxelWorldCore : ModuleRules
{
	public VoxelWorldCore(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"ProceduralMeshComponent"
		});
	}
}
