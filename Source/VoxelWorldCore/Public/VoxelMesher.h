// VoxelMesher.h
//
// Dependency-free heightfield -> triangle-mesh conversion for the
// open_universe NASA-to-voxel bridge.
//
// This file has NO Unreal Engine dependencies. It is the meshing half of
// the bridge: the loaders (VoxelHeightfield) turn a .vhf heightfield into
// a column-based voxel grid, and this file turns that grid into a triangle
// mesh the Unreal side can render (via UProceduralMeshComponent).
//
// Design (same split as VoxelHeightfield.h): the mesh math lives here, in
// plain C++, so it can be unit-tested on this VM with a normal compiler.
// The Unreal wrapper (UVoxelMeshGenerator, in the scaffold) only converts
// a UVoxelDataPacket into a HeightfieldGrid and hands the resulting
// MeshData to the engine. The core file is deliberately independent of
// VoxelHeightfield.h: it takes a plain HeightfieldGrid, so it can live in
// the VoxelWorldCore module without creating a module cycle (VoxelDataIngest
// already depends on VoxelWorldCore for the packet header).
//
// Coordinate frame (same as the heightfield):
//   * X east, Y north, Z up, metres (EPSG:3857).
//   * Vertices sit at cell CENTRES: vertex (col,row) is at
//     (OriginX + (col+0.5)*CellSize, OriginY - (row+0.5)*CellSize, TopZ).
//     The mesh therefore spans (Cols-1)*CellSize by (Rows-1)*CellSize;
//     the outer half-cell ring of the tile is not covered by the top
//     surface. That is the honest reading of the .vhf format, whose values
//     are cell-centre measurements.
//   * Row 0 is the northernmost row.
//   * Triangle winding is CCW seen from above (+Z), so front faces point
//     up on the top surface and outwards on the skirts.
//
// Mesh contents:
//   * Top surface: 2 triangles per quad whose 4 corner columns all hold
//     data. A quad touching a NoData column is dropped entirely, leaving
//     an open hole (the loader's FillNoData is on by default, so holes are
//     normally filled before meshing; see BRIDGE_README.md).
//   * Side skirts: 2 triangles per outer-border edge segment, from the
//     border vertices straight down to SkirtBottomZ, so neighbouring
//     chunks tile without a visible gap at their seam. A segment is
//     skipped when both of its columns are at or below SkirtBottomZ.
//   * No bottom cap: the underside of a terrain chunk is never seen.
//   * Vertex normals from central differences on TopZ (one-sided at the
//     border, (0,0,1) where a neighbour is missing).

#pragma once

#include <cstdint>
#include <vector>

namespace VoxelBridge {

// ---------------------------------------------------------------------------
// HeightfieldGrid -- plain mesh input (no dependency on VoxelHeightfield.h)
// ---------------------------------------------------------------------------

struct HeightfieldGrid
{
    uint32_t Cols = 0;     // columns (X)
    uint32_t Rows = 0;     // rows    (Y)
    float OriginX = 0.0f;  // easting of the west edge of column 0 (metres)
    float OriginY = 0.0f;  // northing of the north edge of row 0 (metres)
    float CellSize = 0.0f; // metres, square cells
    float BaseZ = 0.0f;    // bottom of every column (metres)

    // Surface height per column (metres, Z-up), row-major, row 0 = north.
    // Size = Cols * Rows.
    std::vector<float> TopZ;

    // 1 when the column holds a real surface, 0 when it was NoData.
    std::vector<uint8_t> HasData;

    bool IsValid() const
    {
        return Cols > 0 && Rows > 0 && CellSize > 0.0f &&
               TopZ.size() == (size_t)Cols * Rows &&
               HasData.size() == (size_t)Cols * Rows;
    }

    float At(uint32_t Col, uint32_t Row) const { return TopZ[(size_t)Row * Cols + Col]; }
    bool Has(uint32_t Col, uint32_t Row) const
    {
        return Col < Cols && Row < Rows && HasData[(size_t)Row * Cols + Col] != 0;
    }

    float MinTopZ() const;
    float MaxTopZ() const;
};

// ---------------------------------------------------------------------------
// MeshData -- triangle mesh output
// ---------------------------------------------------------------------------

struct MeshData
{
    std::vector<float> Positions;   // xyz per vertex
    std::vector<float> Normals;     // xyz per vertex (unit length)
    std::vector<float> UVs;         // uv per vertex
    std::vector<uint32_t> Triangles; // 3 vertex indices per triangle

    uint32_t SurfaceTriangleCount = 0;
    uint32_t SkirtTriangleCount = 0;

    uint32_t VertexCount() const { return (uint32_t)(Positions.size() / 3); }
    uint32_t TriangleCount() const { return (uint32_t)(Triangles.size() / 3); }
};

// Mesh a heightfield grid into triangles (top surface + side skirts).
// SkirtBottomZ is the absolute Z the skirts run down to; it must be below
// the lowest surface height, otherwise there is nothing to skirt and the
// function returns false. Returns false when the grid is invalid.
bool MeshHeightfield(const HeightfieldGrid& Grid, float SkirtBottomZ, MeshData& Out);

} // namespace VoxelBridge
