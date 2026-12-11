#!/usr/bin/env python3
"""preprocess.py -- NASA GeoTIFF -> normalized .vhf heightfield.

Converts a single-band NASA geospatial raster (SRTM elevation, GEBCO/ETOPO
bathymetry, ASTER GDEM, ...) into the ".vhf" binary heightfield that the
open_universe VoxelDataIngest loaders read. See BRIDGE_README.md for the
format and for the dataset -> loader mapping.

Usage:
    python3 preprocess.py --input srtm_tile.tif --output tile.vhf
    python3 preprocess.py --input gebco_grid.tif --output ocean.vhf --nodata -32768
    python3 preprocess.py --input grid.asc --output tile.vhf   # ASCII grid fallback

How it reads the GeoTIFF:
  * If GDAL's Python bindings (osgeo) are installed, they are used.
  * Otherwise a minimal pure-Python reader handles the common case:
    uncompressed, stripped (not tiled), single-band, 16-bit int or 32-bit
    float GeoTIFF -- which is exactly what gdal_translate produces with
    default options. If the file is compressed, tiled or multi-band, the
    script refuses it and prints the exact gdal_translate command that
    normalizes it first (see the error message).

The script never downloads anything and never needs a NASA account itself;
download the tile first (see BRIDGE_README.md), then run this on it.
"""

import argparse
import math
import struct
import sys

MAGIC = b"VHF1"
DEFAULT_NODATA = -9999.0


# ---------------------------------------------------------------------------
# .vhf writer
# ---------------------------------------------------------------------------

def write_vhf(path, width, height, origin_x, origin_y, cell_size, nodata, values):
    """values: list of float, row-major, row 0 = north. Length must be w*h."""
    assert len(values) == width * height
    valid = [v for v in values if v != nodata]
    mn = min(valid) if valid else 0.0
    mx = max(valid) if valid else 0.0
    header = struct.pack("<4sIIffffff", MAGIC, width, height,
                         origin_x, origin_y, cell_size, nodata, mn, mx)
    with open(path, "wb") as f:
        f.write(header)
        f.write(struct.pack("<%df" % len(values), *values))
    print("wrote %s: %dx%d cells, cell %.2f m, origin (%.1f, %.1f), "
          "range %.2f..%.2f, %d valid / %d total"
          % (path, width, height, cell_size, origin_x, origin_y,
             mn, mx, len(valid), len(values)))


# ---------------------------------------------------------------------------
# Minimal GeoTIFF reader (no GDAL needed)
# ---------------------------------------------------------------------------
# TIFF types: 1=BYTE 2=ASCII 3=SHORT 4=LONG 5=RATIONAL 11=FLOAT 12=DOUBLE
_TIFF_TYPE_SIZE = {1: 1, 2: 1, 3: 2, 4: 4, 5: 8, 11: 4, 12: 8}
_TIFF_TYPE_FMT = {1: "B", 3: "H", 4: "I", 11: "f", 12: "d"}


class GeoTiffError(Exception):
    pass


def _read_values(data, endian, type_id, count, raw):
    """Decode `count` values of TIFF type `type_id` from `raw` bytes."""
    if type_id == 2:  # ASCII
        return raw[:count].decode("ascii", "replace")
    if type_id == 5:  # RATIONAL: count pairs of uint32
        out = []
        for i in range(count):
            num, den = struct.unpack_from(endian + "II", raw, i * 8)
            out.append(num / den if den else 0.0)
        return out
    fmt = _TIFF_TYPE_FMT.get(type_id)
    if fmt is None:
        raise GeoTiffError("unsupported TIFF type %d" % type_id)
    size = _TIFF_TYPE_SIZE[type_id]
    return list(struct.unpack_from(endian + "%d%s" % (count, fmt), raw, 0))


