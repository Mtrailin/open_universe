// BathymetryDataSource.cpp
//
// REPLACEMENT for Source/VoxelDataIngest/BathymetryDataSource.cpp.
// Implements the TODO in the repo version: it actually loads the ocean
// floor grid and packs it into a UVoxelDataPacket.
//
// Same design as ElevationDataSource.cpp (see that file and
// BRIDGE_README.md): DataPath points to a .vhf file produced by
// tools/preprocess.py from a GEBCO / ETOPO bathymetry GeoTIFF or NetCDF
// export. Depths in the file are positive-down; when
// bConvertToNegativeDepth is set (the default) they are negated so the
// seafloor sits at negative Z, below sea level (Z = 0).
//
// World mapping convention: identical to the elevation loader -- the
// tile's top-left corner maps to UE world (0, 0), UE +X is east, UE +Y
// is south, UE Z is up in metres. See ElevationDataSource.cpp.
//
// NOT COMPILED HERE. No Unreal Engine on this VM. Needs a UE 5.8 compile.

#include "BathymetryDataSource.h"
#include "VoxelDataPacket.h"
#include "VoxelDataSourceUtils.h"
#include "VoxelHeightfield.h"

UBathymetryDataSource::UBathymetryDataSource()
{
    DisplayName = NSLOCTEXT("Voxel", "BathymetrySource", "Bathymetry");
}

TFuture<UVoxelDataPacket*> UBathymetryDataSource::LoadRegionAsync(const FVoxelLoadRequest& Request)
{
    return RunLoadAsync([this, Request]() -> UVoxelDataPacket*
    {
        UVoxelDataPacket* Packet = NewObject<UVoxelDataPacket>();
        Packet->Bounds = Request.WorldBounds;
        Packet->Resolution = Request.TargetResolution;
        Packet->SourceType = SensorType;

        if (DataPath.IsEmpty())
        {
            UE_LOG(LogTemp, Warning, TEXT("BathymetryDataSource: DataPath is empty"));
            return Packet;
        }

        // 1. Read the normalized heightfield (depths, positive down).
        VoxelBridge::Heightfield Hf;
        if (!Hf.Load(TCHAR_TO_UTF8(*DataPath)))
        {
            UE_LOG(LogTemp, Warning, TEXT("BathymetryDataSource: could not load %s (need a .vhf from preprocess.py)"), *DataPath);
            return Packet;
        }

        // 2. Crop the tile to the requested region. Same world mapping as
        //    the elevation loader: UE +X east, UE +Y south, tile top-left
        //    corner is UE (0, 0).
        const float MinX = Request.WorldBounds.Min.X + Hf.OriginX;
        const float MaxX = Request.WorldBounds.Max.X + Hf.OriginX;
        const float MinY = Hf.OriginY - Request.WorldBounds.Max.Y;
        const float MaxY = Hf.OriginY - Request.WorldBounds.Min.Y;
        VoxelBridge::Heightfield Crop;
        if (!VoxelBridge::CropToBounds(Hf, MinX, MinY, MaxX, MaxY, Crop))
        {
            return Packet; // region does not intersect this tile
        }

        // 3. Voxelize. Depths are positive-down in the file; negating them
        //    puts the seafloor at negative Z. BaseZ is the deepest point
        //    (most negative after inversion) so every column has
        //    non-negative height.
        const float BaseZ = bConvertToNegativeDepth ? -Crop.MaxValue : Crop.MinValue;
        VoxelBridge::VoxelGrid Grid;
        if (!VoxelBridge::Voxelize(Crop, Request.TargetResolution, 1.0f, BaseZ,
                                   bConvertToNegativeDepth, Grid))
        {
            UE_LOG(LogTemp, Warning, TEXT("BathymetryDataSource: voxelize failed for %s"), *DataPath);
            return Packet;
        }

        // 4. Pack into the UE packet. Bounds are UE world coordinates.
        const float UEMinX = Grid.OriginX - Hf.OriginX;
        const float UEMaxX = Grid.OriginX + Grid.Cols * Grid.CellSize - Hf.OriginX;
        const float UEMinY = Hf.OriginY - Grid.OriginY;
        const float UEMaxY = Hf.OriginY - Grid.OriginY + Grid.Rows * Grid.CellSize;
        Packet->Bounds = FBox(FVector(UEMinX, UEMinY, Grid.BaseZ),
                              FVector(UEMaxX, UEMaxY, Grid.MaxTopZ()));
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

        UE_LOG(LogTemp, Verbose, TEXT("BathymetryDataSource: %dx%d grid, %lld voxels, top %.1f..%.1f m"),
               Packet->GridWidth, Packet->GridHeight, Packet->GetFilledVoxelCount(),
               Grid.MinTopZ(), Grid.MaxTopZ());
        return Packet;
    });
}

bool UBathymetryDataSource::CanProvideData(const FBox& WorldBounds) const
{
    return !DataPath.IsEmpty();
}
