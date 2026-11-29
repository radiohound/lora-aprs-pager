#!/usr/bin/env python3
"""Compare src/vtiles.h (through tools/vt_dump.cpp) with the Python readers (pmtiles, mapbox_vector_tile) on real files.

Usage: tools/check_vtiles.py VT_DUMP_PROGRAM file.pmtiles [more.pmtiles]     Needs: pip install pmtiles mapbox-vector-tile
Checks the same random tiles at zooms 6 to the file's top zoom: unpacked size, and per layer the features, points, coordinate sums and classes.
"""
import gzip, math, random, subprocess, sys
import mapbox_vector_tile as mvt
from pmtiles.reader import Reader, MmapSource


def txy(lat, lon, z):
    n = 2 ** z
    return int((lon + 180) / 360 * n), int((1 - math.asinh(math.tan(math.radians(lat))) / math.pi) / 2 * n)


def expected(raw):
    out = {}
    for name, layer in mvt.decode(raw, y_coord_down=True).items():
        sx = sy = pts = cls = 0
        for f in layer['features']:
            g = f['geometry']; t = g['type']; c = g['coordinates']
            lines = []
            if t == 'LineString': lines = [c]
            elif t == 'MultiLineString': lines = c
            elif t == 'Polygon': lines = [r[:-1] for r in c]                 # the reader reports "close", not a repeat of the first point
            elif t == 'MultiPolygon': lines = [r[:-1] for p in c for r in p]
            for line in lines:
                for x, y in line: sx += x; sy += y; pts += 1
            v = f['properties'].get('class')
            if isinstance(v, str): cls += len(v.encode())
        out[name] = (len(layer['features']), pts, sx, sy, cls)
    return out


def main():
    prog, files = sys.argv[1], sys.argv[2:]
    random.seed(7)
    places = [(37.19, -121.43), (37.789, -122.405), (37.339, -121.894), (34.05, -118.25), (39.5, -121.5)]
    total = bad = 0
    for path in files:
        r = Reader(MmapSource(open(path, 'rb'))); top = r.header()['max_zoom']
        asks = []
        for z in range(6, top + 1):
            for la, lo in places + [(random.uniform(33, 41), random.uniform(-123, -117)) for _ in range(6)]:
                asks.append((z, *txy(la, lo, z)))
        lines = subprocess.run([prog, path] + ['%d/%d/%d' % a for a in asks], capture_output=True, text=True, check=True).stdout.splitlines()
        got, cur = {}, None
        for ln in lines:
            if not ln.startswith('  '):
                key, rest = ln.split(' ', 1); cur = got.setdefault(key, {'size': None if rest == 'missing' else int(rest.split()[1]), 'layers': {}})
            else:
                p = ln.split(); cur['layers'][p[0]] = tuple(int(v) for v in p[1:])
        for a in asks:
            key = '%d/%d/%d' % a; d = r.get(*a); total += 1
            if d is None:
                if got[key]['size'] is not None: bad += 1; print(path, key, 'reader found a tile that is not there')
                continue
            raw = gzip.decompress(d) if d[:2] == b'\x1f\x8b' else d
            want = expected(raw)
            have = {k: v for k, v in got[key]['layers'].items() if v[0]}
            if got[key]['size'] != len(raw) or have != want:
                bad += 1; print(path, key, 'DIFFERS: size', got[key]['size'], len(raw), '\n  reader', have, '\n  python', want)
    print(f'{total} tiles compared, {bad} different')
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()
