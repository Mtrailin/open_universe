// VoxelChunk.cpp
//
// UVoxelChunk implementation. See VoxelChunk.h.
// NOT COMPILED HERE. No Unreal Engine on this VM. Needs a UE 5.8 compile.

#include "VoxelChunk.h"
#include "VoxelDataPacket.h"

void UVoxelChunk::Init(const FVoxelChunkKey& InKey, int32 InGridWidth, int32 InGridHeight,
                       float InCellSize, const FVector2D& InOrigin, float InBaseZ)
{
    Key = InKey;
    GridWidth = InGridWidth;
    GridHeight = InGridHeight;
    CellSize = InCellSize;
    OriginXY = InOrigin;
    BaseZ = InBaseZ;
    SurfaceHeights.SetNumZeroed(InGridWidth * InGridHeight);
    ColumnHasData.SetNumZeroed(InGridWidth * InGridHeight);
    for (int32 I = 0; I < SurfaceHeights.Num(); ++I) SurfaceHeights[I] = InBaseZ;
    bDirty = true;
}

FBox UVoxelChunk::GetWorldBounds() const
{
    if (IsEmpty()) return FBox(ForceInit);
    // Tile top-left (OriginXY) maps to UE (0,0); +X east, +Y south.
    const float MinX = 0.0f;
    const float MinY = 0.0f;
    const float MaxX = (float)GridWidth * CellSize;
    const float MaxY = (float)GridHeight * CellSize;
    float MinZ = BaseZ;
    float MaxZ = BaseZ;
    for (int32 I = 0; I < SurfaceHeights.Num(); ++I)
    {
        if (ColumnHasData[I] == 0) continue;
        MinZ = FMath::Min(MinZ, SurfaceHeights[I]);
        MaxZ = FMath::Max(MaxZ, SurfaceHeights[I]);
    }
    return FBox(FVector(MinX, MinY, MinZ), FVector(MaxX, MaxY, MaxZ));
}

UVoxelDataPacket* UVoxelChunk::ToPacket(UObject* Outer) const
{
    UVoxelDataPacket* Packet = NewObject<UVoxelDataPacket>(Outer);
    Packet->Bounds = GetWorldBounds();
    Packet->Resolution = CellSize;
    Packet->SourceType = EVoxelSensorType::Custom;
    Packet->GridWidth = GridWidth;
    Packet->GridHeight = GridHeight;
    Packet->CellSize = CellSize;
    Packet->OriginXY = OriginXY;
    Packet->BaseZ = BaseZ;
    Packet->SurfaceHeights = SurfaceHeights;
    Packet->ColumnHasData = ColumnHasData;
    return Packet;
}
