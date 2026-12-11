// ElevationDataSource.cpp
//
// REPLACEMENT for Source/VoxelDataIngest/ElevationDataSource.cpp.
// Implements the TODO in the repo version: it actually loads the
// heightfield and packs it into a UVoxelDataPacket.
//
// Design (see BRIDGE_README.md for the full pipeline):
//   * DataPath points to a .vhf file produced by tools/preprocess.py from
//     a NASA GeoTIFF (e.g. SRTM). Raw GeoTIFFs are NOT read here -- GDAL
//     is kept out of the UE plugin on purpose, so the C++ side stays
//     dependency-free and readable.
//   * The .vhf is read by the dependency-free core (VoxelHeightfield.h,
//     core/VoxelHeightfield.cpp). That core file must be added to the
//     VoxelDataIngest module build (see APPLY.md); it has no UE includes.
//   * The requested UE world bounds are converted to the heightfield's
//     EPSG:3857 frame, the tile is cropped, NoData is filled when
//     bFillNoData is set, and the crop is voxelized at the requested
//     resolution with VerticalScale applied.
//
// World mapping convention (a project decision, documented here because
// the repo does not define one): the tile's top-left corner (its
// originX/originY in EPSG:3857) maps to UE world (0, 0). UE +X is east,
// UE +Y is south, UE Z is up in metres. So:
//     UE X = easting - OriginX
//     UE Y = OriginY - northing
// If the project later uses a lat/lon anchor or a different world origin,
// change the conversion in WorldToHeightfield() and HeightfieldToWorld()
// below -- the rest of the loader does not care.
//
// NOT COMPILED HERE. No Unreal Engine on this VM. Needs a UE 5.8 compile.

#include "ElevationDataSource.h"
#include "VoxelDataPacket.h"
#include "VoxelDataSourceUtils.h"
#include "VoxelHeightfield.h"

UElevationDataSource::UElevationDataSource()
{
    SensorType = EVoxelSensorType::Custom;
    DisplayName = NSLOCTEXT("Voxel", "ElevationSource", "Elevation (DEM/DSM/DTM)");
}

TFuture<UVoxelDataPacket*> UElevationDataSource::LoadRegionAsync(const FVoxelLoadRequest& Request)
{
    return RunLoadAsync([this, Request]() -> UVoxelDataPacket*
    {
        return LoadGeoTIFFRegion(Request.WorldBounds, Request.TargetResolution);
    });
}

bool UElevationDataSource::CanProvideData(const FBox& WorldBounds) const
{
    return !DataPath.IsEmpty();
}

namespace {

// Convert a UE world-space box to the heightfield's EPSG:3857 frame.
// OriginX/OriginY are the tile's top-left corner (see the file header).
void WorldToHeightfield(const FBox& World, float OriginX, float OriginY,
                        float& OutMinX, float& OutMinY, float& OutMaxX, float& OutMaxY)
{
    OutMinX = World.Min.X + OriginX;
    OutMaxX = World.Max.X + OriginX;
    OutMinY = OriginY - World.Max.Y; // UE MaxY (south) is the smallest northing
    OutMaxY = OriginY - World.Min.Y;
}

// Convert a voxel grid's extent back to UE world coordinates.
FBox HeightfieldToWorld(const VoxelBridge::VoxelGrid& Grid, float TileOriginX, float TileOriginY)
{
    const float MinX = Grid.OriginX - TileOriginX;
    const float MaxX = Grid.OriginX + Grid.Cols * Grid.CellSize - TileOriginX;
    const float MinY = TileOriginY - Grid.OriginY;
    const float MaxY = TileOriginY - Grid.OriginY + Grid.Rows * Grid.CellSize;
    return FBox(FVector(MinX, MinY, Grid.BaseZ),
                FVector(MaxX, MaxY, Grid.MaxTopZ()));
}

} // namespace

