# Open Universe — Build Report (2026-12-10)

What was built on this VM, what was tested, what is blocked, and the
exact next steps. Everything lives in `~/workspace/voxel-bridge/`.
Nothing was pushed to GitHub, nothing was spent, no keys were used,
no huge datasets were downloaded, and Mike's machines were not contacted.

> **Update 2026-12-11:** The paragraph above and every "staged, not
> applied / nothing pushed" statement in this report describe the state
> on 2026-12-10, when it was written. On 2026-12-11, at Mike's explicit
> direction, the scaffold was applied to the repo and pushed to
> `main` on GitHub (commits `14432a6` and `b93d9b0`), followed by an
> engine-image tag bump to `dev-5.8.3` and a cloud README refresh
> (commit `4f19441`). The code is still uncompiled in Unreal; the first
> compile on a cloud VM is the next step. Where this report and that
> update disagree, the update is the current truth.

## 1. What was built

### 1.1 The bridge (already existed; re-verified, then extended)

`BRIDGE_README.md` and `APPLY.md` are the design record. The shape:
GDAL stays out of the plugin; `tools/preprocess.py` converts NASA
GeoTIFF to a small binary `.vhf` heightfield (36-byte header + float32
grid); the C++ reads only `.vhf`, so it is dependency-free. Elevation
and bathymetry loaders were already complete; hyperspectral / ocean /
soil / geophysical are documented TODOs.

**New this run — the mesher core** (`core/VoxelMesher.h`,
`core/VoxelMesher.cpp`, `test/test_mesher.cpp`): heightfield -> mesh.
Plain `HeightfieldGrid` input (no `VoxelHeightfield.h` dependency, so
it can live in VoxelWorldCore without a module cycle). Vertices at cell
centres, winding CCW from above (+Z), 2 triangles per quad, quads
touching a NoData column are dropped (leaving a hole), side skirts down
to `SkirtBottomZ`, no bottom cap, normals from central differences.

### 1.2 The scaffold (STAGED in `scaffold/`, NOT applied — see §4)

Turns the repo from "collection of TODO stubs" into a buildable UE 5.8
game project. It is a **game project, not a `.uplugin`** — the world
code is game code, and a project is simpler to open, build, and ship
than a plugin.

- `scaffold/OpenUniverse.uproject` (UE 5.8)
- `scaffold/Source/OpenUniverse.Target.cs`, `OpenUniverseEditor.Target.cs`
- `scaffold/Source/OpenUniverse/OpenUniverse.Build.cs`
- `scaffold/Source/VoxelWorldCore/VoxelWorldCore.Build.cs`
- `scaffold/Source/VoxelDataIngest/VoxelDataIngest.Build.cs`
- `scaffold/Source/VoxelWorldCore/Public/` — `VoxelMeshGenerator.h`
  (wraps the mesher core for UE), `VoxelChunk.h` (one packet -> one
  chunk), `VoxelFusionProcessor.h` (multi-source merge, one source per
  chunk in v1), `VoxelWorldActor.h` (places the world; must sit at the
  origin — tile top-left maps to UE (0,0), +X east, +Y south, Z up in
  metres), `VoxelWorldSubsystem.h` (owns the data sources, drives
  async loads).
- `scaffold/Source/VoxelWorldCore/Private/` — the matching `.cpp`
  files, including `VoxelVolumeComponent.cpp` (the volume class the
  data sources feed; builds a `UProceduralMeshComponent` from a packet
  via the mesher and serves voxels through `TFuture` async loads).
- `scaffold/Config/DefaultEngine.ini` — minimal; maps and rendering
  settings come later.
- `scaffold/apply.sh` — copies the bridge + scaffold into a local repo
  clone. Guarded: refuses to run unless `REPO_APPLY_CONFIRMED=1` is
  set. It was **never run here** (see §4).
- `scaffold/README.md` — the apply + first-compile instructions.

