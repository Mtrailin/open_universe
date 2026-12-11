// VoxelMeshGenerator.h
//
// The missing mesher classes the repo's UVoxelVolumeComponent.h references
// (UVoxelMeshGenerator) but nobody ever wrote.
//
// UHeightfieldMeshGenerator turns a UVoxelDataPacket (a heightfield surface)
// into a triangle mesh by calling the dependency-free core
// (VoxelBridge::MeshHeightfield in VoxelMesher.h, which lives in this
// module). The core emits positions in the heightfield frame (X east,
// Y north, absolute EPSG:3857); the wrapper converts them to UE world
// coordinates with the bridge convention: the packet's OriginXY (tile
// top-left) maps to UE (0,0), UE +X east, UE +Y south, Z up in metres.
//
// NOT COMPILED HERE. No Unreal Engine on this VM. Needs a UE 5.8 compile.

#pragma once

#include "CoreMinimal.h"
#include "VoxelDataPacket.h"
#include "VoxelMeshGenerator.generated.h"

class UVoxelDataPacket;

/** One generated mesh: vertices, normals, UVs, triangle indices. */
USTRUCT(BlueprintType)
struct FVoxelMeshData
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category = "Voxel|Mesh")
    TArray<FVector> Vertices;

    UPROPERTY(BlueprintReadOnly, Category = "Voxel|Mesh")
    TArray<FVector> Normals;

    UPROPERTY(BlueprintReadOnly, Category = "Voxel|Mesh")
    TArray<FVector2D> UVs;

    UPROPERTY(BlueprintReadOnly, Category = "Voxel|Mesh")
    TArray<int32> Triangles;

    bool IsEmpty() const { return Vertices.Num() == 0 || Triangles.Num() == 0; }
};

/** Abstract surface extractor: packet in, mesh out. */
UCLASS(Abstract, Blueprintable)
class VOXELWORLDCORE_API UVoxelMeshGenerator : public UObject
{
    GENERATED_BODY()

public:
    /** Generate a mesh from a loaded packet. Returns false when the packet
     *  holds no surface (empty region) or the packet type is unsupported. */
    virtual bool GenerateMesh(const UVoxelDataPacket* Packet, FVoxelMeshData& OutMesh) const
        PURE_VIRTUAL(UVoxelMeshGenerator::GenerateMesh, return false;);
};

/** Heightfield mesher: top surface + side skirts, no bottom cap.
 *  SkirtDepthBelowBase is how far below the packet's BaseZ the skirts run
 *  (metres); it hides the seam between neighbouring chunks. */
UCLASS(Blueprintable, meta = (DisplayName = "Heightfield Mesh Generator"))
class VOXELWORLDCORE_API UHeightfieldMeshGenerator : public UVoxelMeshGenerator
{
    GENERATED_BODY()

public:
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Meshing")
    float SkirtDepthBelowBase = 10.0f;

    virtual bool GenerateMesh(const UVoxelDataPacket* Packet, FVoxelMeshData& OutMesh) const override;
};
