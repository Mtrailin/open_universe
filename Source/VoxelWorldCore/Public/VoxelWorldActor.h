// VoxelWorldActor.h
//
// The missing world actor the bridge notes reference (AVoxelWorldActor)
// but nobody ever wrote.
//
// Place one of these in the level. It owns the UVoxelVolumeComponent and
// registers the data sources assigned in the editor (elevation /
// bathymetry assets pointing at .vhf files) with it. The actor must sit
// at the world origin: mesh vertices are in UE world coordinates relative
// to the tile's top-left corner (see the bridge convention), so moving
// the actor would offset the terrain from its data.
//
// NOT COMPILED HERE. No Unreal Engine on this VM. Needs a UE 5.8 compile.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "VoxelWorldActor.generated.h"

class UVoxelVolumeComponent;
class UVoxelDataSourceBase;

/** Actor that owns a voxel volume and its data sources. Place in the level. */
UCLASS()
class VOXELWORLDCORE_API AVoxelWorldActor : public AActor
{
    GENERATED_BODY()

public:
    AVoxelWorldActor();

    /** The voxel volume. Created as a subobject. */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Voxel")
    TObjectPtr<UVoxelVolumeComponent> Volume;

    /** Data sources to register with the volume (e.g. a UElevationDataSource
     *  asset whose DataPath points at a .vhf, a UBathymetryDataSource). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Voxel")
    TArray<TObjectPtr<UVoxelDataSourceBase>> DataSources;

    /** Load a world region through the volume component. */
    UFUNCTION(BlueprintCallable, Category = "Voxel")
    void RequestRegion(const FBox& WorldBounds, float TargetResolution = 1.0f);

protected:
    virtual void BeginPlay() override;
};