v1 simplifications (deliberate, written in the scaffold README): one
chunk per packet, one source per chunk, LOD 0 only, no view-based
streaming, world actor at the origin. Streaming, LOD, and multi-source
fusion per chunk are the next architecture steps, not this run.

Two bugs were caught and fixed while writing: the fusion processor
overwrote the chunk key (now passes `Chunk->Key` to `Init`), and the
world actor set `RootComponent` to the volume component (invalid — now
creates a `USceneComponent` root).

### 1.3 New data-source tools (`tools/`)

- **`tools/google_elevation.py`** — Google Elevation API client:
  fetches elevations for a lat/lng grid (centre or bbox, default 30 m
  cells) and writes `.vhf`. Key read only from the environment
  (`GOOGLE_MAPS_API_KEY` / `GOOGLE_ELEVATION_API_KEY`), never
  hardcoded; 512 locations per request; `--dry-run` prints the plan
  and cost; `--self-test` uses a synthetic hill, no key, no network.
  Pricing: 5,000 requests/month free, then $5.00 per 1,000 requests.
  A 64×64 grid is 8 requests, $0.00. **The live path was never run —
  no key exists on this VM.**
- **`tools/building_footprints.py`** — Microsoft Global ML Building
  Footprints ingester. Downloads a tile (`.csv.gz`, line-delimited
  GeoJSON) and converts footprints (+ heights where present) into
  voxel columns in a new sparse binary format, `.vxc`: magic `VXC1`,
  28-byte header (count, cell size, origin X/Y, cols, rows), then
  16-byte records (col, row, baseZ, topZ). `--vhf` also emits a
  roof-height `.vhf`; `--terrain` takes baseZ from a `.vhf`;
  `--default-height` 6.0 m when height is missing; `--limit`;
  `--self-test` with an embedded 2-building sample and read-back.
  Licence: CDLA Permissive 2.0; 1.4B buildings, only ~225M have
  heights. One real tile was downloaded and converted (see §2).
  **Design note:** a dense roof `.vhf` over a whole tile is the wrong
  representation for sparse buildings over a large area — the writer
  now refuses grids over 10M cells (~40 MB, mostly NoData) instead of
  writing a giant file. The sparse `.vxc` is the real output.
- **`tools/osm_roads.py`** — OpenStreetMap roads reader. Queries the
  Overpass API for `highway=*` ways in a small bbox and emits JSON
  polylines in EPSG:3857 metres with the highway type and name where
  tagged (`{"origin": [x, y], "bbox": [...], "roads": [...]}`). OSM
  data (c) OpenStreetMap contributors, ODbL. `--dry-run` prints the
  query; `--self-test` uses an embedded sample, no network. **The live
  Overpass fetch timed out from this VM (60 s) and was not retried —
  the live path is untested; see §4.**

### 1.4 Cloud-build setup (`cloud/`)

- `cloud/Dockerfile` — project staged on top of Epic's prebuilt
  `ghcr.io/epicgames/unreal-engine:dev-5.8.2` image (ARG to move to
  5.8.3+). The engine is NOT compiled here; the image only adds the
  project and runs the project compile at container start.
- `cloud/compile.sh` — runs inside the container: builds the Editor
  target in Development (UHT + all modules). A packaged game build
  (RunUAT BuildCookRun) is a later step, once this passes.
- `cloud/build.sh` — host-side: checks Docker + the `.uproject`,
  builds the image, runs the compile, logs to `BuildLogs/compile.log`.
- `cloud/README.md` — VM sizing (16-32 vCPU, 64 GB RAM, 500 GB disk,
  Ubuntu 24.04), registry access (link Epic + GitHub, join the
  EpicGames org, `docker login ghcr.io`), provider options and costs
  (GCP $300 trial confirmed; the $250,000 FoundersCard credits are
  UNVERIFIED — check the GCP billing console), and what to do when the
  first compile fails (expected; fix and rebuild).

## 2. Test results