def read_geotiff_minimal(path):
    """Return (width, height, origin_x, origin_y, cell_size, nodata, values).

    values: list of float, row-major, row 0 = north.
    Raises GeoTiffError when the file needs GDAL (compressed / tiled /
    multi-band / unsupported sample type).
    """
    with open(path, "rb") as f:
        data = f.read()

    if data[:2] == b"II":
        endian = "<"
    elif data[:2] == b"MM":
        endian = ">"
    else:
        raise GeoTiffError("not a TIFF file (bad byte-order mark)")
    if struct.unpack_from(endian + "H", data, 2)[0] != 42:
        raise GeoTiffError("not a TIFF file (bad magic 42)")

    ifd_off = struct.unpack_from(endian + "I", data, 4)[0]
    (n_entries,) = struct.unpack_from(endian + "H", data, ifd_off)
    tags = {}
    for i in range(n_entries):
        off = ifd_off + 2 + i * 12
        tag, type_id, count = struct.unpack_from(endian + "HHI", data, off)
        (value_off,) = struct.unpack_from(endian + "I", data, off + 8)
        size = _TIFF_TYPE_SIZE.get(type_id, 1) * count
        raw = data[off + 8: off + 8 + size] if size <= 4 else data[value_off: value_off + size]
        tags[tag] = _read_values(data, endian, type_id, count, raw)

    width = int(tags[256][0])
    height = int(tags[257][0])
    bits = int(tags[258][0])
    compression = int(tags.get(259, [1])[0])
    samples_per_pixel = int(tags.get(277, [1])[0])
    sample_format = int(tags.get(339, [1])[0])  # 1=uint 2=int 3=float
    if compression != 1:
        raise GeoTiffError("compressed GeoTIFF (compression=%d); run gdal_translate first" % compression)
    if samples_per_pixel != 1:
        raise GeoTiffError("multi-band GeoTIFF (%d bands); select one band with gdal_translate" % samples_per_pixel)
    if bits not in (16, 32):
        raise GeoTiffError("unsupported BitsPerSample=%d (need 16 or 32)" % bits)
    if bits == 16 and sample_format not in (1, 2):
        raise GeoTiffError("unsupported 16-bit SampleFormat=%d" % sample_format)
    if bits == 32 and sample_format != 3:
        raise GeoTiffError("unsupported 32-bit SampleFormat=%d (need 3 = float)" % sample_format)

    strip_offsets = tags[273]
    strip_counts = tags[279]
    rows_per_strip = int(tags.get(278, [height])[0])

    # Pixel scale (33550) and tiepoint (33922) give origin + cell size.
    if 33550 in tags and 33922 in tags:
        scale_x, scale_y = float(tags[33550][0]), float(tags[33550][1])
        tie = tags[33922]
        origin_x, origin_y = float(tie[3]), float(tie[4])
        cell_size = scale_x
        if abs(scale_x - scale_y) > 1e-6:
            print("warning: non-square cells (%.3f x %.3f); using X scale" % (scale_x, scale_y), file=sys.stderr)
    else:
        # No geo tags: treat it as a plain grid in pixel units.
        print("warning: no GeoTIFF geo tags; origin=(0,0), cell=1. Pass --cell-size/--origin to override.",
              file=sys.stderr)
        origin_x, origin_y, cell_size = 0.0, 0.0, 1.0

    # GDAL_NODATA tag (42113) is an ASCII string.
    nodata = None
    if 42113 in tags:
        try:
            nodata = float(str(tags[42113]).strip().rstrip("\x00"))
        except ValueError:
            nodata = None

    # Decode strips in order into one float list.
    fmt_char = "f" if bits == 32 else ("h" if sample_format == 2 else "H")
    values = []
    for off, nbytes in zip(strip_offsets, strip_counts):
        raw = data[int(off): int(off) + int(nbytes)]
        n = len(raw) // struct.calcsize(fmt_char)
        values.extend(struct.unpack(endian + "%d%s" % (n, fmt_char), raw[: n * struct.calcsize(fmt_char)]))
    if len(values) != width * height:
        raise GeoTiffError("decoded %d samples but grid is %dx%d" % (len(values), width, height))
    values = [float(v) for v in values]
    return width, height, origin_x, origin_y, cell_size, nodata, values


# ---------------------------------------------------------------------------
# GDAL path (preferred when available)
# ---------------------------------------------------------------------------

