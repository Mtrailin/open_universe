// VoxelVolumeComponent.cpp
//
// Implementation of the repo's UVoxelVolumeComponent.h. This is the class
// that was only a header: it owns the sparse volume, asks the registered
// data sources for regions, fuses the returned packets into chunks, and
// meshes dirty chunks through the mesh generator.
//
// Flow:
//   RequestRegion(Bounds)
//     -> for each overlapped chunk key (LOD 0): first source that
//        CanProvideData() starts LoadRegionAsync(); the future is stored
//        in ActiveLoads.
//   TickComponent()
//     -> ready futures are collected and handed to OnDataPacketReceived().
//   OnDataPacketReceived(Key, Packet)
//     -> fusion processor merges the packet into the chunk; the chunk is
//        marked dirty.
//   ProcessDirtyChunks()
//     -> the mesh generator turns each dirty chunk (via a transient packet)
//        into an FVoxelMeshData, which is written into the chunk's
//        UProceduralMeshComponent section.
//
// v1 simplifications (see scaffold/README.md): one chunk per packet,
// one source per chunk, LOD 0 only, no view-based streaming. The world
// actor that owns this component must sit at the origin: mesh vertices
// are in UE world coordinates relative to the tile's top-left corner.
//
// NOT COMPILED HERE. No Unreal Engine on this VM. Needs a UE 5.8 compile.

#include "VoxelVolumeComponent.h"
#include "VoxelChunk.h"
#include "VoxelDataPacket.h"
#include "VoxelFusionProcessor.h"
#include "VoxelMeshGenerator.h"
#include "Async/Async.h"
#include "ProceduralMeshComponent.h"

UVoxelVolumeComponent::UVoxelVolumeComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = true;
}

void UVoxelVolumeComponent::BeginPlay()
{
    Super::BeginPlay();

    if (!MeshGenerator)
    {
        if (MeshGeneratorClass)
        {
            MeshGenerator = NewObject<UVoxelMeshGenerator>(this, MeshGeneratorClass);
        }
        else
        {
            MeshGenerator = NewObject<UHeightfieldMeshGenerator>(this);
        }
    }
    if (!FusionProcessor)
    {
        FusionProcessor = NewObject<UVoxelFusionProcessor>(this);
    }
}

void UVoxelVolumeComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    ActiveLoads.Empty();
    DirtyChunks.Empty();
    Super::EndPlay(EndPlayReason);
}

void UVoxelVolumeComponent::TickComponent(float DeltaTime, ELevelTick TickType,
                                          FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

    // Collect the futures that finished, then hand them over. (Collect
    // first: OnDataPacketReceived mutates ActiveLoads via RequestRegion
    // chains, so the map must not be iterated while it changes.)
    TArray<FVoxelChunkKey> ReadyKeys;
    for (auto& Pair : ActiveLoads)
    {
        if (Pair.Value.IsReady()) ReadyKeys.Add(Pair.Key);
    }
    for (const FVoxelChunkKey& Key : ReadyKeys)
    {
        TFuture<UVoxelDataPacket*> Future = MoveTemp(ActiveLoads[Key]);
        ActiveLoads.Remove(Key);
        UVoxelDataPacket* Packet = Future.Get();
        OnDataPacketReceived(Key, Packet);
    }
}

void UVoxelVolumeComponent::RegisterDataSource(TScriptInterface<IVoxelDataSource> Source)
{
    if (Source.GetInterface() != nullptr && !DataSources.Contains(Source))
    {
        DataSources.Add(Source);
    }
}

void UVoxelVolumeComponent::UnregisterDataSource(TScriptInterface<IVoxelDataSource> Source)
{
    DataSources.Remove(Source);
}

void UVoxelVolumeComponent::RequestRegion(const FBox& WorldBounds, float TargetResolution, bool bForce)
{
    if (DataSources.Num() == 0) return;

    const int32 LOD = 0;
    const float ChunkWorldSize = (float)ChunkSize * GetVoxelSizeAtLOD(LOD);
    if (ChunkWorldSize <= 0.0f) return;

    const FVoxelChunkKey MinKey = WorldToChunkKey(WorldBounds.Min, LOD);
    // Max is exclusive in FBox; step one voxel back so a bounds that ends
    // exactly on a chunk border does not load the next chunk.
    const FVoxelChunkKey MaxKey = WorldToChunkKey(WorldBounds.Max - FVector(0.01f, 0.01f, 0.0f), LOD);

    for (int32 CX = MinKey.Coord.X; CX <= MaxKey.Coord.X; ++CX)
    {
        for (int32 CY = MinKey.Coord.Y; CY <= MaxKey.Coord.Y; ++CY)
        {
            FVoxelChunkKey Key;
            Key.Coord = FIntVector(CX, CY, 0);
            Key.LOD = LOD;

            if (!bForce && ActiveLoads.Contains(Key)) continue;
            if (!bForce && LoadedChunks.Contains(Key)) continue;

            // Chunk bounds in UE world coordinates. Z is a wide range:
            // heightfield loaders crop by X/Y; height is data-driven.
            const FVector ChunkMin((float)CX * ChunkWorldSize, (float)CY * ChunkWorldSize, -1000000.0f);
            const FVector ChunkMax((float)(CX + 1) * ChunkWorldSize, (float)(CY + 1) * ChunkWorldSize, 1000000.0f);

            // First source that can provide data for this chunk wins (v1).
            for (const TScriptInterface<IVoxelDataSource>& Source : DataSources)
            {
                IVoxelDataSource* Iface = Source.GetInterface();
                if (!Iface || !Iface->CanProvideData(FBox(ChunkMin, ChunkMax))) continue;

                FVoxelLoadRequest Request;
                Request.WorldBounds = FBox(ChunkMin, ChunkMax);
                Request.TargetResolution = TargetResolution;
                Request.PreferredLOD = LOD;
                Request.bForceReload = bForce;

                TFuture<UVoxelDataPacket*> Future = Iface->LoadRegionAsync(Request);
                ActiveLoads.Emplace(Key, MoveTemp(Future));
                break;
            }
        }
    }
}