`bash test/run_test.sh` — **ALL PASS**. Full output, from a clean state:

- Step 1-2: synthetic GeoTIFF -> `.vhf` (preprocess).
- Step 3: bridge C++ test — **32 checks pass** (header, grid, NoData,
  hole-fill, packet contents).
- Step 4: mesher C++ test — **31 checks pass**. Hand-computed values
  on the synthetic 8×6 grid (30 m cells, origin (0,180), NoData at
  col 6 row 4, peak 50 at col 3 row 2): filled grid 96 vertices
  (48 top + 48 skirt), 70 top triangles, 48 skirt, 118 total, peak
  vertex at (105,105,50) with normal (0,0,1); unfilled grid 95
  vertices, 62 top, 48 skirt, 110 total; 2×2 grid 12 vertices, 2 top,
  8 skirt, 10 total.
- Step 5 (new): tool self-tests, no network, no keys — Google
  Elevation self-test (64×64 synthetic hill, read-back verified),
  building-footprints self-test (2 buildings -> 10 columns, tops
  [6.0, 12.5], `.vxc` round-trip + roof `.vhf` tops verified), OSM
  self-test (2 ways parsed, node ignored, mercator math verified).

Real-data conversion (test-sized, the only downloads this run):
- Microsoft footprints, Canada quadkey `021031031` (152.5 KB,
  `testdata/ms-canada-021031031.csv.gz`): **1,734 buildings** (985 with
  height, 749 estimated at 6.0 m) -> **1,409,998 voxel columns**,
  `testdata/ms-canada-021031031.vxc` (22.5 MB). Header, file size, and
  sampled columns verified by an independent read-back; tops range
  3.0-17.84 m. Conversion took ~40 s (per-cell point-in-polygon scan).
- A first attempt wrote a 452 MB dense roof `.vhf` for that tile
  (113M cells, 1.4M valid) — deleted; the 10M-cell guard in §1.3 is
  the fix.
- Google Elevation: dry-run only (64×64 = 8 requests, $0.00);
  self-test wrote `testdata/google-selftest.vhf` (256 cells,
  378.07-384.26 m).
- OSM roads: self-test + dry-run only (bbox 52.26,-113.82 to
  52.28,-113.80, 2,226 m × 3,638 m). No live data fetched.

**Known precision note:** `.vhf` stores the origin as float32. At
EPSG:3857 magnitudes (~12.7M m) one float32 step is ~1 m, so origin
round-trip error is up to ~2 m. Small next to a 30 m cell, but real:
if sub-metre placement ever matters, the origin needs float64 (a
`.vhf` v2 header change) or a local origin per tile.

## 3. What is NOT built (out of scope for this run)

- The remaining loaders (hyperspectral / ocean / soil / geophysical)
  are still documented TODOs in the bridge.
- No NeRF / Mapillary photogrammetry pipeline was attempted on this
  VM (per the brief). Design note, §5.
- No packaged game, no editor level, no streaming/LOD. Those come
  after the first compile passes.

## 4. BLOCKED — what stops the next step, and why

1. **Applying the scaffold to the repo is blocked.** The fresh clone
   into `~/workspace/voxel-bridge/repo/` failed an execution-risk
   check (system security notice). Consequence: the cloned content
   must not be run, built, tested, imported, loaded, sourced, or
   opened in an editor, and no git/package commands may run inside
   it. Plain file viewing is allowed. The scaffold is therefore
   **staged, not applied**; `scaffold/apply.sh` was never run and
   refuses to run without `REPO_APPLY_CONFIRMED=1`. **Mike needs to
   give an explicit go-ahead before anything is applied to the repo.**
   The hook check showed only default `.sample` hooks (no active
   custom hooks), but the restriction still stands.
2. **Cloud VM not provisioned.** No VM exists yet; `cloud/` was
   written but never run (per the brief). Provisioning is Mike's call
   (money + account). See `cloud/README.md` for the exact steps.
