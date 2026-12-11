# NASA-to-Voxel Bridge — open_universe

Turns NASA geospatial datasets into voxel world data for the open_universe
Unreal Engine project. This is the ingest code that was a TODO stub in the
repo: it loads elevation and bathymetry grids and packs them into
`UVoxelDataPacket`s that `UVoxelVolumeComponent` can consume.

## The pipeline

```
NASA dataset (GeoTIFF / HDF / NetCDF)
        |
        v
tools/preprocess.py            -- normalize to EPSG:3857, one band, Float32
        |                        (uses GDAL when installed, else a built-in
        |                         GeoTIFF reader; see "Conversion" below)
        v
.vhf heightfield               -- tiny binary: 36-byte header + float32 grid
        |                        (format documented in core/VoxelHeightfield.h)
        v
VoxelDataIngest loader         -- UElevationDataSource / UBathymetryDataSource
  (ue/*.cpp, core/*.cpp)         read the .vhf, crop to the requested region,
                                 fill NoData, voxelize at the requested
                                 resolution, pack a UVoxelDataPacket
        |
        v
VoxelWorldCore                 -- UVoxelFusionProcessor -> UVoxelVolumeComponent
                                 -> mesh (Surface Nets / Dual Contouring)
```

GDAL is deliberately kept **out** of the Unreal plugin. The C++ side reads
only the simple `.vhf` binary, so it has no third-party dependency and stays
readable. All the format wrangling happens once, offline, in `preprocess.py`.

## Which dataset maps to which loader

| Loader | NASA / public dataset | What it is | Resolution | Source / access |
|---|---|---|---|---|
| `UElevationDataSource` | **SRTM** (Shuttle Radar Topography Mission) | Land elevation, bare earth (DEM) | 1 arc-sec, ~30 m | NASA Earthdata, free account |
| `UElevationDataSource` | **ASTER GDEM v3** | Land elevation, 83N–83S | ~30 m | NASA Earthdata, free account |
| `UElevationDataSource` | **NASADEM** | Reprocessed SRTM | ~30 m | NASA Earthdata, free account |
| `UBathymetryDataSource` | **GEBCO** (2023/2024) | Ocean floor depth | 15 arc-sec, ~450 m | gebco.net, free, no account |
| `UBathymetryDataSource` | **ETOPO 2022** | Global relief, land + ocean merged | 15 / 60 arc-sec | NOAA NCEI, free, no account |

"Historical" is a property of the mission, not the file: SRTM is a snapshot
from 2000; Landsat goes back to 1972 if you want change over time. Pick the
mission whose year you want.

Still TODO (documented, not implemented): hyperspectral (MODIS / Landsat
bands), ocean surface variables (SST, currents, chlorophyll), soil / geology
layers, and geophysical grids (magnetic / gravity). Each follows the same
pattern once its loader exists — see "Extending to the other loaders" below.
RealityScan is **not** part of this pipeline: it builds meshes from photos
only and cannot read datasets. Scanned objects enter Unreal as static meshes
and sit inside the voxel world; they are not the world mesh.

## Downloading a tile

1. Create a free NASA Earthdata account at <https://urs.earthdata.nasa.gov/>.
   (GEBCO and ETOPO need no account.)
2. SRTM: NASA Earthdata Search → "SRTM 1 Arc-Second Global" → pick the 1°×1°
   tile(s) for your area. One tile is ~25–50 MB. ASTER GDEM and NASADEM are
   the same flow. GEBCO: <https://www.gebco.net/> → gridded bathymetry data.
   ETOPO: NOAA NCEI.
3. Download the GeoTIFF (`.tif`). Do **not** bulk-download the whole planet;
   one tile at a time is the working unit.

## Conversion

On a machine with GDAL installed, one command normalizes a tile (reprojects
to EPSG:3857, resamples to a square cell size, forces Float32):

```bash
# Elevation (SRTM, 30 m cells)
gdal_translate -of GTiff -ot Float32 -a_srs EPSG:3857 \
    -tr 30 30 -r bilinear SRTM_tile.tif srtm_30m.tif

# Bathymetry (GEBCO, ~450 m cells)
gdal_translate -of GTiff -ot Float32 -a_srs EPSG:3857 \
    -tr 450 450 -r bilinear GEBCO_grid.tif gebco_450m.tif
```

Then convert to the `.vhf` the loaders read:

```bash
python3 tools/preprocess.py --input srtm_30m.tif --output srtm_30m.vhf
python3 tools/preprocess.py --input gebco_450m.tif --output gebco_450m.vhf --nodata -32768
```

`preprocess.py` uses GDAL's Python bindings when they are installed.
Without them it uses a built-in reader that handles the common case
(uncompressed, stripped, single-band, 16-bit int or 32-bit float GeoTIFF —
exactly what the `gdal_translate` command above produces). If the input is
compressed, tiled or multi-band it refuses it and prints the `gdal_translate`
command that normalizes it. An ASCII grid (`.asc`, one row per line) is also
accepted, for testing without any raster at all.

In the Unreal editor, set the data source's `DataPath` to the `.vhf` file
(not the `.tif`). `UElevationDataSource` also exposes `VerticalScale`
(exaggeration), `NoDataValue`, and `bFillNoData`; `UBathymetryDataSource`
exposes `VerticalDatum` and `bConvertToNegativeDepth` (on by default: depths
become negative Z, below sea level).

## The .vhf format

