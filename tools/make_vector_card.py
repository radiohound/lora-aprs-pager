#!/usr/bin/env python3
"""Put vector map files on an SD card in the layout the pager reads (/LoRa_Tracker/Vector/), under the names it looks for.

  tools/make_vector_card.py /Volumes/CARD --grid DIR --cells n36w122 n36w124 [--land NAME=file.pmtiles ...] [--terrain NAME=file.pmtiles ...]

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
    p.add_argument('card'); p.add_argument('--grid'); p.add_argument('--cells', nargs='*', default=[])
    p.add_argument('--land', nargs='*', default=[]); p.add_argument('--terrain', nargs='*', default=[]); p.add_argument('--no-agency', action='store_true')
    p.add_argument('--credits'); p.add_argument('--raster-credits', metavar='REGION=FILE')
    a = p.parse_args()
    if not os.path.isdir(a.card):
        sys.exit(f'{a.card}: no such folder (is the card in?)')
    root = os.path.join(a.card, 'LoRa_Tracker', 'Vector')
    if a.cells and not a.grid:
        sys.exit('--cells needs --grid')
    for c in a.cells:
        put(os.path.join(a.grid, c, f'{c}_piece_vector_osm.pmtiles'), os.path.join(root, 'roads', f'{c}.pmtiles'))
        agency = os.path.join(a.grid, c, f'{c}_piece_vector.pmtiles')
        if not a.no_agency and os.path.exists(agency):
            put(agency, os.path.join(root, 'trails', f'{c}.pmtiles'))
    for folder, items in (('land', a.land), ('terrain', a.terrain)):
        for item in items:
            name, _, src = item.partition('=')
            if not src or '/' in name:
                sys.exit(f'--{folder} takes NAME=file.pmtiles')
            put(src, os.path.join(root, folder, f'{name}.pmtiles'))
    if a.credits:
        put_text(a.credits, os.path.join(root, 'credits.txt'))
    if a.raster_credits:
        region, _, src = a.raster_credits.partition('=')
        folder = os.path.join(a.card, 'LoRa_Tracker', 'Maps', region)
        if not src or not os.path.isdir(folder):
            sys.exit(f'--raster-credits takes REGION=FILE, and {folder} must exist')
        put_text(src, os.path.join(folder, 'credits.txt'))
    if (a.cells or a.land or a.terrain) and not a.credits and not os.path.exists(os.path.join(root, 'credits.txt')):
        print('NOTE: no Vector/credits.txt on the card yet. Map data usually has to be credited: add one with --credits.')
    for d, _, files in os.walk(root):                       # macOS leaves "._" companion files on FAT cards
        for f in files:
            if f.startswith('._'):
                os.remove(os.path.join(d, f))


if __name__ == '__main__':
    main()
