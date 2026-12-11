#!/usr/bin/env python3
"""Fetch XYZ raster tiles over a bbox + zoom range into a PMTiles v3 archive.

Generic tool: you pass the tile URL template (or a TileJSON URL) and a bbox.
Tiles are cached on disk, so re-runs and zoom-range extensions don't re-hit the
server. Intended for the DMH-W3050NEX map project (byte-range PMTiles on device),
but has no hard-coded endpoints.

Requires:  pip install pmtiles   (run inside a venv)

Example (New England, 256px, z5-9):
  build-pmtiles.py \
    --tilejson https://HOST/styles/256/WDB_OSM.json \
    --bbox -73.8,40.9,-66.8,47.5 --minzoom 5 --maxzoom 9 \
    --cache ./cache --out newengland.pmtiles
"""
import argparse, json, math, os, sys, time, urllib.request, urllib.error
from concurrent.futures import ThreadPoolExecutor, as_completed
from pmtiles.writer import Writer
from pmtiles.tile import zxy_to_tileid, TileType, Compression

UA = "pmtiles-builder/1.0 (+local tooling)"   # generic; no personal data

def tile_x(lon, z):
    return int((lon + 180.0) / 360.0 * (2 ** z))

def tile_y(lat, z):
    r = math.radians(lat)
    return int((1.0 - math.asinh(math.tan(r)) / math.pi) / 2.0 * (2 ** z))

def clamp(v, lo, hi):
    return max(lo, min(hi, v))

def tiles_for_bbox(bbox, zmin, zmax):
    w, s, e, n = bbox
    for z in range(zmin, zmax + 1):
        m = 2 ** z - 1
        x0 = clamp(tile_x(w, z), 0, m); x1 = clamp(tile_x(e, z), 0, m)
        y0 = clamp(tile_y(n, z), 0, m); y1 = clamp(tile_y(s, z), 0, m)   # north -> smaller y
        for x in range(min(x0, x1), max(x0, x1) + 1):
            for y in range(min(y0, y1), max(y0, y1) + 1):
                yield z, x, y

