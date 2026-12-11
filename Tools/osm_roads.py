#!/usr/bin/env python3
"""osm_roads.py -- OpenStreetMap roads -> polylines for the voxel world.

Fetches road ways for a small bounding box from the Overpass API and
emits them as polylines in EPSG:3857 metres (the same frame as .vhf and
.vxc). Roads are the third layer of the world model, after terrain
(.vhf, from NASA/Google elevation) and buildings (.vxc, from Microsoft
footprints): they give the street network the world is built around.

Output is JSON (inspectable; the UE side reads it with its built-in JSON
parser, or a later step converts it to a binary .vrd):

    {"origin": [x, y], "bbox": [lat0, lng0, lat1, lng1],
     "roads": [{"highway": "residential", "name": "Gaetz Ave",
                "points": [[x, y], ...]}, ...]}

`origin` is the bbox SW corner in EPSG:3857 metres; points are absolute
in the same frame. `highway` is the OSM highway=* tag value; `name` is
the road name where tagged (often absent).

Usage:
    python3 osm_roads.py --bbox 52.26,-113.82,52.28,-113.80 \
        --output reddeer-roads.json
    python3 osm_roads.py --bbox 52.26,-113.82,52.28,-113.80 \
        --output /tmp/roads.json --dry-run
    python3 osm_roads.py --self-test   # no network: embedded sample

Keep the bbox SMALL (a few km across). Overpass is a shared public
service: one small query per run, 30 s timeout, no bulk downloads.
Overpass source data is (c) OpenStreetMap contributors, ODbL.
"""

import argparse
import json
import math
import sys
import urllib.error
import urllib.parse
import urllib.request

OVERPASS_URL = "https://overpass-api.de/api/interpreter"
EARTH_RADIUS = 6378137.0


def latlng_to_mercator(lat, lon):
    x = math.radians(lon) * EARTH_RADIUS
    y = EARTH_RADIUS * math.log(math.tan(math.pi / 4.0 + math.radians(lat) / 2.0))
    return x, y


def build_query(bbox):
    lat0, lng0, lat1, lng1 = bbox
    return ("[out:json][timeout:30];"
            "way[\"highway\"](%s,%s,%s,%s);out geom;"
            % (lat0, lng0, lat1, lng1))


def parse_overpass(data):
    """Overpass JSON -> road list. Each way becomes one polyline."""
    roads = []
    for el in data.get("elements", []):
        if el.get("type") != "way":
            continue
        geom = el.get("geometry") or []
        if len(geom) < 2:
            continue
        tags = el.get("tags") or {}
        points = []
        for node in geom:
            x, y = latlng_to_mercator(node["lat"], node["lon"])
            points.append([round(x, 2), round(y, 2)])
        roads.append({"highway": tags.get("highway", "unknown"),
                      "name": tags.get("name", ""),
                      "points": points})
    return roads


def fetch_roads(bbox):
    query = build_query(bbox)
    body = urllib.parse.urlencode({"data": query}).encode("utf-8")
    req = urllib.request.Request(
        OVERPASS_URL, data=body,
        headers={"User-Agent": "open-universe/1.0",
                 "Content-Type": "application/x-www-form-urlencoded"})
    with urllib.request.urlopen(req, timeout=60) as resp:
        return json.load(resp)


SELF_TEST_DATA = {
    "elements": [
        {"type": "way", "id": 1,
         "tags": {"highway": "residential", "name": "Test St"},
         "geometry": [{"lat": 52.27, "lon": -113.81},
                      {"lat": 52.27, "lon": -113.80},
                      {"lat": 52.28, "lon": -113.80}]},
        {"type": "way", "id": 2,
         "tags": {"highway": "footway"},
         "geometry": [{"lat": 52.27, "lon": -113.81},
                      {"lat": 52.28, "lon": -113.81}]},
        {"type": "node", "id": 3, "lat": 52.27, "lon": -113.81},
    ]
}


def self_test():
    roads = parse_overpass(SELF_TEST_DATA)
    assert len(roads) == 2, roads  # the bare node is ignored
    assert roads[0]["highway"] == "residential"
    assert roads[0]["name"] == "Test St"
    assert len(roads[0]["points"]) == 3
    assert roads[1]["highway"] == "footway"
    # First point of road 0 is the bbox corner; check the mercator math.
    x0, y0 = latlng_to_mercator(52.27, -113.81)
    assert abs(roads[0]["points"][0][0] - round(x0, 2)) < 0.01
    assert abs(roads[0]["points"][0][1] - round(y0, 2)) < 0.01
    print("self-test OK: 2 ways parsed (node ignored), mercator math verified")
    return roads


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--bbox", help="lat0,lng0,lat1,lng1 (SW,NE corners)")
    ap.add_argument("--output", help="output JSON path")
    ap.add_argument("--dry-run", action="store_true",
                    help="print the query and bbox size, call nothing")
    ap.add_argument("--self-test", action="store_true",
                    help="parse an embedded sample, no network")
    args = ap.parse_args()

    if args.self_test:
        self_test()
        return 0
    if not args.bbox or not args.output:
        ap.error("--bbox and --output are required (or use --self-test)")
    bbox = tuple(float(v) for v in args.bbox.split(","))
    if len(bbox) != 4:
        ap.error("--bbox needs lat0,lng0,lat1,lng1")
    lat0, lng0, lat1, lng1 = bbox
    x0, y0 = latlng_to_mercator(lat0, lng0)
    x1, y1 = latlng_to_mercator(lat1, lng1)
    print("bbox %.4f,%.4f .. %.4f,%.4f (%.0f m x %.0f m)"
          % (lat0, lng0, lat1, lng1, x1 - x0, y1 - y0))
    if args.dry_run:
        print(build_query(bbox))
        return 0
    try:
        data = fetch_roads(bbox)
    except urllib.error.HTTPError as e:
        print("Overpass HTTP %d (%s); not writing output" % (e.code, e.reason),
              file=sys.stderr)
        return 1
    except (urllib.error.URLError, TimeoutError) as e:
        # TimeoutError (socket timeout) is not a URLError; catch it too so
        # a slow/unreachable Overpass fails cleanly instead of trace-backing.
        reason = getattr(e, "reason", e)
        print("Overpass unreachable (%s); not writing output" % reason,
              file=sys.stderr)
        return 1
    roads = parse_overpass(data)
    total_points = sum(len(r["points"]) for r in roads)
    out = {"origin": [round(x0, 2), round(y0, 2)], "bbox": list(bbox),
           "roads": roads}
    with open(args.output, "w", encoding="utf-8") as f:
        json.dump(out, f)
    by_type = {}
    for r in roads:
        by_type[r["highway"]] = by_type.get(r["highway"], 0) + 1
    print("wrote %s: %d roads, %d points; by type %s"
          % (args.output, len(roads), total_points, by_type))
    return 0


if __name__ == "__main__":
    sys.exit(main())
