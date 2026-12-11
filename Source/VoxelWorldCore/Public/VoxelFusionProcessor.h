// VoxelFusionProcessor.h
//
// The missing fusion class the repo's UVoxelVolumeComponent.h references
// (UVoxelFusionProcessor) but nobody ever wrote.
//
// The fusion processor merges loaded packets into chunks. v1 is
// heightfield-only: a packet's surface heights are written into the
// chunk's grid. The first packet a chunk receives adopts the chunk's grid
// (size, cell size, origin); later packets overwrite the cells they cover
// where they hold data, resampling by nearest neighbour when their
// resolution differs from the chunk's.
//
// NOT COMPILED HERE. No Unreal Engine on this VM. Needs a UE 5.8 compile.

#pragma once

#include "CoreMinimal.h"
#include "VoxelFusionProcessor.generated.h"

class UVoxelDataPacket;
class UVoxelChunk;

/** Merges loaded data packets into volume chunks. */
UCLASS(Blueprintable)
class VOXELWORLDCORE_API UVoxelFusionProcessor : public UObject
{
    GENERATED_BODY()

public:
    /** Merge a packet's surface into a chunk. The chunk must already be
     *  initialised (UVoxelChunk::Init) or empty; an empty chunk adopts the
     *  packet's grid. Marks the chunk dirty. */
    virtual void FusePacket(UVoxelDataPacket* Packet, UVoxelChunk* Chunk);
};
