#!/usr/bin/env python3
"""Put vector map files on an SD card in the layout the pager reads (/LoRa_Tracker/Vector/), under the names it looks for.

  tools/make_vector_card.py /Volumes/CARD --base NAME=area.pmtiles --credits docs/credits-basemap.txt
  tools/make_vector_card.py /Volumes/CARD --grid DIR --cells n36w122 n36w124 [--land NAME=file.pmtiles ...] [--terrain NAME=file.pmtiles ...]

On Windows, give the card as its drive letter (for example E:/) and start the line with "python". Needs Python 3 and nothing else.

--base         public base map files (Protomaps layout, cut from their daily build: see docs/map-files.md), to base/NAME.pmtiles. A FOLDER
               stands for every .pmtiles file in it, each under its own name (the pieces made by tools/shard_map.py)
--grid DIR     terrain-pipeline's grid folder: DIR/<cell>/<cell>_piece_vector_osm.pmtiles goes to roads/<cell>.pmtiles (roads, trails,
               points of interest) and, when it exists, <cell>_piece_vector.pmtiles to trails/<cell>.pmtiles (agency trails).
--land         files with streams, water and contours (a state's vector file), to land/NAME.pmtiles
--terrain      shaded relief files (a park's, zooms 10 to 17), to terrain/NAME.pmtiles
--no-agency    leave the agency trails out
--credits FILE         the credits and licence notice for these files, to Vector/credits.txt (the pager shows it at start-up and in Help)
--raster-credits REGION=FILE   the same for a raster region, to LoRa_Tracker/Maps/REGION/credits.txt
The tool never writes credits of its own: what must be said depends on what your files were made from.
Only adds or replaces these files; everything else on the card is left alone. Each copy is checked against the original.
Check the sharing terms of every source before giving such a card or its files to anyone else.
"""
import argparse, filecmp, os, shutil, sys

FAT32_MOST = 2 ** 32 - 1          # the largest file a FAT32 card can hold, bytes


def check(src, base=False):
    """Stops before anything is copied if a file cannot go on the card or the pager could not read it."""
    if not os.path.isfile(src):
        sys.exit(f'{src}: no such file')
    with open(src, 'rb') as f:
        h = f.read(127)
    if len(h) < 127 or h[:7] != b'PMTiles' or h[7] != 3:
        sys.exit(f'{src}: not a PMTiles version 3 file')
    size = os.path.getsize(src)
    if size > FAT32_MOST:
        sys.exit(f'{src}: {size / 1e9:.1f} GB. A FAT32 card cannot hold a file of 4 GB or more: cut a smaller area')
    if base:                                   # header bytes: 97 directory compression, 98 tile compression, 99 tile type, 100/101 zooms
        if h[99] != 1:
            sys.exit(f'{src}: not vector tiles')
        if h[97] not in (1, 2) or h[98] not in (1, 2):
            sys.exit(f'{src}: compressed in a way the pager cannot read (it reads gzip)')
        if not h[100] <= 14 <= h[101]:
            sys.exit(f'{src}: holds zooms {h[100]} to {h[101]}; the pager needs zoom 14')


def put(src, dst):
    with open(src, 'rb') as f:
        if f.read(7) != b'PMTiles':
            sys.exit(f'{src}: not a PMTiles file')
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    if os.path.exists(dst) and filecmp.cmp(src, dst, shallow=False):
        print(f'  already there: {dst}')
        return
    shutil.copyfile(src, dst + '.part')
    if not filecmp.cmp(src, dst + '.part', shallow=False):
        sys.exit(f'copy differs from the original: {dst}')
    os.replace(dst + '.part', dst)
    print(f'  {os.path.getsize(dst) / 1e6:7.1f} MB  {dst}')


