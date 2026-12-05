#!/usr/bin/env python3
"""Make a shaded relief ("terrain") file for the pager from elevation data you download yourself.

  tools/make_terrain.py --area WEST SOUTH EAST NORTH --out hills.pmtiles ELEVATION.tif [MORE.tif ...]

WEST SOUTH EAST NORTH are degrees (west and south of Greenwich/the equator are negative). The elevation files are GeoTIFFs of heights, in any
projection GDAL knows: in the United States the USGS 3DEP 1/3 arc-second (about 10 m) tiles from https://apps.nationalmap.gov/downloader/ .
Needs GDAL (gdalwarp, gdaldem, gdal_translate, gdaladdo) and the pmtiles program (https://github.com/protomaps/go-pmtiles/releases).

The result holds grey 256 px JPEG tiles at zooms 11 to 14, which the pager draws under its maps (14 is enlarged for 15 to 17). The area is
widened to whole zoom 11 tiles (about 15 to 20 km), so that no tile has an empty, black part. Put it on the card with
tools/make_vector_card.py --terrain NAME=hills.pmtiles --credits FILE
"""
import argparse, math, os, shutil, subprocess, sys, tempfile

HALF = 20037508.342789244                     # half the width of the web map, metres
Z14 = 2 * HALF / (256 * 2 ** 14)              # metres per pixel at zoom 14
Z11_TILE = 2 * HALF / 2 ** 11


def mercator(lon, lat):
    return lon * HALF / 180, math.log(math.tan((90 + lat) * math.pi / 360)) * HALF / math.pi


def whole_tiles(w, s, e, n):
    """The area in web map metres, widened to whole zoom 11 tiles."""
    x0, y0 = mercator(w, s); x1, y1 = mercator(e, n)
    down = lambda v: math.floor((v + HALF) / Z11_TILE) * Z11_TILE - HALF
    up = lambda v: math.ceil((v + HALF) / Z11_TILE) * Z11_TILE - HALF
    return down(x0), down(y0), up(x1), up(y1)


def run(*cmd):
    print("  " + cmd[0], flush=True)
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        sys.exit(f"{cmd[0]} failed:\n{r.stderr.strip()[-1500:]}")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("elevation", nargs="+")
    ap.add_argument("--area", nargs=4, type=float, required=True, metavar=("WEST", "SOUTH", "EAST", "NORTH"))
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    w, s, e, n = a.area
    if not (-180 <= w < e <= 180 and -85 <= s < n <= 85):
        sys.exit("--area is WEST SOUTH EAST NORTH in degrees, west of east and south of north")
    for tool in ("gdalwarp", "gdaldem", "gdal_translate", "gdaladdo", "pmtiles"):
        if not shutil.which(tool):
            sys.exit(f"{tool} is not installed (GDAL and pmtiles are needed)")
    x0, y0, x1, y1 = whole_tiles(w, s, e, n)
    pixels = round((x1 - x0) / Z14) * round((y1 - y0) / Z14)
    if pixels > 1.5e9:
        sys.exit("that area is very large (over about 25,000 square kilometres at mid latitudes): make it in several pieces")
    # the web map stretches distances by 1 / cos(latitude): the heights are stretched the same, so that slopes look as steep as they are
    z = 1 / math.cos(math.radians((s + n) / 2))
    with tempfile.TemporaryDirectory() as t:
        merc, shade, mb = (os.path.join(t, f) for f in ("merc.tif", "shade.tif", "shade.mbtiles"))
        print(f"area widened to whole tiles; {pixels / 1e6:.0f} million points")
        run("gdalwarp", "-q", "-multi", "-wo", "NUM_THREADS=ALL_CPUS", "-t_srs", "EPSG:3857", "-r", "cubic", "-dstnodata", "-9999",
            "-te", str(x0), str(y0), str(x1), str(y1), "-tr", str(Z14), str(Z14), "-co", "TILED=YES", *a.elevation, merc)
        info = subprocess.run(["gdalinfo", "-approx_stats", merc], capture_output=True, text=True).stdout
        run("gdaldem", "hillshade", "-q", "-z", f"{z:.3f}", "-compute_edges", merc, shade)
        run("gdal_translate", "-q", "-of", "MBTILES", "-co", "TILE_FORMAT=JPEG", "-co", "QUALITY=75", shade, mb)
        run("gdaladdo", "-q", "-r", "average", mb, "2", "4", "8")
        if os.path.exists(a.out):
            sys.exit(f"{a.out} already exists: not overwritten")
        run("pmtiles", "convert", mb, a.out)
    valid = [l for l in info.splitlines() if "STATISTICS_VALID_PERCENT" in l]
    if valid and float(valid[0].split("=")[1]) < 99.5:
        print(f"note: only {float(valid[0].split('=')[1]):.0f} % of the area has heights in your files; the rest will be black. Add the missing files.")
    print(f"done: {a.out}, {os.path.getsize(a.out) / 1e6:.1f} MB")


if __name__ == "__main__":
    main()
