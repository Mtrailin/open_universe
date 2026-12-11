// VoxelChunk.h
//
// The missing chunk class the repo's UVoxelVolumeComponent.h references
// (UVoxelChunk) but nobody ever wrote.
//
// A chunk is one tile of the sparse volume: a heightfield surface grid
// (one surface height per column, same representation as UVoxelDataPacket)
// plus the procedural mesh component that renders it. The volume
// component owns the chunks; the fusion processor fills them.
//
// NOT COMPILED HERE. No Unreal Engine on this VM. Needs a UE 5.8 compile.

#pragma once

#include "CoreMinimal.h"
#include "VoxelVolumeComponent.h"
#include "VoxelChunk.generated.h"

class UProceduralMeshComponent;
class UVoxelDataPacket;

/**
 * One chunk of the voxel volume. v1 holds a heightfield surface (the
 * packet representation); a dense 3D voxel store is a later step if the
 * project needs overhangs or caves, which a heightfield cannot express.
 */
UCLASS(BlueprintType)
class VOXELWORLDCORE_API UVoxelChunk : public UObject
{
    GENERATED_BODY()

public:
    /** Chunk key (grid coordinate + LOD) this chunk belongs to. */
    UPROPERTY(BlueprintReadOnly, Category = "Voxel|Chunk")
    FVoxelChunkKey Key;

    /** Grid size in cells (columns X, rows Y). Row 0 is the northernmost row. */
    UPROPERTY(BlueprintReadOnly, Category = "Voxel|Chunk")
    int32 GridWidth = 0;

    UPROPERTY(BlueprintReadOnly, Category = "Voxel|Chunk")
    int32 GridHeight = 0;

    /** Metres per cell (square cells). */
    UPROPERTY(BlueprintReadOnly, Category = "Voxel|Chunk")
    float CellSize = 1.0f;

    /** Easting of the west edge of column 0, northing of the north edge of
     *  row 0, in metres (EPSG:3857). The tile's top-left corner. */
    UPROPERTY(BlueprintReadOnly, Category = "Voxel|Chunk")
    FVector2D OriginXY = FVector2D::ZeroVector;

    /** Bottom of every filled column (metres, Z-up). */
    UPROPERTY(BlueprintReadOnly, Category = "Voxel|Chunk")
    float BaseZ = 0.0f;

    /** Surface height per cell (metres, Z-up), row-major. */
    UPROPERTY(BlueprintReadOnly, Category = "Voxel|Chunk")
    TArray<float> SurfaceHeights;

    /** 1 when the cell holds a real surface, 0 when it was NoData. */
    UPROPERTY(BlueprintReadOnly, Category = "Voxel|Chunk")
    TArray<uint8> ColumnHasData;

    /** True when the chunk's mesh needs rebuilding. */
    UPROPERTY(BlueprintReadOnly, Category = "Voxel|Chunk")
    bool bDirty = true;

    /** The procedural mesh component rendering this chunk (created by the
     *  volume component when the chunk is first meshed). */
    UPROPERTY()
    TObjectPtr<UProceduralMeshComponent> MeshComponent;

    /** Initialise an empty chunk grid. Call once, when the chunk is created. */
    void Init(const FVoxelChunkKey& InKey, int32 InGridWidth, int32 InGridHeight,
              float InCellSize, const FVector2D& InOrigin, float InBaseZ);

    bool IsEmpty() const { return GridWidth <= 0 || GridHeight <= 0 || SurfaceHeights.Num() == 0; }

    /** World-space bounds of this chunk in UE coordinates (tile top-left
     *  maps to (0,0), +X east, +Y south, Z up). */
    FBox GetWorldBounds() const;

    /** Build a transient packet carrying this chunk's surface, so the
     *  mesh generator (which consumes packets) can mesh a fused chunk.
     *  The packet is owned by Outer and is only valid until the next GC
     *  pass unless something holds a reference to it. */
    UVoxelDataPacket* ToPacket(UObject* Outer) const;
};
