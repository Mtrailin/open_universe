#!/usr/bin/env python3
"""building_footprints.py -- Microsoft Global ML Building Footprints -> voxel columns.

Converts one Microsoft GlobalMLBuildingFootprints tile (line-delimited
GeoJSON, .csv.gz) into voxel columns: one column per grid cell covered by
a building footprint, running from the ground (baseZ) up to the roof
(topZ). Heights come from the footprint's `height` property where
present; where it is missing (-1 / null) the column uses --default-height
and is counted as estimated.

Output is a .vxc (voxel columns) binary:

    bytes  0-3   magic "VXC1"
    bytes  4-7   uint32 column count
    bytes  8-11  float32 cellSize (metres, square cells)
    bytes 12-15  float32 originX (easting of west edge of col 0, EPSG:3857)
    bytes 16-19  float32 originY (northing of north edge of row 0, EPSG:3857)
    bytes 20-23  uint32 cols (grid width)
    bytes 24-27  uint32 rows (grid height)
    bytes 28..  count x (int32 col, int32 row, float32 baseZ, float32 topZ)

Coordinate frame: X east, Y north, metres (EPSG:3857); cell (col,row)
covers X in [originX + col*cell, originX + (col+1)*cell) and
Y in [originY - (row+1)*cell, originY - row*cell). Same frame as .vhf.

Options:
  --terrain tile.vhf   baseZ per cell from a terrain heightfield instead of 0
  --vhf out.vhf        also emit a roof-height .vhf (topZ where a building
                       covers the cell, NoData elsewhere) for quick checks
  --cell M             grid cell size in metres (default 5)
  --default-height M   roof height used when the footprint has none (default 6)
  --limit N            process at most N buildings (testing)
  --self-test          no download: run on an embedded 2-building sample and
                       verify the .vxc by reading it back

Source: https://github.com/microsoft/GlobalMLBuildingFootprints
(CDLA Permissive 2.0). Tiles are per-quadkey .csv.gz files; the tile list
is dataset-links.csv (currently hosted at bfppub.blob.core.windows.net).
Only ONE small tile is used for testing here -- do not bulk-download.

The .vxc is consumed by a future UBuildingDataSource loader (not written
yet -- same pattern as the elevation/bathymetry loaders: read the binary,
pack columns into packets). The --vhf output can already be inspected
with the existing .vhf tooling.
"""

import argparse
import gzip
import json
import math
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from preprocess import write_vhf  # noqa: E402  (same .vhf writer as the NASA path)

MAGIC = b"VXC1"
NODATA = -9999.0
EARTH_RADIUS = 6378137.0


def latlng_to_mercator(lat, lon):
    x = math.radians(lon) * EARTH_RADIUS
    y = EARTH_RADIUS * math.log(math.tan(math.pi / 4.0 + math.radians(lat) / 2.0))
    return x, y


# ---------------------------------------------------------------------------
# GeoJSON reading
# ---------------------------------------------------------------------------

