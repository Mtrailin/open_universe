// VoxelMesher.cpp
//
// Dependency-free heightfield -> triangle mesh. See VoxelMesher.h for the
// design and the coordinate/winding conventions. No Unreal includes.

#include "VoxelMesher.h"

#include <cmath>

namespace VoxelBridge {

float HeightfieldGrid::MinTopZ() const
{
    float Min = 0.0f;
    bool First = true;
    for (size_t I = 0; I < TopZ.size(); ++I)
    {
        if (HasData[I] == 0) continue;
        if (First || TopZ[I] < Min) { Min = TopZ[I]; First = false; }
    }
    return Min;
}

float HeightfieldGrid::MaxTopZ() const
{
    float Max = 0.0f;
    bool First = true;
    for (size_t I = 0; I < TopZ.size(); ++I)
    {
        if (HasData[I] == 0) continue;
        if (First || TopZ[I] > Max) { Max = TopZ[I]; First = false; }
    }
    return Max;
}

namespace {

// Vertex position for column (Col, Row): cell centre, Z = surface height.
void VertexPos(const HeightfieldGrid& G, uint32_t Col, uint32_t Row,
               float& X, float& Y, float& Z)
{
    X = G.OriginX + ((float)Col + 0.5f) * G.CellSize;
    Y = G.OriginY - ((float)Row + 0.5f) * G.CellSize;
    Z = G.At(Col, Row);
}

// Slope in world X (east) at (Col, Row), from neighbours. One-sided at the
// border; 0 where no neighbour on either side holds data.
float SlopeX(const HeightfieldGrid& G, uint32_t Col, uint32_t Row)
{
    const bool L = Col > 0 && G.Has(Col - 1, Row);
    const bool R = Col + 1 < G.Cols && G.Has(Col + 1, Row);
    if (L && R) return (G.At(Col + 1, Row) - G.At(Col - 1, Row)) / (2.0f * G.CellSize);
    if (R) return (G.At(Col + 1, Row) - G.At(Col, Row)) / G.CellSize;
    if (L) return (G.At(Col, Row) - G.At(Col - 1, Row)) / G.CellSize;
    return 0.0f;
}

// Slope in world Y (north) at (Col, Row). Row increases SOUTH, so the
// northern neighbour is Row-1 and d/dY = (north - south) / distance.
float SlopeY(const HeightfieldGrid& G, uint32_t Col, uint32_t Row)
{
    const bool N = Row > 0 && G.Has(Col, Row - 1);
    const bool S = Row + 1 < G.Rows && G.Has(Col, Row + 1);
    if (N && S) return (G.At(Col, Row - 1) - G.At(Col, Row + 1)) / (2.0f * G.CellSize);
    if (N) return (G.At(Col, Row - 1) - G.At(Col, Row)) / G.CellSize;
    if (S) return (G.At(Col, Row) - G.At(Col, Row + 1)) / G.CellSize;
    return 0.0f;
}

} // namespace

bool MeshHeightfield(const HeightfieldGrid& Grid, float SkirtBottomZ, MeshData& Out)
{
    Out = MeshData();
    if (!Grid.IsValid()) return false;
    if (SkirtBottomZ >= Grid.MinTopZ()) return false;

    const uint32_t Cols = Grid.Cols;
    const uint32_t Rows = Grid.Rows;

    // One vertex per valid column; -1 where there is no data.
    std::vector<int32_t> Index((size_t)Cols * Rows, -1);
    for (uint32_t Row = 0; Row < Rows; ++Row)
    {
        for (uint32_t Col = 0; Col < Cols; ++Col)
        {
            if (!Grid.Has(Col, Row)) continue;
            const size_t I = (size_t)Row * Cols + Col;
            Index[I] = (int32_t)Out.VertexCount();

            float X, Y, Z;
            VertexPos(Grid, Col, Row, X, Y, Z);
            Out.Positions.push_back(X);
            Out.Positions.push_back(Y);
            Out.Positions.push_back(Z);

            // Normal from the local slope: n = normalize(-dz/dx, -dz/dy, 1).
            const float Sx = SlopeX(Grid, Col, Row);
            const float Sy = SlopeY(Grid, Col, Row);
            const float Len = std::sqrt(Sx * Sx + Sy * Sy + 1.0f);
            Out.Normals.push_back(-Sx / Len);
            Out.Normals.push_back(-Sy / Len);
            Out.Normals.push_back(1.0f / Len);

            Out.UVs.push_back(Cols > 1 ? (float)Col / (float)(Cols - 1) : 0.0f);
            Out.UVs.push_back(Rows > 1 ? (float)Row / (float)(Rows - 1) : 0.0f);
        }
    }

    auto At = [&](uint32_t Col, uint32_t Row) -> int32_t {
        return Index[(size_t)Row * Cols + Col];
    };

    // -- Top surface: 2 triangles per quad with 4 valid corners. --
    // Winding (v00, v01, v11) + (v00, v11, v10) is CCW seen from above,
    // so the face normal points +Z (verified by hand in test_mesher.cpp).
    for (uint32_t Row = 0; Row + 1 < Rows; ++Row)
    {
        for (uint32_t Col = 0; Col + 1 < Cols; ++Col)
        {
            const int32_t V00 = At(Col, Row);
            const int32_t V10 = At(Col + 1, Row);
            const int32_t V01 = At(Col, Row + 1);
            const int32_t V11 = At(Col + 1, Row + 1);
            if (V00 < 0 || V10 < 0 || V01 < 0 || V11 < 0) continue; // hole: drop the quad
            Out.Triangles.push_back((uint32_t)V00);
            Out.Triangles.push_back((uint32_t)V01);
            Out.Triangles.push_back((uint32_t)V11);
            Out.Triangles.push_back((uint32_t)V00);
            Out.Triangles.push_back((uint32_t)V11);
            Out.Triangles.push_back((uint32_t)V10);
            Out.SurfaceTriangleCount += 2;
        }
    }

    // -- Side skirts around the outer border, down to SkirtBottomZ. --
    // A skirt quad is (A, B, B', A') where A' and B' are A and B dropped to
    // SkirtBottomZ. North and east edges use winding (A,B,B'),(A,B',A');
    // south and west edges use the flipped winding so the face points
    // outwards. A segment is skipped when both columns sit at or below
    // the skirt bottom, or when either endpoint has no data.
    auto AddSkirt = [&](int32_t A, int32_t B, bool bFlip) {
        if (A < 0 || B < 0) return;
        const float ZA = Out.Positions[(size_t)A * 3 + 2];
        const float ZB = Out.Positions[(size_t)B * 3 + 2];
        if (ZA <= SkirtBottomZ && ZB <= SkirtBottomZ) return;
        const uint32_t A2 = Out.VertexCount();
        Out.Positions.push_back(Out.Positions[(size_t)A * 3 + 0]);
        Out.Positions.push_back(Out.Positions[(size_t)A * 3 + 1]);
        Out.Positions.push_back(SkirtBottomZ);
        Out.Normals.push_back(0.0f);
        Out.Normals.push_back(0.0f);
        Out.Normals.push_back(0.0f); // skirt normals are computed by the renderer
        Out.UVs.push_back(Out.UVs[(size_t)A * 2 + 0]);
        Out.UVs.push_back(Out.UVs[(size_t)A * 2 + 1]);
        const uint32_t B2 = Out.VertexCount();
        Out.Positions.push_back(Out.Positions[(size_t)B * 3 + 0]);
        Out.Positions.push_back(Out.Positions[(size_t)B * 3 + 1]);
        Out.Positions.push_back(SkirtBottomZ);
        Out.Normals.push_back(0.0f);
        Out.Normals.push_back(0.0f);
        Out.Normals.push_back(0.0f);
        Out.UVs.push_back(Out.UVs[(size_t)B * 2 + 0]);
        Out.UVs.push_back(Out.UVs[(size_t)B * 2 + 1]);
        if (!bFlip)
        {
            Out.Triangles.insert(Out.Triangles.end(),
                { (uint32_t)A, (uint32_t)B, B2, (uint32_t)A, B2, A2 });
        }
        else
        {
            Out.Triangles.insert(Out.Triangles.end(),
                { (uint32_t)A, B2, (uint32_t)B, (uint32_t)A, A2, B2 });
        }
        Out.SkirtTriangleCount += 2;
    };

    // North edge (row 0, west -> east), outward +Y.
    for (uint32_t Col = 0; Col + 1 < Cols; ++Col)
        AddSkirt(At(Col, 0), At(Col + 1, 0), false);
    // South edge (row Rows-1, west -> east), outward -Y.
    for (uint32_t Col = 0; Col + 1 < Cols; ++Col)
        AddSkirt(At(Col, Rows - 1), At(Col + 1, Rows - 1), true);
    // West edge (col 0, north -> south), outward -X.
    for (uint32_t Row = 0; Row + 1 < Rows; ++Row)
        AddSkirt(At(0, Row), At(0, Row + 1), true);
    // East edge (col Cols-1, north -> south), outward +X.
    for (uint32_t Row = 0; Row + 1 < Rows; ++Row)
        AddSkirt(At(Cols - 1, Row), At(Cols - 1, Row + 1), false);

    return true;
}

} // namespace VoxelBridge