Little-endian. Header 36 bytes, then `width*height` float32 values,
row-major, row 0 = north (same as GeoTIFF top-left origin).

| Bytes | Field | Meaning |
|---|---|---|
| 0–3 | magic `"VHF1"` | |
| 4–7 | uint32 width | columns (X) |
| 8–11 | uint32 height | rows (Y) |
| 12–15 | float32 originX | easting of west edge of column 0 (m, EPSG:3857) |
| 16–19 | float32 originY | northing of north edge of row 0 (m, EPSG:3857) |
| 20–23 | float32 cellSize | metres, square cells |
| 24–27 | float32 noData | e.g. -9999 |
| 28–31 | float32 minValue | over valid cells |
| 32–35 | float32 maxValue | over valid cells |
| 36… | float32 values | height (m) or depth (m, positive down) per cell |

Coordinate frame: X east, Y north, metres. Cell (col, row) covers
X in `[originX + col*cell, originX + (col+1)*cell)` and
Y in `[originY - (row+1)*cell, originY - row*cell)`.

World mapping in the UE loaders (a project convention, because the repo does
not define one): the tile's top-left corner maps to UE world (0, 0), UE +X is
east, UE +Y is south, UE Z is up in metres. If the project later uses a
lat/lon anchor or a different world origin, change the two conversion helpers
in `ue/ElevationDataSource.cpp` — the rest of the loader does not care.

## What was tested here

On this VM (no Unreal Engine, no GDAL, 1.5 CPU / 6 GB RAM):

```bash
bash test/run_test.sh
```

1. `tools/make_test_geotiff.py` writes a synthetic 8×6 Float32 GeoTIFF
   (a hill on a plain, one NoData cell, 30 m cells, origin (0, 180)).
2. `tools/preprocess.py` reads it with the built-in reader and writes
   `testdata/synthetic.vhf` — 47/48 valid cells, range 10–50 m.
3. `test/test_bridge.cpp` compiles the dependency-free core with g++ and
   runs 32 checks against hand-computed values. All pass, including:
   load + header, NoData fill (the hole becomes 10, the mean of its four
   neighbours), elevation voxelize (49 filled voxels at 30 m), vertical
   exaggeration ×2 (59 voxels, max top 100 m), bathymetry inversion
   (depths negated, 91 voxels, top −50…−10 m), crop to a sub-rectangle
   (3×3, origin (60, 150), centre peak 50 m), 2× downsample resampling
   (4×3, 12 voxels), and rejection of a bad-magic file.

## What is NOT verified

- **No Unreal Engine compile was possible here.** There is no UE install on
  this VM, and the repo itself is missing pieces a UE build needs
  (`VoxelDataPacket.h`, `VoxelDataSourceUtils.h`, `.Build.cs`, `.uproject`,
  `.uplugin`; the repo's `ElevationDataSource.cpp` calls a
  `LoadGeoTIFFRegion` its header never declares). The `ue/` files in this
  folder are complete replacements that close those gaps, but they have
  never been through UHT or the UE compiler. They need a compile on a real
  UE 5.8 build machine (cloud VM) before they can be trusted. See APPLY.md.
- **No real NASA tile was downloaded or converted here.** The end-to-end
  test uses a synthetic grid only. The first real tile (one SRTM tile,
  ~25–50 MB) still needs to go through `preprocess.py` on a machine with
  GDAL, and the resulting `.vhf` loaded by the UE editor, to prove the
  format path with real data.
- **Resampling is nearest-neighbour.** When the requested voxel size differs
  from the tile's native cell size the core resamples by nearest neighbour.
  That is exact enough for a first pass; bilinear resampling is a TODO.
- **NoData fill is a neighbour mean.** Good for small holes; a large void
  (e.g. SRTM voids over water) fills with a smooth ramp, which is a visible
  approximation, not real terrain.

## Extending to the other loaders

Each remaining loader follows the same three steps:
1. `preprocess.py`: add a reader for its format (NetCDF/GRIB for ocean,
   multi-band GeoTIFF for hyperspectral/soil, ENVI for hyperspectral) and
   emit the same `.vhf` (one band per variable, or one `.vhf` per band).
2. Core: reuse `Heightfield`/`Voxelize` unchanged — a grid is a grid.
3. UE: copy `ue/ElevationDataSource.cpp`, change the packet's `SourceType`
   and the per-loader properties (bands, variables, depth layers). The
   ocean loader also needs its `bRealtimeStreaming` path, which is out of
   scope here.

## Files

```
voxel-bridge/
  BRIDGE_README.md            this file
  APPLY.md                    how to apply this into the repo (and the
                              security note on why it is not already applied)
  core/
    VoxelHeightfield.h/.cpp   dependency-free .vhf reader + voxelizer
  tools/
    preprocess.py             GeoTIFF/ASCII -> .vhf
    make_test_geotiff.py      synthetic GeoTIFF generator (for the test)
  test/
    test_bridge.cpp           32-check standalone test
    run_test.sh               full pipeline: tif -> vhf -> compile -> test
  testdata/
    synthetic.tif/.vhf        generated by run_test.sh
  ue/
    VoxelDataPacket.h         real packet header (replaces the UVOXELDATAPACKET sketch)
    VoxelDataSourceUtils.h    missing header declaring RunLoadAsync
    ElevationDataSource.h/.cpp  complete elevation loader (UE, uncompiled)
    BathymetryDataSource.cpp  complete bathymetry loader (UE, uncompiled)
```
