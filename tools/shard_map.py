#!/usr/bin/env python3
"""Split an area of a big public base map into pieces no larger than a chosen size, for a FAT32 SD card.

    python3 tools/shard_map.py SOURCE.pmtiles --bbox=W,S,E,N --max-mb 500 --out FOLDER [--name europe] [--plan-only]

The area is measured (`pmtiles extract --dry-run`); while a piece is too large it is cut in two across its longer side and each half
measured again, so dense places get smaller pieces than empty ones. The cuts run along zoom 10 tile edges: from zoom 10 in, no tile is in
two pieces (wider tiles are repeated, which costs little). The pieces are then cut out with `pmtiles extract` and checked with
`pmtiles verify`. The pager picks the right file by itself (Vector/base/ takes up to 128 files).

SOURCE should be a file on your own disk: from a web address this makes a great many requests. Existing files are never replaced.
The method (halve until each piece fits) is the one in the author's map pipeline (shard_raster.py).
"""
import argparse, json, math, os, re, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

SPLIT_Z = 10
UNIT = {'B': 1, 'kB': 1e3, 'KB': 1e3, 'MB': 1e6, 'GB': 1e9}


def x_of(lon): return (lon + 180) / 360 * 2 ** SPLIT_Z
def y_of(lat): return (1 - math.asinh(math.tan(math.radians(lat))) / math.pi) / 2 * 2 ** SPLIT_Z
def lon_of(x): return x / 2 ** SPLIT_Z * 360 - 180
def lat_of(y): return math.degrees(math.atan(math.sinh(math.pi * (1 - 2 * y / 2 ** SPLIT_Z))))


def text(box):
    """west,south,east,north for pmtiles, drawn in by a hair so a cut on a tile edge does not take in the neighbouring row of tiles"""
    x0, y0, x1, y1 = box                       # tile coordinates at SPLIT_Z; y grows southwards
    e = 1e-6
    return ','.join(f'{v:.7f}' for v in (lon_of(x0) + e, lat_of(y1) + e, lon_of(x1) - e, lat_of(y0) - e))


def run(args):
    r = subprocess.run(args, capture_output=True, text=True)
    if r.returncode:
        sys.exit(f'failed: {" ".join(args)}\n{r.stderr or r.stdout}')
    return r.stdout + r.stderr


def measure(source, box):
    out = run(['pmtiles', 'extract', source, os.devnull + '.never', '--bbox=' + text(box), '--maxzoom=14', '--dry-run'])
    m = re.search(r'archive size of ([0-9.]+) ?([kKMG]?B)', out)
    if not m:
        sys.exit(f'could not read the size from pmtiles:\n{out}')
    return float(m.group(1)) * UNIT[m.group(2)]


def halve(box):
    """Two halves along the longer side, cut on a tile edge; None if the box is one tile."""
    x0, y0, x1, y1 = box
    wide = x1 - x0 >= y1 - y0
    lo, hi = (x0, x1) if wide else (y0, y1)
    if hi - lo < 2:
        wide = not wide
        lo, hi = (x0, x1) if wide else (y0, y1)
        if hi - lo < 2:
            return None
    mid = (lo + hi) // 2
    return [(x0, y0, mid, y1), (mid, y0, x1, y1)] if wide else [(x0, y0, x1, mid), (x0, mid, x1, y1)]


def plan(source, box, most, pool):
    pieces, waiting = [], [box]
    while waiting:
        next_round = []
        for b, size in zip(waiting, pool.map(lambda b: measure(source, b), waiting)):
            halves = halve(b) if size > most else None
            if halves:
                next_round += halves
            else:
                if size > most:
                    print(f'  one zoom {SPLIT_Z} tile is already {size / 1e6:.0f} MB: kept whole')
                pieces.append((b, size))
        waiting = next_round
    return sorted(pieces, key=lambda p: (p[0][1], p[0][0]))


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('source'); p.add_argument('--bbox', required=True); p.add_argument('--max-mb', type=float, required=True)
    p.add_argument('--out', required=True); p.add_argument('--name', default='map'); p.add_argument('--plan-only', action='store_true')
    p.add_argument('--jobs', type=int, default=4)
    a = p.parse_args()
    if not re.fullmatch(r'-?\d+(\.\d+)?(,-?\d+(\.\d+)?){3}', a.bbox):
        sys.exit('--bbox is west,south,east,north in degrees')
    w, s, e, n = map(float, a.bbox.split(','))
    if not (-180 <= w < e <= 180 and -85 <= s < n <= 85):
        sys.exit('--bbox: west must be less than east, and south less than north')
    if a.max_mb < 5 or a.max_mb > 4000:
        sys.exit('--max-mb: between 5 and 4000 (a FAT32 card cannot hold a file of 4 GB or more)')
    if not a.source.startswith('http') and not os.path.isfile(a.source):
        sys.exit(f'{a.source}: no such file')
    box = (math.floor(x_of(w)), math.floor(y_of(n)), math.ceil(x_of(e)), math.ceil(y_of(s)))      # out to whole tiles
    with ThreadPoolExecutor(a.jobs) as pool:
        pieces = plan(a.source, box, a.max_mb * 1e6, pool)
        sizes = [x[1] for x in pieces]
        print(f'{len(pieces)} pieces of at most {a.max_mb:.0f} MB: largest {max(sizes) / 1e6:.0f} MB, smallest {min(sizes) / 1e6:.1f} MB, '
              f'together {sum(sizes) / 1e9:.2f} GB')
        if len(pieces) > 128:
            print('  NOTE: the pager reads at most 128 files in Vector/base/')
        if a.plan_only:
            return
        os.makedirs(a.out, exist_ok=True)
        names = [f'{a.name}-{i + 1:03d}.pmtiles' for i in range(len(pieces))]
        for nm in names:
            if os.path.exists(os.path.join(a.out, nm)):
                sys.exit(f'{os.path.join(a.out, nm)} exists: nothing replaced')

        def cut(job):
            (b, _), nm = job
            path = os.path.join(a.out, nm)
            run(['pmtiles', 'extract', a.source, path + '.part', '--bbox=' + text(b), '--maxzoom=14', '-q'])
            run(['pmtiles', 'verify', path + '.part'])
            os.replace(path + '.part', path)
            return {'file': nm, 'bytes': os.path.getsize(path), 'bbox': [float(v) for v in text(b).split(',')]}

        done = list(pool.map(cut, zip(pieces, names)))
    json.dump({'source': os.path.basename(a.source), 'bbox': a.bbox, 'max_mb': a.max_mb, 'pieces': done},
              open(os.path.join(a.out, a.name + '-pieces.json'), 'w'), indent=1)
    big = max(d['bytes'] for d in done)
    print(f'cut and verified: {len(done)} files, {sum(d["bytes"] for d in done) / 1e9:.2f} GB, largest {big / 1e6:.0f} MB, in {a.out}')


if __name__ == '__main__':
    main()
