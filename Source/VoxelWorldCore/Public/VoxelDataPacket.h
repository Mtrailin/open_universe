// VoxelDataPacket.h
//
// REPLACEMENT for the sketch in the repo root file "UVOXELDATAPACKET".
// That file is a design sketch, not a compilable header: it declares a
// UVoxelDataPacket whose payload is a placeholder TArray<uint8> RawData,
// and no VoxelDataPacket.h exists anywhere in the repo (every
// VoxelDataIngest .cpp includes it, so the module does not compile as-is).
//
// This header replaces the placeholder with a real heightfield payload.
// It is the packet that the elevation / bathymetry loaders fill (see
// ElevationDataSource.cpp and BathymetryDataSource.cpp in this folder) and
// that UVoxelFusionProcessor / UVoxelVolumeComponent consume.
//
// NOT COMPILED HERE. There is no Unreal Engine on this VM, so this file
// has never been through UHT or the UE compiler. It needs a compile on a
// real UE 5.8 build machine before it can be trusted. See BRIDGE_README.md.

#pragma once

#include "CoreMinimal.h"
#include "VoxelDataSource.h"
#include "VoxelDataPacket.generated.h"

/**
 * One loaded region of voxel data, produced by a UVoxelDataSource and
 * consumed by UVoxelFusionProcessor / UVoxelVolumeComponent.
 *
 * For heightfield sources (elevation, bathymetry) the payload is a
 * column-based surface: one surface height per grid cell. Columns run
 * from BaseZ up to SurfaceHeights[i]. This is the same representation
 * the dependency-free core (core/VoxelHeightfield.h) produces as a
 * VoxelGrid; the loader copies it into this UObject.
 *
 * Coordinate frame: the grid is in the heightfield's own frame
 * (X east, Y north, metres, EPSG:3857), while Bounds is in UE world
 * coordinates (see the loader for the mapping convention).
 */
UCLASS(BlueprintType)
class VOXELWORLDCORE_API UVoxelDataPacket : public UObject
{
    GENERATED_BODY()

public:
    // World-space bounds of this packet (UE world coordinates, Z-up).
    UPROPERTY(BlueprintReadOnly, Category = "Voxel")
    FBox Bounds;

    // Metres per voxel (== the grid CellSize after resampling).
    UPROPERTY(BlueprintReadOnly, Category = "Voxel")
    float Resolution = 1.0f;

    // Which sensor produced this packet.
    UPROPERTY(BlueprintReadOnly, Category = "Voxel")
    EVoxelSensorType SourceType = EVoxelSensorType::Custom;

    // -- Heightfield payload (replaces the sketch's placeholder RawData) --

    // Grid size in cells (columns X, rows Y). Row 0 is the northernmost row.
    UPROPERTY(BlueprintReadOnly, Category = "Voxel|Heightfield")
    int32 GridWidth = 0;

    UPROPERTY(BlueprintReadOnly, Category = "Voxel|Heightfield")
    int32 GridHeight = 0;

    // Metres per cell (square cells). Equals Resolution.
    UPROPERTY(BlueprintReadOnly, Category = "Voxel|Heightfield")
    float CellSize = 1.0f;

    // Easting of the west edge of column 0, northing of the north edge of
    // row 0, in metres (EPSG:3857). The tile's top-left corner.
    UPROPERTY(BlueprintReadOnly, Category = "Voxel|Heightfield")
    FVector2D OriginXY = FVector2D::ZeroVector;

    // Bottom of every filled column (metres, Z-up). Columns run BaseZ ->
    // SurfaceHeights[i]. For elevation this is the tile minimum; for
    // bathymetry it is the deepest point (most negative).
    UPROPERTY(BlueprintReadOnly, Category = "Voxel|Heightfield")
    float BaseZ = 0.0f;

    // Surface height per cell (metres, Z-up), row-major, row 0 = north.
    // Size = GridWidth * GridHeight. A cell with ColumnHasData == 0 has no
    // surface and its SurfaceHeights entry is BaseZ.
    UPROPERTY(BlueprintReadOnly, Category = "Voxel|Heightfield")
    TArray<float> SurfaceHeights;

    // 1 when the cell holds a real surface, 0 when it was NoData.
    UPROPERTY(BlueprintReadOnly, Category = "Voxel|Heightfield")
    TArray<uint8> ColumnHasData;

    // Equivalent dense voxel count if this grid were expanded to cubic
    // voxels of edge Resolution. Useful for budgeting / logging.
    int64 GetFilledVoxelCount() const
    {
        if (Resolution <= 0.0f) return 0;
        int64 Total = 0;
        for (int32 I = 0; I < SurfaceHeights.Num(); ++I)
        {
            if (I >= ColumnHasData.Num() || ColumnHasData[I] == 0) continue;
            const float H = SurfaceHeights[I] - BaseZ;
            if (H > 0.0f) Total += (int64)FMath::CeilToInt(H / Resolution);
        }
        return Total;
    }

    // True when the packet carries no surface at all (empty region).
    bool IsEmpty() const { return GridWidth <= 0 || GridHeight <= 0 || SurfaceHeights.Num() == 0; }
};