def read_geotiff_gdal(path):
    """Read via osgeo.gdal. Returns the same tuple as read_geotiff_minimal."""
    from osgeo import gdal
    ds = gdal.Open(path)
    if ds is None:
        raise GeoTiffError("GDAL could not open %s" % path)
    if ds.RasterCount != 1:
        raise GeoTiffError("multi-band raster (%d bands); select one band first" % ds.RasterCount)
    band = ds.GetRasterBand(1)
    width, height = ds.RasterXSize, ds.RasterYSize
    gt = ds.GetGeoTransform()  # (originX, pixelW, 0, originY, 0, pixelH<0)
    origin_x, cell_size, origin_y = gt[0], gt[1], gt[3]
    if abs(gt[1]) != abs(gt[5]):
        print("warning: non-square cells; using X scale", file=sys.stderr)
    nodata = band.GetNoDataValue()
    arr = band.ReadAsArray()
    values = [float(v) for row in arr for v in row]
    return width, height, origin_x, origin_y, cell_size, nodata, values


# ---------------------------------------------------------------------------
# ASCII grid fallback (for testing without any raster at all)
# ---------------------------------------------------------------------------

def read_ascii_grid(path):
    """Simple space-separated grid, one row per line, row 0 = north.
    Lines starting with '#' are comments. Returns (w, h, 0, 0, 1, None, vals)."""
    rows = []
    with open(path) as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            rows.append([float(x) for x in line.split()])
    if not rows:
        raise GeoTiffError("empty ASCII grid")
    width = len(rows[0])
    if any(len(r) != width for r in rows):
        raise GeoTiffError("ragged ASCII grid (rows differ in length)")
    values = [v for row in rows for v in row]
    return width, len(rows), 0.0, 0.0, 1.0, None, values


# ---------------------------------------------------------------------------
# main
# ---------------------------------------------------------------------------

def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--input", required=True, help="GeoTIFF (.tif/.tiff) or ASCII grid (.asc/.txt)")
    ap.add_argument("--output", required=True, help="output .vhf file")
    ap.add_argument("--nodata", type=float, default=None, help="NoData value (default: read from file, else -9999)")
    ap.add_argument("--cell-size", type=float, default=None, help="override cell size in metres")
    ap.add_argument("--origin-x", type=float, default=None, help="override origin X (metres)")
    ap.add_argument("--origin-y", type=float, default=None, help="override origin Y (metres)")
    args = ap.parse_args()

    path = args.input
    lower = path.lower()
    if lower.endswith((".tif", ".tiff")):
        try:
            from osgeo import gdal  # noqa: F401
            w, h, ox, oy, cs, nd, vals = read_geotiff_gdal(path)
            print("read %s via GDAL" % path)
        except ImportError:
            try:
                w, h, ox, oy, cs, nd, vals = read_geotiff_minimal(path)
                print("read %s via built-in GeoTIFF reader (no GDAL)" % path)
            except GeoTiffError as e:
                print("error: cannot read %s: %s" % (path, e), file=sys.stderr)
                print("normalize it first with GDAL (see BRIDGE_README.md):", file=sys.stderr)
                print("  gdal_translate -of GTiff -ot Float32 -a_srs EPSG:3857 \\", file=sys.stderr)
                print("      -tr <cell_m> <cell_m> -r bilinear %s %s" % (path, path + ".norm.tif"), file=sys.stderr)
                return 1
    elif lower.endswith((".asc", ".txt", ".grid")):
        w, h, ox, oy, cs, nd, vals = read_ascii_grid(path)
        print("read %s as ASCII grid" % path)
    else:
        print("error: unknown input type %s (need .tif/.tiff or .asc/.txt)" % path, file=sys.stderr)
        return 1

    if args.nodata is not None:
        nd = args.nodata
    if nd is None:
        nd = DEFAULT_NODATA
    if args.cell_size is not None:
        cs = args.cell_size
    if args.origin_x is not None:
        ox = args.origin_x
    if args.origin_y is not None:
        oy = args.origin_y

    write_vhf(args.output, w, h, ox, oy, cs, nd, vals)
    return 0


if __name__ == "__main__":
    sys.exit(main())
