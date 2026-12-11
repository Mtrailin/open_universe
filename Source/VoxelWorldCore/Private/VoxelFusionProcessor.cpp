// VoxelFusionProcessor.cpp
//
// UVoxelFusionProcessor implementation. See VoxelFusionProcessor.h.
// NOT COMPILED HERE. No Unreal Engine on this VM. Needs a UE 5.8 compile.

#include "VoxelFusionProcessor.h"
#include "VoxelChunk.h"
#include "VoxelDataPacket.h"

void UVoxelFusionProcessor::FusePacket(UVoxelDataPacket* Packet, UVoxelChunk* Chunk)
{
    if (!Packet || Packet->IsEmpty() || !Chunk) return;

    // Empty chunk adopts the packet's grid wholesale (keeping its own key).
    if (Chunk->IsEmpty())
    {
        Chunk->Init(Chunk->Key, Packet->GridWidth, Packet->GridHeight,
                    Packet->CellSize, Packet->OriginXY, Packet->BaseZ);
        Chunk->SurfaceHeights = Packet->SurfaceHeights;
        Chunk->ColumnHasData = Packet->ColumnHasData;
        Chunk->bDirty = true;
        return;
    }

    // Otherwise merge cell by cell. The packet and the chunk share the
    // EPSG:3857 frame, so a packet cell maps to a chunk cell by offset.
    // When resolutions differ, resample by nearest neighbour: each chunk
    // cell takes the packet cell whose centre is nearest its own centre.
    const float Cell = Chunk->CellSize;
    if (Cell <= 0.0f || Packet->CellSize <= 0.0f) return;

    for (int32 Row = 0; Row < Chunk->GridHeight; ++Row)
    {
        for (int32 Col = 0; Col < Chunk->GridWidth; ++Col)
        {
            // Centre of this chunk cell in the shared EPSG:3857 frame.
            const float X = Chunk->OriginXY.X + (Col + 0.5f) * Cell;
            const float Y = Chunk->OriginXY.Y - (Row + 0.5f) * Cell;
            // Nearest packet cell.
            const int32 PCol = FMath::FloorToInt((X - Packet->OriginXY.X) / Packet->CellSize);
            const int32 PRow = FMath::FloorToInt((Packet->OriginXY.Y - Y) / Packet->CellSize);
            if (PCol < 0 || PCol >= Packet->GridWidth || PRow < 0 || PRow >= Packet->GridHeight) continue;
            const int32 PI = PRow * Packet->GridWidth + PCol;
            if (Packet->ColumnHasData[PI] == 0) continue;
            const int32 CI = Row * Chunk->GridWidth + Col;
            Chunk->SurfaceHeights[CI] = Packet->SurfaceHeights[PI];
            Chunk->ColumnHasData[CI] = 1;
        }
    }
    Chunk->bDirty = true;
}