def put_text(src, dst):
    shutil.copyfile(src, dst)
    if not filecmp.cmp(src, dst, shallow=False):
        sys.exit(f'copy differs from the original: {dst}')
    print(f'  credits  {dst}')


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('card'); p.add_argument('--base', nargs='*', default=[]); p.add_argument('--grid'); p.add_argument('--cells', nargs='*', default=[])
    p.add_argument('--land', nargs='*', default=[]); p.add_argument('--terrain', nargs='*', default=[]); p.add_argument('--no-agency', action='store_true')
    p.add_argument('--credits'); p.add_argument('--raster-credits', metavar='REGION=FILE')
    a = p.parse_args()
    if not os.path.isdir(a.card):
        sys.exit(f'{a.card}: no such folder (is the card in?)')
    root = os.path.join(a.card, 'LoRa_Tracker', 'Vector')
    if a.cells and not a.grid:
        sys.exit('--cells needs --grid')
    jobs = []                                  # (from, to): all are checked before the first is copied
    for c in a.cells:
        jobs.append((os.path.join(a.grid, c, f'{c}_piece_vector_osm.pmtiles'), os.path.join(root, 'roads', f'{c}.pmtiles')))
        agency = os.path.join(a.grid, c, f'{c}_piece_vector.pmtiles')
        if not a.no_agency and os.path.exists(agency):
            jobs.append((agency, os.path.join(root, 'trails', f'{c}.pmtiles')))
    base_items = []
    for item in a.base:
        if '=' not in item and os.path.isdir(item):
            found = sorted(f for f in os.listdir(item) if f.endswith('.pmtiles') and not f.startswith('.'))
            if not found:
                sys.exit(f'{item}: no .pmtiles files in this folder')
            base_items += [f'{f[:-len(".pmtiles")]}={os.path.join(item, f)}' for f in found]
        else:
            base_items.append(item)
    for folder, items in (('base', base_items), ('land', a.land), ('terrain', a.terrain)):
        for item in items:
            name, _, src = item.partition('=')
            if not src or '/' in name:
                sys.exit(f'--{folder} takes NAME=file.pmtiles')
            jobs.append((src, os.path.join(root, folder, f'{name}.pmtiles')))
    base_folder = os.path.join(root, 'base')
    on_card = {f for f in os.listdir(base_folder) if f.endswith('.pmtiles') and not f.startswith('.')} if os.path.isdir(base_folder) else set()
    total = len(on_card | {os.path.basename(dst) for _, dst in jobs if os.path.dirname(dst) == base_folder})
    if total > 128:
        sys.exit(f'Vector/base would hold {total} map files: the pager reads at most 128 (cut larger pieces, or take some off the card)')
    for src, dst in jobs:
        check(src, os.path.dirname(dst) == base_folder)
    for src, dst in jobs:
        put(src, dst)
    if a.credits:
        put_text(a.credits, os.path.join(root, 'credits.txt'))
    if a.raster_credits:
        region, _, src = a.raster_credits.partition('=')
        folder = os.path.join(a.card, 'LoRa_Tracker', 'Maps', region)
        if not src or not os.path.isdir(folder):
            sys.exit(f'--raster-credits takes REGION=FILE, and {folder} must exist')
        put_text(src, os.path.join(folder, 'credits.txt'))
    maps = os.path.join(a.card, 'LoRa_Tracker', 'Maps')
    if jobs and not a.base and not (os.path.isdir(maps) and any(os.path.isdir(os.path.join(maps, e)) for e in os.listdir(maps))) and not os.path.isdir(os.path.join(a.card, 'maps')):
        print('NOTE: no raster map folder on the card. The public base map works without one; other vector files need one for zooms up to 14.')
    if (a.base or a.cells or a.land or a.terrain) and not a.credits and not os.path.exists(os.path.join(root, 'credits.txt')):
        print('NOTE: no Vector/credits.txt on the card yet. Map data usually has to be credited: add one with --credits.')
    for d, _, files in os.walk(root):                       # macOS leaves "._" companion files on FAT cards
        for f in files:
            if f.startswith('._'):
                os.remove(os.path.join(d, f))


if __name__ == '__main__':
    main()
