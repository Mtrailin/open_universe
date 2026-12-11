// VoxelHeightfield.h
//
// Dependency-free heightfield reader + voxelizer for the open_universe
// NASA-to-voxel bridge.
//
// This file has NO Unreal Engine dependencies. It is the single source of
// truth for the ".vhf" normalized heightfield format and for the
// heightfield -> voxel-column math. The Unreal loaders (see ../ue/) include
// this file directly, and the standalone test (see ../test/) compiles it
// with a plain C++ compiler.
//
// Coordinate frame (documented, do not change silently):
//   * X increases east, Y increases north. Units are metres (EPSG:3857).
//   * Grid is width columns (X) by height rows (Y). Row 0 is the
//     northernmost row (top of the tile), matching GeoTIFF top-left origin.
//   * originX = easting of the WEST edge of column 0.
//   * originY = northing of the NORTH edge of row 0.
//   * Cell (col, row) covers:
//       X in [originX + col*cellSize, originX + (col+1)*cellSize)
//       Y in [originY - (row+1)*cellSize, originY - row*cellSize)
//   * Each value is a height in metres (elevation) or a depth in metres
//     (bathymetry, positive down) at the cell centre.
//
// ".vhf" binary format (little-endian, header = 36 bytes):
//   bytes  0-3   magic "VHF1"
//   bytes  4-7   uint32 width  (columns, X)
//   bytes  8-11  uint32 height (rows, Y)
//   bytes 12-15  float32 originX (metres, EPSG:3857)
//   bytes 16-19  float32 originY (metres, EPSG:3857)
//   bytes 20-23  float32 cellSize (metres, square cells)
//   bytes 24-27  float32 noData  (e.g. -9999)
//   bytes 28-31  float32 minValue (over valid cells)
//   bytes 32-35  float32 maxValue (over valid cells)
//   bytes 36..   width*height float32 values, row-major, row 0 = north.
//               A value equal to noData means "no data" for that cell.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace VoxelBridge {

// ---------------------------------------------------------------------------
// Heightfield
// ---------------------------------------------------------------------------

struct Heightfield
{
    uint32_t Width  = 0;   // columns (X)
    uint32_t Height = 0;   // rows    (Y)
    float OriginX   = 0.0f; // easting of west edge of column 0 (metres)
    float OriginY   = 0.0f; // northing of north edge of row 0 (metres)
    float CellSize  = 0.0f; // metres, square cells
    float NoData    = -9999.0f;
    float MinValue  = 0.0f; // over valid cells (as stored in the file)
    float MaxValue  = 0.0f; // over valid cells (as stored in the file)

    // Row-major values, row 0 = north. Size = Width * Height.
    std::vector<float> Values;

    // Load a .vhf file. Returns false (and leaves *this untouched on
    // failure to parse) if the file is missing, the magic is wrong, or the
    // payload is truncated.
    bool Load(const std::string& Path);

    // True when the grid is non-empty.
    bool IsValid() const { return Width > 0 && Height > 0 && Values.size() == (size_t)Width * Height; }

    // Value at (col, row). No bounds check; use IsValidCell for safety.
    float At(uint32_t Col, uint32_t Row) const { return Values[(size_t)Row * Width + Col]; }

    // True when (col,row) is in range and holds a real measurement.
    bool IsValidCell(uint32_t Col, uint32_t Row) const
    {
        return Col < Width && Row < Height && Values[(size_t)Row * Width + Col] != NoData;
    }

    // Fill NoData cells with the mean of their valid 4-neighbours, repeated
    // until no fillable cell remains (max 64 passes). Cells with no valid
    // neighbour at all are left as NoData. This is the "bFillNoData" behaviour
    // the UElevationDataSource header promises.
    void FillNoData();

    // Count of valid (non-NoData) cells.
    uint64_t ValidCellCount() const;
};

// ---------------------------------------------------------------------------
// Voxel grid (column-based surface representation)
// ---------------------------------------------------------------------------
//
// A heightfield becomes voxels by filling each column from BaseZ up to the
// surface height. We store one surface height per column rather than a dense
// 3D array: a dense grid for a whole tile would be far too large, and the
// meshers in this project (Surface Nets / Dual Contouring) extract a surface
// from the column tops. FilledVoxelCount() gives the equivalent dense count
// for a given voxel size, which is what the test verifies.

struct VoxelGrid
{
    uint32_t Cols = 0;     // columns (X)
    uint32_t Rows = 0;     // rows    (Y)
    float OriginX = 0.0f;  // easting of west edge of column 0 (metres)
    float OriginY = 0.0f;  // northing of north edge of row 0 (metres)
    float CellSize = 0.0f; // metres, square cells (== requested voxel size)

    // Surface height per column (metres, Z-up, same frame as the file).
    // Size = Cols * Rows, row-major, row 0 = north.
    std::vector<float> TopZ;

    // 1 when the column holds a real surface, 0 when it was NoData.
    std::vector<uint8_t> HasData;

    // Bottom of every filled column (metres). Columns run BaseZ -> TopZ.
    float BaseZ = 0.0f;

    bool IsValid() const { return Cols > 0 && Rows > 0 && TopZ.size() == (size_t)Cols * Rows; }

    // Equivalent dense voxel count if this grid were expanded to a 3D array
    // of cubic voxels of edge VoxelSize. A column of height H contributes
    // ceil((H - BaseZ) / VoxelSize) voxels. Columns without data contribute 0.
    uint64_t FilledVoxelCount(float VoxelSize) const;

    // Highest / lowest surface height over valid columns.
    float MinTopZ() const;
    float MaxTopZ() const;
    uint64_t ValidColumnCount() const;
};

// Convert a heightfield into a voxel grid.
//
//   Hf             source heightfield (already NoData-filled if desired)
//   TargetCellSize requested voxel size in metres. When it differs from the
//                  heightfield's native CellSize the grid is resampled by
//                  nearest neighbour (documented simplification; bilinear
//                  resampling is a TODO, see BRIDGE_README.md).
//   VerticalScale  multiplier applied to every height (UElevationDataSource
//                  VerticalScale; use for exaggeration, default 1.0).
//   BaseZ          bottom of every column in metres. Pass the tile minimum
//                  (or 0.0 for sea level) for elevation; pass the deepest
//                  value for bathymetry.
//   bInvertSign    when true, negate every height first. Bathymetry sources
//                  store depth as positive-down; negating turns it into
//                  Z-up (negative below sea level), which is what
//                  UBathymetryDataSource.bConvertToNegativeDepth promises.
//   Out            filled on success. Returns false when the input is invalid
//                  or TargetCellSize <= 0.
bool Voxelize(const Heightfield& Hf, float TargetCellSize, float VerticalScale,
              float BaseZ, bool bInvertSign, VoxelGrid& Out);

// Crop a heightfield to a world-space rectangle in the heightfield's own
// coordinate frame (X east, Y north, metres). Returns false when the rect
// does not intersect the grid at all. The result keeps the same CellSize,
// NoData and origin convention (origin = west edge of first kept column,
// north edge of first kept row). This is the math the UE loaders use to
// answer an FVoxelLoadRequest for a sub-region of a tile.
bool CropToBounds(const Heightfield& In, float MinX, float MinY, float MaxX, float MaxY,
                  Heightfield& Out);

} // namespace VoxelBridge