def iter_features(path):
    """Yield (geometry, height|None) for each Feature in a .csv.gz tile."""
    opener = gzip.open if path.endswith(".gz") else open
    with opener(path, "rt", encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if not line:
                continue
            feat = json.loads(line)
            geom = feat.get("geometry") or {}
            props = feat.get("properties") or {}
            h = props.get("height")
            if h is None or h == -1 or h == -1.0:
                h = None
            else:
                try:
                    h = float(h)
                except (TypeError, ValueError):
                    h = None
                if h is not None and h <= 0:
                    h = None
            yield geom, h


def polygon_rings(geom):
    """Yield (outer, holes) ring lists for Polygon / MultiPolygon geometry."""
    gtype = geom.get("type")
    coords = geom.get("coordinates") or []
    if gtype == "Polygon":
        if coords:
            yield coords[0], coords[1:]
    elif gtype == "MultiPolygon":
        for poly in coords:
            if poly:
                yield poly[0], poly[1:]


def point_in_ring(x, y, ring):
    """Ray-casting point-in-polygon (even-odd). Ring is [(lon,lat), ...]
    in MERCATOR metres -- pass projected coordinates, not lon/lat."""
    inside = False
    n = len(ring)
    for i in range(n):
        x1, y1 = ring[i]
        x2, y2 = ring[(i + 1) % n]
        if (y1 > y) != (y2 > y):
            xinters = x1 + (y - y1) * (x2 - x1) / (y2 - y1)
            if xinters > x:
                inside = not inside
    return inside


# ---------------------------------------------------------------------------
# .vhf terrain (for baseZ)
# ---------------------------------------------------------------------------

def read_vhf(path):
    with open(path, "rb") as f:
        blob = f.read()
    magic, w, h, ox, oy, cs, nd, mn, mx = struct.unpack("<4sIIffffff", blob[:36])
    if magic != b"VHF1":
        raise ValueError("%s is not a .vhf file" % path)
    vals = struct.unpack("<%df" % (w * h), blob[36:36 + 4 * w * h])
    return {"width": w, "height": h, "origin_x": ox, "origin_y": oy,
            "cell": cs, "nodata": nd, "values": vals}


def terrain_at(t, x, y):
    col = int((x - t["origin_x"]) / t["cell"])
    row = int((t["origin_y"] - y) / t["cell"])
    if 0 <= col < t["width"] and 0 <= row < t["height"]:
        v = t["values"][row * t["width"] + col]
        return None if v == t["nodata"] else v
    return None


# ---------------------------------------------------------------------------
# Conversion
# ---------------------------------------------------------------------------

def convert(path, cell=5.0, default_height=6.0, terrain=None, limit=None):
    """Return (grid dict, columns list, stats dict). Two passes over the
    file so memory stays O(grid), not O(buildings)."""
    # Pass 1: extent + counts.
    n_feat = n_with_h = 0
    min_x = min_y = float("inf")
    max_x = max_y = float("-inf")
    for geom, h in iter_features(path):
        n_feat += 1
        if h is not None:
            n_with_h += 1
        for outer, _holes in polygon_rings(geom):
            for lon, lat in outer:
                x, y = latlng_to_mercator(lat, lon)
                min_x = min(min_x, x); max_x = max(max_x, x)
                min_y = min(min_y, y); max_y = max(max_y, y)
        if limit is not None and n_feat >= limit:
            break
    if n_feat == 0 or min_x == float("inf"):
        raise ValueError("no building geometry found in %s" % path)
    origin_x = math.floor(min_x / cell) * cell
    origin_y = math.ceil(max_y / cell) * cell
    cols = max(1, int(math.ceil((max_x - origin_x) / cell)))
    rows = max(1, int(math.ceil((origin_y - min_y) / cell)))

    # Pass 2: rasterise. tops[(col,row)] = max topZ; bases[(col,row)] = baseZ.
    tops = {}
    bases = {}
    n_est = 0
    n_done = 0
    for geom, h in iter_features(path):
        top_h = h if h is not None else default_height
        if h is None:
            n_est += 1
        for outer, holes in polygon_rings(geom):
            rings_m = [[latlng_to_mercator(lat, lon) for lon, lat in ring]
                       for ring in [outer] + list(holes)]
            outer_m = rings_m[0]
            holes_m = rings_m[1:]
            xs = [p[0] for p in outer_m]; ys = [p[1] for p in outer_m]
            c0 = max(0, int(math.floor((min(xs) - origin_x) / cell)))
            c1 = min(cols - 1, int(math.floor((max(xs) - origin_x) / cell)))
            r0 = max(0, int(math.floor((origin_y - max(ys)) / cell)))
            r1 = min(rows - 1, int(math.floor((origin_y - min(ys)) / cell)))
            for row in range(r0, r1 + 1):
                y = origin_y - (row + 0.5) * cell
                for col in range(c0, c1 + 1):
                    x = origin_x + (col + 0.5) * cell
                    if not point_in_ring(x, y, outer_m):
                        continue
                    if any(point_in_ring(x, y, hole) for hole in holes_m):
                        continue
                    base = 0.0
                    if terrain is not None:
                        tv = terrain_at(terrain, x, y)
                        if tv is not None:
                            base = tv
                    top = base + top_h
                    key = (col, row)
                    if key not in tops or top > tops[key]:
                        tops[key] = top
                        bases[key] = base
        n_done += 1
        if limit is not None and n_done >= limit:
            break

    columns = [(c, r, bases[(c, r)], tops[(c, r)])
               for (c, r) in sorted(tops.keys())]
    grid = {"cell": cell, "origin_x": origin_x, "origin_y": origin_y,
            "cols": cols, "rows": rows}
    stats = {"buildings": n_feat, "with_height": n_with_h,
             "estimated_height": n_est, "columns": len(columns),
             "cols": cols, "rows": rows}
    return grid, columns, stats


def write_vxc(path, grid, columns):
    header = struct.pack("<4sIfffII", MAGIC, len(columns), grid["cell"],
                         grid["origin_x"], grid["origin_y"],
                         grid["cols"], grid["rows"])
    with open(path, "wb") as f:
        f.write(header)
        for (c, r, base, top) in columns:
            f.write(struct.pack("<iiff", c, r, base, top))
    print("wrote %s: %d columns, cell %.1f m, grid %dx%d"
          % (path, len(columns), grid["cell"], grid["cols"], grid["rows"]))


def write_roof_vhf(path, grid, columns):
    # A dense .vhf over the whole building bbox is the wrong representation
    # for sparse buildings over a large area (a rural tile can be 100M+
    # cells, nearly all NoData). Refuse rather than write a giant file.
    n_cells = grid["cols"] * grid["rows"]
    if n_cells > 10_000_000:
        raise ValueError(
            "roof .vhf would be %dx%d = %d cells (~%d MB, mostly NoData); "
            "use the sparse .vxc instead"
            % (grid["cols"], grid["rows"], n_cells, n_cells * 4 // 1_000_000))
    vals = [NODATA] * (grid["cols"] * grid["rows"])
    for (c, r, base, top) in columns:
        vals[r * grid["cols"] + c] = top
    write_vhf(path, grid["cols"], grid["rows"], grid["origin_x"],
              grid["origin_y"], grid["cell"], NODATA, vals)


SELF_TEST_GEOJSON = """\
{"type": "Feature", "properties": {"height": 12.5, "confidence": 0.9}, "geometry": {"type": "Polygon", "coordinates": [[[0.0, 0.0], [0.0001, 0.0], [0.0001, 0.0001], [0.0, 0.0001], [0.0, 0.0]]]}}
{"type": "Feature", "properties": {"height": -1, "confidence": -1}, "geometry": {"type": "Polygon", "coordinates": [[[0.0002, 0.0], [0.0003, 0.0], [0.0003, 0.0001], [0.0002, 0.0001], [0.0002, 0.0]]]}}
"""


def self_test(out_prefix):
    import tempfile
    with tempfile.NamedTemporaryFile("w", suffix=".geojson", delete=False) as f:
        f.write(SELF_TEST_GEOJSON)
        sample = f.name
    grid, columns, stats = convert(sample, cell=5.0, default_height=6.0)
    assert stats["buildings"] == 2, stats
    assert stats["with_height"] == 1, stats
    assert stats["estimated_height"] == 1, stats
    assert len(columns) > 0
    # First building has height 12.5; second is estimated at 6.0.
    tops = sorted(set(round(c[3], 3) for c in columns))
    assert tops == [6.0, 12.5], tops
    vxc = out_prefix + ".vxc"
    write_vxc(vxc, grid, columns)
    with open(vxc, "rb") as f:
        blob = f.read()
    magic, count, cs, ox, oy, cols, rows = struct.unpack("<4sIfffII", blob[:28])
    assert magic == MAGIC and count == len(columns) and abs(cs - 5.0) < 1e-6
    assert len(blob) == 28 + 16 * count
    # Roof .vhf path (small grid only -- the writer refuses huge dense grids).
    roof = out_prefix + "-roof.vhf"
    write_roof_vhf(roof, grid, columns)
    roof_data = read_vhf(roof)
    assert roof_data["width"] == cols and roof_data["height"] == rows
    roof_tops = sorted(set(round(v, 3) for v in roof_data["values"]
                           if v != NODATA))
    assert roof_tops == [6.0, 12.5], roof_tops
    print("self-test OK: 2 buildings -> %d columns, tops %s, .vxc round-trips, "
          "roof .vhf tops %s" % (count, tops, roof_tops))
    os.unlink(sample)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--input", help="input tile (.csv.gz line-delimited GeoJSON)")
    ap.add_argument("--output", help="output .vxc path")
    ap.add_argument("--cell", type=float, default=5.0, help="grid cell size, metres")
    ap.add_argument("--default-height", type=float, default=6.0,
                    help="roof height when the footprint has none")
    ap.add_argument("--terrain", help=".vhf terrain for baseZ (default: 0)")
    ap.add_argument("--vhf", help="also emit a roof-height .vhf here")
    ap.add_argument("--limit", type=int, help="process at most N buildings")
    ap.add_argument("--self-test", action="store_true",
                    help="run on an embedded 2-building sample, no download")
    args = ap.parse_args()

    if args.self_test:
        self_test(args.output or "/tmp/buildings-selftest")
        return 0
    if not args.input or not args.output:
        ap.error("--input and --output are required (or use --self-test)")

    terrain = read_vhf(args.terrain) if args.terrain else None
    grid, columns, stats = convert(args.input, cell=args.cell,
                                    default_height=args.default_height,
                                    terrain=terrain, limit=args.limit)
    print("buildings: %d (%d with height, %d estimated at %.1f m); "
          "grid %dx%d at %.1f m; %d voxel columns"
          % (stats["buildings"], stats["with_height"], stats["estimated_height"],
             args.default_height, stats["cols"], stats["rows"], args.cell,
             stats["columns"]))
    write_vxc(args.output, grid, columns)
    if args.vhf:
        write_roof_vhf(args.vhf, grid, columns)
    return 0


if __name__ == "__main__":
    sys.exit(main())
