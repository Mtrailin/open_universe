#!/usr/bin/env python3
"""google_elevation.py -- Google Maps Elevation API -> .vhf heightfield.

Fetches real elevation data for a regular grid and writes the .vhf the
open_universe UElevationDataSource reads. This is the Google-side
alternative to the NASA SRTM path (tools/preprocess.py): same output
format, different source. Useful where SRTM has voids, or for a quick
small area without a NASA Earthdata account.

The API key is read ONLY from the environment (GOOGLE_MAPS_API_KEY or
GOOGLE_ELEVATION_API_KEY). It is never hardcoded, never written to a
file, and never printed. No key is stored anywhere by this script.

Pricing (Google Maps Platform, Elevation SKU): 5,000 requests/month free,
then $5.00 per 1,000 requests. One request carries up to 512 locations,
so cost is per REQUEST, not per point. A 100x100 grid (10,000 points) is
20 requests -- about $0.10 after the free tier. --dry-run prints the exact
plan and cost before any call is made.

Grid: regular in EPSG:3857 metres (the .vhf frame). Each cell centre is
converted to lat/lng for the API call, so the .vhf grid is square in
metres even though the lat/lng spacing varies with latitude.

Usage:
    export GOOGLE_MAPS_API_KEY=...            # never paste a key in chat
    python3 google_elevation.py --center 52.27,-113.81 --size 64 --step 30 \
        --output reddeer.vhf
    python3 google_elevation.py --bbox 52.20,-113.90,52.30,-113.70 --step 90 \
        --output reddeer.vhf --dry-run
    python3 google_elevation.py --center 52.27,-113.81 --size 16 --step 30 \
        --output test.vhf --self-test   # no key, no network: synthetic hill

--self-test writes elevations from a synthetic function (a smooth hill),
so the .vhf writer and the grid math can be verified without a key or
network. The live path has NOT been run here: there is no Google API key
on this VM, and none was requested or invented.
"""

import argparse
import json
import math
import os
import struct
import sys
import urllib.error
import urllib.parse
import urllib.request

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from preprocess import write_vhf  # noqa: E402  (same .vhf writer as the NASA path)

ELEVATION_URL = "https://maps.googleapis.com/maps/api/elevation/json"
MAX_LOCATIONS_PER_REQUEST = 512
NODATA = -9999.0
EARTH_RADIUS = 6378137.0  # Web Mercator sphere, metres


# ---------------------------------------------------------------------------
# Projections (EPSG:3857 <-> lat/lng)
# ---------------------------------------------------------------------------

def mercator_to_latlng(x, y):
    lon = math.degrees(x / EARTH_RADIUS)
    lat = math.degrees(2.0 * math.atan(math.exp(y / EARTH_RADIUS)) - math.pi / 2.0)
    return lat, lon


def latlng_to_mercator(lat, lon):
    x = math.radians(lon) * EARTH_RADIUS
    y = EARTH_RADIUS * math.log(math.tan(math.pi / 4.0 + math.radians(lat) / 2.0))
    return x, y


# ---------------------------------------------------------------------------
# Grid
# ---------------------------------------------------------------------------

def build_grid(center=None, bbox=None, size=None, step=30.0):
    """Return (width, height, origin_x, origin_y, cell_size, centres).

    centres: list of (x, y) EPSG:3857 cell centres, row-major, row 0 = north.
    origin is the top-left corner (west edge of col 0, north edge of row 0).
    """
    if bbox is not None:
        lat0, lng0, lat1, lng1 = bbox  # lat0/lng0 = SW, lat1/lng1 = NE
        x0, y0 = latlng_to_mercator(lat0, lng0)
        x1, y1 = latlng_to_mercator(lat1, lng1)
        width = max(1, int(round((x1 - x0) / step)))
        height = max(1, int(round((y1 - y0) / step)))
        origin_x, origin_y = x0, y1
    else:
        lat, lng = center
        cx, cy = latlng_to_mercator(lat, lng)
        width = height = size
        origin_x = cx - (width * step) / 2.0
        origin_y = cy + (height * step) / 2.0
    centres = []
    for row in range(height):
        y = origin_y - (row + 0.5) * step
        for col in range(width):
            x = origin_x + (col + 0.5) * step
            centres.append((x, y))
    return width, height, origin_x, origin_y, step, centres


# ---------------------------------------------------------------------------
# Elevation API
# ---------------------------------------------------------------------------