def fetch(url, retries=3, timeout=30):
    last = None
    for i in range(retries):
        try:
            req = urllib.request.Request(url, headers={"User-Agent": UA})
            with urllib.request.urlopen(req, timeout=timeout) as r:
                return r.read()
        except urllib.error.HTTPError as ex:
            if ex.code == 404:
                return None
            last = ex
        except Exception as ex:
            last = ex
        time.sleep(0.5 * (i + 1))
    raise last

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    g = ap.add_mutually_exclusive_group(required=True)
    g.add_argument("--tilejson", help="TileJSON URL (reads the tile template from it)")
    g.add_argument("--template", help="tile URL template with {z}/{x}/{y}")
    ap.add_argument("--bbox", help="W,S,E,N in degrees (single region)")
    ap.add_argument("--minzoom", type=int)
    ap.add_argument("--maxzoom", type=int)
    ap.add_argument("--region", action="append", default=[],
                    help="W,S,E,N:zmin:zmax  (repeatable; merged into one archive)")
    ap.add_argument("--out", required=True, help="output .pmtiles path")
    ap.add_argument("--cache", default="./tilecache", help="on-disk tile cache dir")
    ap.add_argument("--concurrency", type=int, default=4)
    ap.add_argument("--name", default="map")
    ap.add_argument("--attribution", default="")
    args = ap.parse_args()

    regions = []   # list of (bbox, zmin, zmax)
    for r in args.region:
        p = r.split(":")
        assert len(p) == 3, "region must be W,S,E,N:zmin:zmax"
        bb = tuple(float(v) for v in p[0].split(","))
        assert len(bb) == 4, "region bbox must be W,S,E,N"
        regions.append((bb, int(p[1]), int(p[2])))
    if args.bbox:
        assert args.minzoom is not None and args.maxzoom is not None, "--bbox needs --minzoom/--maxzoom"
        bb = tuple(float(v) for v in args.bbox.split(","))
        assert len(bb) == 4, "bbox must be W,S,E,N"
        regions.append((bb, args.minzoom, args.maxzoom))
    assert regions, "give --bbox (+--minzoom/--maxzoom) and/or one or more --region"
    # union bbox + overall zoom span for the header
    bbox = (min(b[0][0] for b in regions), min(b[0][1] for b in regions),
            max(b[0][2] for b in regions), max(b[0][3] for b in regions))
    minzoom_all = min(b[1] for b in regions)
    attribution = args.attribution

    template = args.template
    if args.tilejson:
        tj = json.loads(fetch(args.tilejson))
        template = tj["tiles"][0]
        attribution = attribution or tj.get("attribution", "")
        print(f"tilejson: template={template} tileSize={tj.get('tileSize')} zoom={tj.get('minzoom')}-{tj.get('maxzoom')}")

    want_set = set(); want = []
    for (bb, zmn, zmx) in regions:
        for t in tiles_for_bbox(bb, zmn, zmx):
            if t not in want_set:
                want_set.add(t); want.append(t)
    per_zoom = {}
    for z, _, _ in want:
        per_zoom[z] = per_zoom.get(z, 0) + 1
    print("regions: " + " | ".join(f"{bb} z{zmn}-{zmx}" for bb, zmn, zmx in regions))
    print("tiles per zoom: " + ", ".join(f"z{z}={per_zoom[z]}" for z in sorted(per_zoom)) + f"  TOTAL={len(want)}")

    os.makedirs(args.cache, exist_ok=True)
    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)

    def cache_path(z, x, y):
        d = os.path.join(args.cache, str(z), str(x))
        return d, os.path.join(d, f"{y}.png")

    # download missing tiles into the cache (parallel)
    todo = []
    for z, x, y in want:
        _, p = cache_path(z, x, y)
        if not os.path.exists(p):
            todo.append((z, x, y))
    print(f"cached already: {len(want) - len(todo)}   to download: {len(todo)}")

    def dl(t):
        z, x, y = t
        url = template.replace("{z}", str(z)).replace("{x}", str(x)).replace("{y}", str(y))
        data = fetch(url)
        if data is None:
            return t, 0
        d, p = cache_path(z, x, y)
        os.makedirs(d, exist_ok=True)
        tmp = p + ".part"
        with open(tmp, "wb") as f:
            f.write(data)
        os.replace(tmp, p)
        return t, len(data)

    done = 0; bytes_ = 0; t0 = time.time()
    with ThreadPoolExecutor(max_workers=args.concurrency) as ex:
        for fut in as_completed(ex.submit(dl, t) for t in todo):
            t, nb = fut.result()
            done += 1; bytes_ += nb
            if done % 25 == 0 or done == len(todo):
                dt = time.time() - t0
                print(f"  dl {done}/{len(todo)}  {bytes_/1e6:.1f} MB  {done/max(dt,0.01):.1f} tiles/s")

    # assemble PMTiles (write in ascending tileid order -> clustered)
    present = []
    for z, x, y in want:
        _, p = cache_path(z, x, y)
        if os.path.exists(p) and os.path.getsize(p) > 0:
            present.append((zxy_to_tileid(z, x, y), p))
    present.sort(key=lambda e: e[0])
    print(f"writing {len(present)} tiles -> {args.out}")

    def e7(v): return int(round(v * 1e7))
    w, s, e, n = bbox
    header = {
        "tile_type": TileType.PNG,
        "tile_compression": Compression.NONE,
        "min_lon_e7": e7(w), "min_lat_e7": e7(s),
        "max_lon_e7": e7(e), "max_lat_e7": e7(n),
        "center_zoom": minzoom_all,
        "center_lon_e7": e7((w + e) / 2), "center_lat_e7": e7((s + n) / 2),
    }
    metadata = {"name": args.name, "format": "png"}
    if attribution:
        metadata["attribution"] = attribution

    with open(args.out, "wb") as f:
        wr = Writer(f)
        for tileid, p in present:
            with open(p, "rb") as tf:
                wr.write_tile(tileid, tf.read())
        wr.finalize(header, metadata)
    print(f"done: {args.out}  ({os.path.getsize(args.out)/1e6:.1f} MB)")

if __name__ == "__main__":
    main()