void UVoxelVolumeComponent::ForceRebuildAll()
{
    for (auto& Pair : LoadedChunks)
    {
        DirtyChunks.Add(Pair.Key);
    }
    ProcessDirtyChunks();
}

float UVoxelVolumeComponent::GetVoxelSizeAtLOD(int32 LOD) const
{
    if (LOD <= 0) return VoxelSize;
    return VoxelSize * (float)(1 << FMath::Min(LOD, 30));
}

FVoxelChunkKey UVoxelVolumeComponent::WorldToChunkKey(const FVector& WorldPos, int32 LOD) const
{
    FVoxelChunkKey Key;
    const float ChunkWorldSize = (float)ChunkSize * GetVoxelSizeAtLOD(LOD);
    Key.Coord.X = FMath::FloorToInt(WorldPos.X / ChunkWorldSize);
    Key.Coord.Y = FMath::FloorToInt(WorldPos.Y / ChunkWorldSize);
    Key.Coord.Z = 0;
    Key.LOD = LOD;
    return Key;
}

UVoxelChunk* UVoxelVolumeComponent::FindChunk(const FVoxelChunkKey& Key) const
{
    TObjectPtr<UVoxelChunk> const* Found = LoadedChunks.Find(Key);
    return Found ? *Found : nullptr;
}

UVoxelChunk* UVoxelVolumeComponent::GetOrCreateChunk(const FVoxelChunkKey& Key)
{
    if (UVoxelChunk* Existing = FindChunk(Key)) return Existing;
    UVoxelChunk* Chunk = NewObject<UVoxelChunk>(this);
    Chunk->Key = Key;
    LoadedChunks.Add(Key, Chunk);
    return Chunk;
}

void UVoxelVolumeComponent::OnDataPacketReceived(const FVoxelChunkKey& Key, UVoxelDataPacket* Packet)
{
    if (!Packet || Packet->IsEmpty()) return;

    UVoxelChunk* Chunk = GetOrCreateChunk(Key);
    if (!Chunk) return;

    if (FusionProcessor)
    {
        FusionProcessor->FusePacket(Packet, Chunk);
    }
    else
    {
        // No fusion processor (should not happen: BeginPlay creates a
        // default one). Fall back to adopting the packet wholesale.
        Chunk->Init(Key, Packet->GridWidth, Packet->GridHeight,
                    Packet->CellSize, Packet->OriginXY, Packet->BaseZ);
        Chunk->SurfaceHeights = Packet->SurfaceHeights;
        Chunk->ColumnHasData = Packet->ColumnHasData;
        Chunk->bDirty = true;
    }

    DirtyChunks.Add(Key);
    ProcessDirtyChunks();
    // The packet was copied into the chunk; nothing holds a reference to
    // it after this, so the garbage collector may reclaim it.
}

void UVoxelVolumeComponent::ProcessDirtyChunks()
{
    if (!MeshGenerator) return;

    for (const FVoxelChunkKey& Key : DirtyChunks)
    {
        UVoxelChunk* Chunk = FindChunk(Key);
        if (!Chunk || Chunk->IsEmpty() || !Chunk->bDirty) continue;

        // The mesh generator consumes packets; the chunk is the fused
        // store, so build a transient packet from it for meshing.
        UVoxelDataPacket* Packet = Chunk->ToPacket(this);
        FVoxelMeshData MeshData;
        if (!MeshGenerator->GenerateMesh(Packet, MeshData) || MeshData.IsEmpty())
        {
            Chunk->bDirty = false;
            continue;
        }

        if (!Chunk->MeshComponent)
        {
            AActor* Owner = GetOwner();
            UProceduralMeshComponent* PMC = NewObject<UProceduralMeshComponent>(Owner ? Owner : this);
            PMC->RegisterComponent();
            if (Owner && Owner->GetRootComponent())
            {
                PMC->AttachToComponent(Owner->GetRootComponent(),
                                       FAttachmentTransformRules::KeepRelativeTransform);
            }
            Chunk->MeshComponent = PMC;
        }

        Chunk->MeshComponent->CreateMeshSection_LinearColor(
            0, MeshData.Vertices, MeshData.Triangles, MeshData.Normals, MeshData.UVs,
            TArray<FLinearColor>(), TArray<FProcMeshTangent>(), /*bCreateCollision=*/ true);
        Chunk->bDirty = false;
    }
    DirtyChunks.Empty();
}

void UVoxelVolumeComponent::StreamChunksAroundView()
{
    // TODO (v1): no view-based streaming. Regions load only when
    // RequestRegion() is called. A later step can query the player camera
    // here and call RequestRegion() for the chunks around it.
}
