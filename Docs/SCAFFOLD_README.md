# Scaffold — what turns open_universe into a buildable UE 5.8 project

APPLIED AND PUSHED 2026-12-11, at Mike's explicit direction. This
scaffold and the voxel bridge were copied into the repo and pushed to
`main` on GitHub (commits `14432a6` and `b93d9b0`; engine-image tag
bump to `dev-5.8.3` in `4f19441`). Earlier versions of this file said
"STAGED, NOT APPLIED" — that was true when written on 2026-12-10 and
stopped being true the next day; the stale text was pushed unchanged
and has now been corrected. The code is still uncompiled in Unreal;
the first compile runs on a cloud VM (see `cloud/README.md`).

## What the repo was missing (from APPLY.md)

The repo is voxel C++ modules only: no `.uproject`, no `Target.cs`, no
`.Build.cs`, and the classes the headers reference (`UVoxelChunk`,
`UVoxelMeshGenerator`, `UVoxelFusionProcessor`, `UVoxelWorldSubsystem`,
`AVoxelWorldActor`) were never written. The bridge (`../ue/`, `../core/`)
closed the loader gaps; this scaffold closes the project gaps.

## What this folder adds (paths are repo-relative destinations)

| File here | Destination in the repo | What it is |
|---|---|---|
| `OpenUniverse.uproject` | repo root | Host project, UE 5.8, modules OpenUniverse + VoxelWorldCore + VoxelDataIngest |
| `Source/OpenUniverse.Target.cs` | `Source/` | Game target |
| `Source/OpenUniverseEditor.Target.cs` | `Source/` | Editor target |
| `Source/OpenUniverse/OpenUniverse.Build.cs` | `Source/OpenUniverse/` | Game module build rules |
| `Source/VoxelWorldCore/VoxelWorldCore.Build.cs` | `Source/VoxelWorldCore/` | Core module: Core, Engine, ProceduralMeshComponent |
| `Source/VoxelDataIngest/VoxelDataIngest.Build.cs` | `Source/VoxelDataIngest/` | Ingest module: depends on VoxelWorldCore (packet + source base) |
| `Source/VoxelWorldCore/Public/VoxelMeshGenerator.h` | `Source/VoxelWorldCore/Public/` | Abstract mesher + `UHeightfieldMeshGenerator` (wraps `core/VoxelMesher`) |
| `Source/VoxelWorldCore/Private/VoxelMeshGenerator.cpp` | `Source/VoxelWorldCore/Private/` | Wrapper implementation |
| `Source/VoxelWorldCore/Public/VoxelChunk.h` | `Source/VoxelWorldCore/Public/` | `UVoxelChunk`: one chunk's surface grid + its mesh component |
| `Source/VoxelWorldCore/Private/VoxelChunk.cpp` | `Source/VoxelWorldCore/Private/` | Chunk init |
| `Source/VoxelWorldCore/Public/VoxelFusionProcessor.h` | `Source/VoxelWorldCore/Public/` | `UVoxelFusionProcessor`: merges packets into chunks |
| `Source/VoxelWorldCore/Private/VoxelFusionProcessor.cpp` | `Source/VoxelWorldCore/Private/` | Fusion (adopt / overwrite / nearest-neighbour resample) |
| `Source/VoxelWorldCore/Private/VoxelVolumeComponent.cpp` | `Source/VoxelWorldCore/Private/` | Implements the repo's `UVoxelVolumeComponent.h`: sources -> packets -> chunks -> meshes |
| `Source/VoxelWorldCore/Public/VoxelWorldActor.h` | `Source/VoxelWorldCore/Public/` | `AVoxelWorldActor`: owns the volume component, registers data sources |
| `Source/VoxelWorldCore/Private/VoxelWorldActor.cpp` | `Source/VoxelWorldCore/Private/` | Actor implementation |
| `Source/VoxelWorldCore/Public/VoxelWorldSubsystem.h` | `Source/VoxelWorldCore/Public/` | `UVoxelWorldSubsystem`: finds/spawns the world actor |
| `Source/VoxelWorldCore/Private/VoxelWorldSubsystem.cpp` | `Source/VoxelWorldCore/Private/` | Subsystem implementation |
| `apply.sh` | — (run from `voxel-bridge/`) | Copies scaffold + bridge files into `repo/`; run 2026-12-11 to apply before pushing |

`apply.sh` also copied the bridge files per APPLY.md (`core/VoxelHeightfield`
into `Source/VoxelDataIngest/`, `core/VoxelMesher` into
`Source/VoxelWorldCore/`, `ue/VoxelDataPacket.h`,
`ue/VoxelDataSourceUtils.h`, the two loader replacements, and the
`tools/*.py` scripts into `Tools/`), and deletes the `UVOXELDATAPACKET`
sketch that `VoxelDataPacket.h` replaces.

## How the pieces wire together

```
AVoxelWorldActor (in the level)
  └─ UVoxelVolumeComponent
       ├─ DataSources: UElevationDataSource (.vhf path) / UBathymetryDataSource
       │    └─ LoadRegionAsync() -> UVoxelDataPacket (surface heights)
       ├─ UVoxelFusionProcessor: packet -> UVoxelChunk (one chunk per packet, v1)
       └─ UHeightfieldMeshGenerator: packet -> VoxelBridge::MeshHeightfield
            -> FVoxelMeshData -> UProceduralMeshComponent section on the chunk
```

Module dependency direction (no cycles): VoxelDataIngest depends on
VoxelWorldCore (packet header + source base). VoxelWorldCore depends on
nothing project-internal. That is why the dependency-free mesher core
(`core/VoxelMesher.h/.cpp`) lives in VoxelWorldCore, not VoxelDataIngest.

## Simplifications in v1 (documented, not hidden)

- One chunk per packet, keyed by the chunk containing the packet's bounds
  minimum corner at LOD 0. Multi-packet chunk tiling is a later step.
- One data source per chunk: the first registered source that
  `CanProvideData()` wins. The fusion processor can merge later packets
  into the same chunk, but v1 does not start a second load for a chunk
  that already has one in flight.
- The mesher emits a top surface + side skirts, no bottom cap, and
  no LOD morphing. `MaxLOD` is accepted but chunks are built at LOD 0.
- No streaming around the view yet (`StreamChunksAroundView` is a stub
  that does nothing); regions are loaded only when `RequestRegion` is
  called (e.g. from the actor or Blueprint).
- The volume component's world mapping is the bridge convention: the
  tile's top-left corner maps to UE world (0,0), UE +X east, UE +Y south,
  Z up in metres. See `ue/ElevationDataSource.cpp` in the bridge.

## First compile (on the UE 5.8 build machine)

See `cloud/README.md` in the repo. In short: clone, open the
`.uproject` in the UE 5.8 editor (or run the Docker build), fix
whatever UHT/UBT complains about — none of this has ever been through
the UE compiler — then create a `UElevationDataSource` asset pointing
at a `.vhf` from one real SRTM tile and call `RequestRegion` for the
tile's bounds.
