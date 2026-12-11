// VoxelWorldSubsystem.h
//
// The missing world subsystem the bridge notes reference
// (UVoxelWorldSubsystem) but nobody ever wrote.
//
// Convenience access to the world's voxel volume: finds the
// AVoxelWorldActor in the current world, spawning one at the origin if
// there is none yet.
//
// NOT COMPILED HERE. No Unreal Engine on this VM. Needs a UE 5.8 compile.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "VoxelWorldSubsystem.generated.h"

class AVoxelWorldActor;
class UVoxelVolumeComponent;

/** World subsystem: access to the voxel world for the current world. */
UCLASS()
class VOXELWORLDCORE_API UVoxelWorldSubsystem : public UWorldSubsystem
{
    GENERATED_BODY()

public:
    /** The world actor, spawned at the origin if none exists yet. */
    UFUNCTION(BlueprintCallable, Category = "Voxel")
    AVoxelWorldActor* GetVoxelWorldActor();

    /** The volume component on the world actor (null if there is none). */
    UFUNCTION(BlueprintCallable, Category = "Voxel")
    UVoxelVolumeComponent* GetVolumeComponent();
};
