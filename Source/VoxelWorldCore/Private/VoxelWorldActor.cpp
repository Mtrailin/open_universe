// VoxelWorldActor.cpp
//
// AVoxelWorldActor implementation. See VoxelWorldActor.h.
// NOT COMPILED HERE. No Unreal Engine on this VM. Needs a UE 5.8 compile.

#include "VoxelWorldActor.h"
#include "VoxelVolumeComponent.h"
#include "VoxelDataSource.h"

AVoxelWorldActor::AVoxelWorldActor()
{
    // The volume is a plain actor component, not a scene component, so it
    // cannot be the root: give the actor a scene root and let the volume
    // hang off it.
    USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    RootComponent = Root;
    Volume = CreateDefaultSubobject<UVoxelVolumeComponent>(TEXT("VoxelVolume"));
}

void AVoxelWorldActor::BeginPlay()
{
    Super::BeginPlay();

    if (!Volume) return;
    for (UVoxelDataSourceBase* Source : DataSources)
    {
        if (Source) Volume->RegisterDataSource(Source);
    }
}

void AVoxelWorldActor::RequestRegion(const FBox& WorldBounds, float TargetResolution)
{
    if (Volume) Volume->RequestRegion(WorldBounds, TargetResolution, false);
}