UVoxelDataPacket* UElevationDataSource::LoadGeoTIFFRegion(const FBox& Bounds, float Resolution) const
{
    UVoxelDataPacket* Packet = NewObject<UVoxelDataPacket>();
    Packet->Bounds = Bounds;
    Packet->Resolution = Resolution;
    Packet->SourceType = SensorType;

    if (DataPath.IsEmpty())
    {
        UE_LOG(LogTemp, Warning, TEXT("ElevationDataSource: DataPath is empty"));
        return Packet; // empty packet, not null
    }

    // 1. Read the normalized heightfield. This is the dependency-free core;
    //    the same code the standalone test verifies (see test/test_bridge.cpp).
    VoxelBridge::Heightfield Hf;
    if (!Hf.Load(TCHAR_TO_UTF8(*DataPath)))
    {
        UE_LOG(LogTemp, Warning, TEXT("ElevationDataSource: could not load %s (need a .vhf from preprocess.py)"), *DataPath);
        return Packet;
    }
    if (NoDataValue != Hf.NoData)
    {
        // The file's own NoData wins; the property is only a fallback for
        // files written without one. Log it so a mismatch is visible.
        UE_LOG(LogTemp, Verbose, TEXT("ElevationDataSource: file NoData %.1f, property NoData %.1f (using file)"),
               Hf.NoData, NoDataValue);
    }

    // 2. Crop the tile to the requested region.
    float MinX, MinY, MaxX, MaxY;
    WorldToHeightfield(Bounds, Hf.OriginX, Hf.OriginY, MinX, MinY, MaxX, MaxY);
    VoxelBridge::Heightfield Crop;
    if (!VoxelBridge::CropToBounds(Hf, MinX, MinY, MaxX, MaxY, Crop))
    {
        // Requested region does not intersect this tile. Empty packet.
        return Packet;
    }

    // 3. Fill NoData holes when requested (UElevationDataSource.bFillNoData).
    if (bFillNoData)
    {
        Crop.FillNoData();
    }

    // 4. Voxelize. BaseZ is the cropped tile minimum (in scaled metres) so
    //    every column has non-negative height. VerticalScale exaggerates.
    const float BaseZ = Crop.MinValue * VerticalScale;
    VoxelBridge::VoxelGrid Grid;
    if (!VoxelBridge::Voxelize(Crop, Resolution, VerticalScale, BaseZ, false, Grid))
    {
        UE_LOG(LogTemp, Warning, TEXT("ElevationDataSource: voxelize failed for %s"), *DataPath);
        return Packet;
    }

    // 5. Pack into the UE packet.
    Packet->Bounds = HeightfieldToWorld(Grid, Hf.OriginX, Hf.OriginY);
    Packet->Resolution = Grid.CellSize;
    Packet->GridWidth = (int32)Grid.Cols;
    Packet->GridHeight = (int32)Grid.Rows;
    Packet->CellSize = Grid.CellSize;
    Packet->OriginXY = FVector2D(Grid.OriginX, Grid.OriginY);
    Packet->BaseZ = Grid.BaseZ;
    Packet->SurfaceHeights.SetNumUninitialized((int32)Grid.TopZ.size());
    FMemory::Memcpy(Packet->SurfaceHeights.GetData(), Grid.TopZ.data(),
                    Grid.TopZ.size() * sizeof(float));
    Packet->ColumnHasData.SetNumUninitialized((int32)Grid.HasData.size());
    FMemory::Memcpy(Packet->ColumnHasData.GetData(), Grid.HasData.data(),
                    Grid.HasData.size() * sizeof(uint8));

    UE_LOG(LogTemp, Verbose, TEXT("ElevationDataSource: %dx%d grid, %lld voxels, top %.1f..%.1f m"),
           Packet->GridWidth, Packet->GridHeight, Packet->GetFilledVoxelCount(),
           Grid.MinTopZ(), Grid.MaxTopZ());
    return Packet;
}
