// VoxelMeshGenerator.cpp
//
// UHeightfieldMeshGenerator implementation. Converts the packet's surface
// arrays into a VoxelBridge::HeightfieldGrid, runs the dependency-free
// mesher, and converts the result back into UE types, mapping the
// heightfield frame (X east, Y north, absolute EPSG:3857) to UE world
// (tile top-left -> (0,0), +X east, +Y south, Z up).
//
// NOT COMPILED HERE. No Unreal Engine on this VM. Needs a UE 5.8 compile.

#include "VoxelMeshGenerator.h"
#include "VoxelMesher.h"

bool UHeightfieldMeshGenerator::GenerateMesh(const UVoxelDataPacket* Packet, FVoxelMeshData& OutMesh) const
{
    OutMesh = FVoxelMeshData();
    if (!Packet || Packet->IsEmpty()) return false;
    if (Packet->GridWidth <= 0 || Packet->GridHeight <= 0) return false;

    VoxelBridge::HeightfieldGrid Grid;
    Grid.Cols = (uint32_t)Packet->GridWidth;
    Grid.Rows = (uint32_t)Packet->GridHeight;
    Grid.OriginX = Packet->OriginXY.X;
    Grid.OriginY = Packet->OriginXY.Y;
    Grid.CellSize = Packet->CellSize;
    Grid.BaseZ = Packet->BaseZ;
    Grid.TopZ.SetNum(Packet->SurfaceHeights.Num());
    Grid.HasData.SetNum(Packet->ColumnHasData.Num());
    for (int32 I = 0; I < Packet->SurfaceHeights.Num(); ++I)
        Grid.TopZ[I] = Packet->SurfaceHeights[I];
    for (int32 I = 0; I < Packet->ColumnHasData.Num(); ++I)
        Grid.HasData[I] = Packet->ColumnHasData[I];
    if (!Grid.IsValid()) return false;

    const float SkirtBottomZ = Packet->BaseZ - SkirtDepthBelowBase;
    VoxelBridge::MeshData CoreMesh;
    if (!VoxelBridge::MeshHeightfield(Grid, SkirtBottomZ, CoreMesh)) return false;
    if (CoreMesh.TriangleCount() == 0) return false;

    const int32 NumVerts = (int32)CoreMesh.VertexCount();
    OutMesh.Vertices.SetNum(NumVerts);
    OutMesh.Normals.SetNum(NumVerts);
    OutMesh.UVs.SetNum(NumVerts);
    for (int32 I = 0; I < NumVerts; ++I)
    {
        const float X = CoreMesh.Positions[I * 3 + 0];
        const float Y = CoreMesh.Positions[I * 3 + 1];
        const float Z = CoreMesh.Positions[I * 3 + 2];
        // Heightfield frame -> UE world: X relative to tile origin,
        // Y flipped (north -> -Y), Z unchanged.
        OutMesh.Vertices[I] = FVector(X - Packet->OriginXY.X, Packet->OriginXY.Y - Y, Z);
        OutMesh.Normals[I] = FVector(CoreMesh.Normals[I * 3 + 0],
                                     -CoreMesh.Normals[I * 3 + 1],
                                     CoreMesh.Normals[I * 3 + 2]);
        OutMesh.UVs[I] = FVector2D(CoreMesh.UVs[I * 2 + 0], CoreMesh.UVs[I * 2 + 1]);
    }
    OutMesh.Triangles.SetNum((int32)CoreMesh.Triangles.size());
    for (int32 I = 0; I < OutMesh.Triangles.Num(); ++I)
        OutMesh.Triangles[I] = (int32)CoreMesh.Triangles[I];
    return true;
}