def fetch_elevations(centres, api_key):
    """Fetch elevations for EPSG:3857 centres. Returns list of float|None."""
    locations = []
    for (x, y) in centres:
        lat, lng = mercator_to_latlng(x, y)
        locations.append("%.7f,%.7f" % (lat, lng))
    values = []
    for i in range(0, len(locations), MAX_LOCATIONS_PER_REQUEST):
        batch = locations[i:i + MAX_LOCATIONS_PER_REQUEST]
        params = {"locations": "|".join(batch), "key": api_key}
        url = ELEVATION_URL + "?" + urllib.parse.urlencode(params)
        req = urllib.request.Request(url, headers={"User-Agent": "open-universe/1.0"})
        try:
            with urllib.request.urlopen(req, timeout=60) as resp:
                data = json.load(resp)
        except urllib.error.HTTPError as e:
            print("batch %d: HTTP %d (%s); marking %d cells NoData"
                  % (i // MAX_LOCATIONS_PER_REQUEST, e.code, e.reason, len(batch)),
                  file=sys.stderr)
            values.extend([None] * len(batch))
            continue
        except urllib.error.URLError as e:
            print("batch %d: network error (%s); marking %d cells NoData"
                  % (i // MAX_LOCATIONS_PER_REQUEST, e.reason, len(batch)),
                  file=sys.stderr)
            values.extend([None] * len(batch))
            continue
        if data.get("status") != "OK":
            print("batch %d: API status %s; marking %d cells NoData"
                  % (i // MAX_LOCATIONS_PER_REQUEST, data.get("status"), len(batch)),
                  file=sys.stderr)
            values.extend([None] * len(batch))
            continue
        for res in data.get("results", []):
            values.append(res.get("elevation"))
        if len(values) < i + len(batch):
            values.extend([None] * (i + len(batch) - len(values)))
    return values


def synthetic_elevation(x, y, origin_x, origin_y):
    """Smooth test hill (no network): 300 m base, 80 m peak. Deterministic."""
    dx = (x - origin_x) / 1000.0
    dy = (origin_y - y) / 1000.0
    return 300.0 + 80.0 * math.exp(-(dx * dx + dy * dy) / 8.0) \
        + 20.0 * math.sin(dx * 0.7) * math.cos(dy * 0.5)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    g = ap.add_mutually_exclusive_group(required=False)
    g.add_argument("--center", help="lat,lng of grid centre")
    g.add_argument("--bbox", help="lat0,lng0,lat1,lng1 (SW,NE corners)")
    ap.add_argument("--size", type=int, default=64,
                    help="cells per side with --center (default 64)")
    ap.add_argument("--step", type=float, default=30.0,
                    help="cell size in metres (default 30)")
    ap.add_argument("--output", required=True, help="output .vhf path")
    ap.add_argument("--dry-run", action="store_true",
                    help="print the request plan and estimated cost, call nothing")
    ap.add_argument("--self-test", action="store_true",
                    help="no key, no network: synthetic elevations, verify the writer")
    args = ap.parse_args()

    center = tuple(float(v) for v in args.center.split(",")) if args.center else None
    bbox = tuple(float(v) for v in args.bbox.split(",")) if args.bbox else None
    if center and len(center) != 2:
        ap.error("--center needs lat,lng")
    if bbox and len(bbox) != 4:
        ap.error("--bbox needs lat0,lng0,lat1,lng1")
    if not center and not bbox:
        if args.self_test:
            # Self-test needs a grid but no real place: use Red Deer.
            center = (52.27, -113.81)
        else:
            ap.error("one of --center / --bbox is required")
    width, height, ox, oy, step, centres = build_grid(
        center=center, bbox=bbox, size=args.size, step=args.step)
    n_cells = width * height
    n_requests = (n_cells + MAX_LOCATIONS_PER_REQUEST - 1) // MAX_LOCATIONS_PER_REQUEST
    billable = max(0, n_requests - 5000)
    cost = billable * 5.0 / 1000.0
    print("grid %dx%d, cell %.1f m, %d cells, %d API request(s), "
          "estimated cost $%.2f (after 5,000 free requests/month)"
          % (width, height, step, n_cells, n_requests, cost))
    if args.dry_run:
        return 0

    if args.self_test:
        values = [synthetic_elevation(x, y, ox, oy) for (x, y) in centres]
    else:
        api_key = os.environ.get("GOOGLE_MAPS_API_KEY") or \
            os.environ.get("GOOGLE_ELEVATION_API_KEY")
        if not api_key:
            print("no API key: set GOOGLE_MAPS_API_KEY in the environment "
                  "(or use --self-test / --dry-run)", file=sys.stderr)
            return 2
        raw = fetch_elevations(centres, api_key)
        values = [NODATA if v is None else float(v) for v in raw]
        n_bad = sum(1 for v in values if v == NODATA)
        if n_bad:
            print("%d / %d cells came back NoData" % (n_bad, n_cells), file=sys.stderr)
        if n_bad == n_cells:
            print("all cells failed; not writing an empty .vhf", file=sys.stderr)
            return 1

    write_vhf(args.output, width, height, ox, oy, step, NODATA, values)
    if args.self_test:
        # Read it back and verify the header + a sample value.
        with open(args.output, "rb") as f:
            blob = f.read()
        magic, w, h, ox2, oy2, cs, nd, mn, mx = struct.unpack("<4sIIffffff", blob[:36])
        assert magic == b"VHF1" and w == width and h == height
        # .vhf stores the origin as float32: at EPSG:3857 magnitudes
        # (~12.7M m) one float32 step is 1 m, so allow 2 m of round-trip
        # error. That is small next to a 30 m cell, but it is a real
        # property of the format -- see BUILD_REPORT.md.
        assert abs(ox2 - ox) < 2.0 and abs(oy2 - oy) < 2.0 and abs(cs - step) < 1e-6
        assert nd == NODATA
        first = struct.unpack_from("<f", blob, 36)[0]
        expect = synthetic_elevation(ox + 0.5 * step, oy - 0.5 * step, ox, oy)
        assert abs(first - expect) < 1e-3, (first, expect)
        print("self-test OK: header verified, first cell %.3f == synthetic %.3f"
              % (first, expect))
    return 0


if __name__ == "__main__":
    sys.exit(main())