3. **No Google Elevation API key.** The client is written and
   self-tested, but the live path needs a key in the environment.
   Mike creates it (Google Cloud Console, Elevation API enabled) and
   sets `GOOGLE_MAPS_API_KEY`; nothing here invents or stores one.
4. **No SSH to Mike's machines.** Nothing was attempted; the laptop /
   live-in-new-day are not reachable from this VM and the brief
   forbids it.
5. **OSM live fetch unverified.** The Overpass request timed out
   (60 s) from this VM. The tool handles the failure cleanly now
   (exit 1, no output written) and the offline self-test passes, but
   a live roads fetch has never succeeded here. Retry from the cloud
   VM or a machine with better Overpass access.
6. **Google Photorealistic 3D Tiles must NOT be extracted.** Their
   Terms of Service forbid extracting, tracing, or deriving 3D
   objects from them, and forbid building 3D/terrain models from
   Google Maps content. They may be streamed/rendered only (e.g.
   Cesium for Unreal) — never converted into the voxel world. This
   is a hard rule for the project, not a technical limit.

## 5. Photogrammetry design note (NeRF / Mapillary)

The base world is elevation + satellite + Microsoft building
footprints (all in this repo). Photogrammetry is the detail layer
that grows as photos appear, not the base:

- **Mapillary** (2B+ street-level images, CC BY-SA) is the photo
  source. Crowdsourced, growing, and licensed for reuse.
- **3D Gaussian Splatting / NeRF in the Wild** is the reconstruction
  method: it explicitly separates the static scene from transient
  people and cars, which fits Mike's "no rush-hour traffic" rule —
  the transients are removed by construction, not by filtering.
- **Coverage is the limit.** World-scale photogrammetry from public
  photos does not exist: photos cluster at landmarks and roads, and
  the long tail has too few overlapping shots. A 2015 UNC study
  rebuilt 12,903 landmark models from 100M photos; that is the
  ceiling of what was possible then, and the shape of the problem
  has not changed. NeRF-W cleans well-photographed places; it does
  not create coverage where photos do not exist.
- **RealityScan Mobile** (Epic, free) is the phone-capture path for
  individual objects: scan, Epic cloud reconstructs, export via
  Sketchfab as FBX/OBJ. A scan yields a **static mesh**, not voxel
  data — it sits inside the voxel world, it is not the world mesh.
- Practical first step (later, on a real machine): pick one
  well-photographed place, pull its Mapillary images, run a
  Gaussian Splatting reconstruction, and place the result as a
  static mesh in the voxel world. Do not attempt a world-scale
  pipeline.

## 6. Mike's next steps (in order)

1. **Say the word on the repo apply.** The scaffold is staged in
   `scaffold/`; it needs your explicit go-ahead to run
   `REPO_APPLY_CONFIRMED=1 bash scaffold/apply.sh` against a local
   clone. (The clone's execution-risk flag is the reason this is
   gated on you, not on me.)
2. **Provision the cloud VM** per `cloud/README.md` (16-32 vCPU,
   64 GB RAM, 500 GB disk), link Epic + GitHub for the engine image,
   and run `bash cloud/build.sh`. Fix whatever the first compile
   reports — small UHT/include errors are expected.
3. **First real-data proof** (after the compile passes): open the
   `.uproject` in UE 5.8, create a `UElevationDataSource` asset
   pointing at a `.vhf` from one real SRTM tile via
   `tools/preprocess.py`, call `RequestRegion` for the tile's bounds,
   and confirm `GridWidth`/`GridHeight` match and
   `GetFilledVoxelCount()` is non-zero.
4. **Google Elevation key** (optional, later): create it in the
   Google Cloud Console, set `GOOGLE_MAPS_API_KEY`, and run
   `tools/google_elevation.py --center 52.27,-113.81 --size 64`.
5. **Decide the next loader.** Hyperspectral / ocean / soil /
   geophysical are still TODOs; say which one matters first and it
   gets built the same way elevation was.
