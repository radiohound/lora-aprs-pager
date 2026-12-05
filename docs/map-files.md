# Map files on the SD card

The pager draws two kinds of map from a FAT32 card, which it only reads.

* **Raster tiles**, up to zoom 14: `/LoRa_Tracker/Maps/<REGION>/<z>/<x>/<y>.png|jpg`, 256 px, in the standard web-map numbering. Zoom
  levels 6, 7, 8, 10, 12 and 14. This is the T-Deck LoRa APRS firmware's layout, so one card serves both. **Optional with a public base map**
  (below); the first region folder found is used.
* **Close-up maps**, zooms 15 to 17, in `/LoRa_Tracker/Vector/`. **All optional.** Where there is neither a roads file nor a base map, the zoom stops at 14.

There are two ways to get close-up maps:

* **The public base map** (new): a free map of OpenStreetMap, in Protomaps' layout. For the United States and Europe the
  **[map page](https://radiohound.github.io/lora-aprs-pager/)** puts your area on the card; for anywhere in the world you can cut it with typed
  commands. See the next section. It has **no terrain and no contour lines** (to make terrain yourself, see [below](#making-your-own-terrain)).
* **Files of your own making**, in the layers described under "Format". The author's come from their own map-making pipeline, which is not
  published, and are not offered for download.

**With the public base map a card needs no raster tiles** (new; tried parked and on one short drive): it is drawn at every zoom, 6 to 17. Where it has no tile at a zoom from 6 to 14 (as at the
edge of a downloaded area, where wider tiles reach further than close ones) the nearest wider one, up to four zoom levels out, is drawn larger; where there is nothing
to draw at all the screen says "No map here at this zoom". If the card
also has raster tiles, they come first at zooms 6 to 14: the public map is drawn there only where there is no raster tile for the middle of
the screen. With files of your own making and no public base map, a card still needs raster tiles for zooms up to 14.

## The public base map

**It needs release v0.1.0-alpha.3 or later.** v0.1.0-alpha.2 and older cannot show these maps.

### The easy way: the map page

**[radiohound.github.io/lora-aprs-pager](https://radiohound.github.io/lora-aprs-pager/)** makes the map for the **United States (including
Alaska and Hawaii) and Europe**, from the author's copies. Nothing to install.

1. Format the card **FAT32** if it is not already. The page never formats or erases a card.
2. Move and zoom to your area, **draw a shape** around it, or press **Western US**, **Eastern US** or **Europe** for a whole one.
3. The page says how large it will be. Large areas are cut into pieces for you ([why](#large-areas-split-them-into-pieces)).
4. Press **Save to SD card** and choose **the card itself**, not a folder on it. The maps go in `LoRa_Tracker/Vector/base/` and the credits in
   `LoRa_Tracker/Vector/credits.txt` (added to what is there). It asks before it replaces a file.
5. When it says **Saved**, eject the card safely, put it in the pager and switch the pager off and on.

**Saving straight to a card needs Chrome or Edge on a computer.** Other browsers can download an area small enough to be one file (about
500 MB at most), which you then copy into those folders yourself. If a large save is interrupted, save again **with the same area and name**:
pieces already on the card are kept. The page remembers your last area in that browser.

**How far it has been tried:** on a Mac with Chrome, a 108 MB area was saved to a real card, every tile matched the source, and the pager showed
it at zooms 10, 14 and 16. Saving in **several pieces** (the whole western United States, 7 pieces) has been run only into the browser's own test
storage, not a real card. **Windows, Edge and phones have not been tried.**

### By hand: typed commands, for anywhere in the world

You need the `pmtiles` program (one file, from [its releases page](https://github.com/protomaps/go-pmtiles/releases)) and Python 3.

Cut with zooms 0 to 14, as below: the lower zooms are what the pager draws zoomed out.

1. **Pick where to cut from.** All hold the same kind of public map, and you download only your area, not the whole file.

   | Source | Covers | Address to use |
   |---|---|---|
   | The project author's copy | **eastern United States** (37 states and DC) | `https://tiles.aivu.com/pager-maps/base/20261128/us-east_z14.pmtiles` |
   | The project author's copy | **western United States** (the 11 states from the Rockies west: WA OR CA NV ID MT WY UT CO AZ NM) | `https://tiles.aivu.com/pager-maps/base/20261128/us-west_z14.pmtiles` |
   | The project author's copy | **Alaska** (without the Aleutian islands west of longitude 180) | `https://tiles.aivu.com/pager-maps/base/20261128/alaska_z14.pmtiles` |
   | The project author's copy | **Hawaii** | `https://tiles.aivu.com/pager-maps/base/20261128/hawaii_z14.pmtiles` |
   | The project author's copy | **Europe** (longitude -25 to 40, latitude 34 to 72, which takes in some of North Africa and western Asia) | `https://tiles.aivu.com/pager-maps/base/20261128/europe_z14.pmtiles` |
   | Protomaps | **the whole world** | pick a build at [maps.protomaps.com/builds](https://maps.protomaps.com/builds) and copy its address; builds are made daily and old ones are removed |

   The author's copies are the Protomaps build of 2026-11-28, cut to those areas and to zoom 14, otherwise unchanged
   (credits: [eastern US and Europe](https://tiles.aivu.com/pager-maps/base/20261128/CREDITS.txt), [western US, Alaska, Hawaii](https://tiles.aivu.com/pager-maps/base/20261128/CREDITS-west.txt)). They are not updated on a schedule and may move. Use them to cut
   out your own area; please do not build a service that links to them.
2. **Find your area's edges** in degrees, in this order: **west, south, east, north** (longitude comes first; west and south of zero are
   negative). Any web map shows coordinates. An example for the middle of San Francisco: `-122.52,37.70,-122.35,37.84`.
3. **Check the size first.** `--dry-run` works it out without downloading the map:

       pmtiles extract ADDRESS area.pmtiles --bbox=WEST,SOUTH,EAST,NORTH --maxzoom=14 --dry-run

   Look for the archive size. A part of one city is a few MB (central Boston, about 3 by 3 km: 2 MB). **If it is far larger than you expect,
   stop and check the four numbers:** the whole planet is over 100 GB, the author's largest files 5 and 24 GB, and a missing or empty area can make the
   program fetch all of what it is cut from. A card cannot take a file of 4 GB or more (FAT32), and large files are slow:
   for more than about 500 MB see [Large areas](#large-areas-split-them-into-pieces).
4. **Download:** the same line without `--dry-run`. `--maxzoom=14` is all the pager uses; leaving it out makes a much bigger file.
5. **Copy it to the card** with the credits (change the path of the card; on Windows use `python` and a drive such as `E:\`):

       python3 tools/make_vector_card.py /Volumes/CARD --base area=area.pmtiles --credits docs/credits-basemap.txt

   `--credits` replaces `Vector/credits.txt`. If the card already has other maps, make one file that credits all of them.

An area outside what the source covers gives a file with nothing in it. Protomaps asks people not to build services that link straight to its downloads; copy what you need and keep your copy
([their notes](https://docs.protomaps.com/basemaps/downloads)). The map is an
[Open Database License](https://opendatacommons.org/licenses/odbl/) "produced work" and OpenStreetMap must be credited.

```
/LoRa_Tracker/Vector/
    base/anything.pmtiles      the public base map (above)
    roads/n36w122.pmtiles      roads, trails and points of interest
    trails/n36w122.pmtiles     more trails (for example from land agencies)
    land/anything.pmtiles      streams, water, contour lines
    terrain/anything.pmtiles   shaded relief pictures
    credits.txt                who to credit; shown at start-up and in Help
```

`tools/make_vector_card.py` copies files into this layout under these names and checks each copy.

## Large areas: split them into pieces

**[The map page](#the-easy-way-the-map-page) does this by itself**: the rest of this section is only needed when cutting by hand.

For a state or two, the steps above are enough. For something as large as the eastern United States or Europe, **cut it into pieces** with
`tools/shard_map.py`. A FAT32 card cannot hold a file of 4 GB or more, and large files are also **slow** on the pager. On one pager and one
card, with the same part of northern Europe:

| On the card | First view at zoom 14 (several places) |
|---|---|
| One file of 2.71 GB | 3.3 to 4.3 s |
| 8 pieces of at most 500 MB | 0.7 to 2.2 s |
| 27 pieces of at most 150 MB | 0.6 to 2.2 s |

Each place was timed once. With the one large file, one tile in one view was **left blank** every time, while the pieces drew it (the copy on
the card was identical to the original; the cause is not known). **So keep pieces to about 500 MB**, which got most of the gain with far fewer
files than 150 MB. The likely reason for the difference, not proven: this firmware's SD card code has no fast seeking, so reaching far into a
large file takes many reads.

1. **Download the whole source file once** to your computer's disk, for example the author's western United States (2.1 GB), eastern
   (5.5 GB) or Europe (24 GB) file from the table above. `curl -L -o europe_z14.pmtiles ADDRESS` does it. Allow room for twice its size.
   (The tool can also read from a web address, but that makes a great many requests: please do not do that with the author's copies.)
2. **See how many pieces it would be.** The area is given as in the steps above; for a whole file, use the bounds that `pmtiles show FILE`
   prints.

       python3 tools/shard_map.py europe_z14.pmtiles --bbox=-25,34,40,72 --max-mb 500 --out pieces --name europe --plan-only

3. **Cut them**: the same line without `--plan-only`. Each piece is measured, cut and checked with `pmtiles verify`; where a piece would be too
   large its area is halved, so dense places get smaller areas than empty ones. Existing files are never replaced. For several source files,
   run it once for each, into the same folder, with a different `--name`.
4. **Copy them all to the card** (a folder stands for every map file in it; each copy is compared with the original):

       python3 tools/make_vector_card.py /Volumes/CARD --base pieces --credits docs/credits-basemap.txt

The pager reads **at most 128 files** in `Vector/base/`, and picks the right one from where you are: there is nothing to choose or switch.
What the author made from their own copies, at about 500 MB:

| Source | Pieces | Size |
|---|---|---|
| Western United States | 7 | 2.1 GB |
| Eastern United States | 20 | 5.5 GB |
| Europe | 79 | 24.3 GB |
| Alaska, Hawaii (small enough as they are) | 1 + 1 | 0.4 GB |
| **All of it** | **108** | **about 32 GB** (use a 64 GB card or larger, formatted FAT32) |

The map page cuts a little differently: it planned 7 pieces for the western United States, 20 for the eastern and **92** for Europe. With Alaska
and Hawaii that would be 121 of the 128 files (they have not all been put on one card that way).

Cutting took about 15 minutes from a fast external disk; copying to a card in a USB reader took about 19 minutes, and checking the copies about
as long again.

**What it costs on the pager, with 108 files:** reading the list of files takes **about 3.6 s once at start-up**, while the map credits are up
(the screen may pause for that long), and used about 7 KB of memory. The list is kept while the screen is off. **After changing the card,
switch the pager off and on.** With the whole set, first views at zoom 14 took 0.8 to 3.3 s at places in the United States and Europe, and
wide views 1.3 s (zoom 6) and 3.4 s (zoom 8): single readings, taken in demo mode with the pager still. **A card with the full set has not been
tried on a drive**, and the splitting tool has not been tried on Windows.

## How the pager picks files

* **roads/ and trails/** are named by a 2 x 2 degree square, after its south and west edges: `n36w122` covers latitude 36 to 38 and
  longitude -122 to -120; `n50e006` covers 50 to 52 north, 6 to 8 east. The name is worked out from the position, so it must be exact.
* **base/** is used for any part of the view that has **no roads file** for its square: your own roads file always comes first. Terrain, if
  you have it, is drawn under either, and contour lines from a `land/` file are still drawn where there is no terrain.
* **base/, land/ and terrain/** may have any name ending in `.pmtiles`. The pager reads each file's coverage (the bounds in its header) and uses
  the files that cover the place, trying the next one when a file has no tile there.

## Format

**base/** files are in the [Protomaps basemap layout](https://docs.protomaps.com/basemaps/layers). Zoomed out (14 and below) the pager draws
fewer roads the further out you are (only motorways at 6 and 7), place names, and route number signs; the rules are in `src/vwide.h`. Close
in (15 to 17) it draws its roads and paths
(sidewalks, crossings, railways and platforms are left out; unnamed footways, driveways and car park lanes appear only at zoom 17), its water,
peaks and a few kinds of points. A name in a script the screen cannot show is replaced by the English one where the map has it, and otherwise
left out. Peak heights are in feet. Street names are shortened for English words only. Of each tile only the roads, water, places, points
and outline layers are kept in memory (land use and buildings, often most of a tile, are dropped). The close-in rules are in `src/vbase.h`;
`tools/vt_preview.cpp` shows on a computer what a file will look like, roughly.

The other files are [PMTiles](https://github.com/protomaps/PMTiles) version 3 with gzip-compressed directories. The roads, trails and land kinds hold
[Mapbox Vector Tiles](https://github.com/mapbox/vector-tile-spec), gzip-compressed. **They need zoom 14 tiles**: the pager draws zooms 15, 16 and
17 from them. Keep tiles small: they are unpacked into the pager's memory (the largest in the author's maps is about 120 KB unpacked), and
dense city views take the longest to draw.

| Folder | Layer | What is drawn, and the properties used |
|---|---|---|
| roads | `roads` | lines. `class` = `primary`, `secondary` or `local`; `rank` 3, 2 or 1; `name`; `surface` and `tracktype` (an unpaved road is drawn as a dirt road) |
| roads | `trails_osm` | trails (lines), `name` |
| roads | `poi` | points. `kind`, `name`; `mz` = first zoom it should show at; for `peak`: `xz`, `elev_m`, `prio` |
| trails | `trails` | trails (lines), `name` |
| land | `streams` | lines, `order` (stream order: small ones are left out) |
| land | `water` | outlines |
| land | `contours` | lines, `index` = 1 for the heavier ones; drawn only where there is no terrain |

**Points** get a lettered circle for these kinds: `campground`, `trailhead`, `viewpoint`, `spring`, `water`, `attraction`, `monument`, `museum`,
`exhibit`, `ranger`, `info`, `restroom`, `parking`, `beach`, `boat_launch`, `shelter`. A `peak` is a cross with its name or height. Other
kinds are not shown. Which zoom each shows at and which wins where they crowd are in `src/vrender.h`; as are the road and trail rules (paved
local roads without a name, mostly driveways, appear only at zoom 17).

**terrain/** holds ordinary pictures: 256 px JPEG tiles of **grey** shaded relief. Where there is none for the zoom being drawn, the pager
enlarges one from up to three zooms out (new; tried with the pager sitting still), so a file that goes to zoom 14 also serves 15 to 17. Where files
overlap, a tile of the right zoom wins over an enlarged one, and of two the file that goes closest. Shading from 1 m lidar (the author's) stays
sharp close in; from 10 m data a zoom 14 picture holds about all there is, looks good enlarged to 15, soft at 16 and blurred at 17. Pictures
at zooms 10 to 14 are drawn under the public map when it is used zoomed out.

## Making your own terrain

**No terrain files are offered for download,** and the web map maker's maps have none: the shaded hills in this project's pictures come from the
author's own files. You can make your own from public elevation data on a computer. It takes some comfort with the command line.

**You need**
* [GDAL](https://gdal.org/en/stable/download.html) and the [pmtiles program](https://github.com/protomaps/go-pmtiles/releases)
  (on a Mac: `brew install gdal pmtiles`), and Python 3.
* **Elevation data** for your area as GeoTIFF files. In the United States: the **USGS 3DEP 1/3 arc-second** (about 10 m) "DEM" tiles from the
  [National Map downloader](https://apps.nationalmap.gov/downloader/), free and in the public domain (each covers one degree, about 500 MB).
  Elsewhere use your national mapping agency's or another public elevation model, and read its terms.

**Make the file.** Give the area as west, south, east and north in degrees (this example is around Mount Diablo, California):

    python3 tools/make_terrain.py --area -121.98 37.84 -121.86 37.92 --out hills.pmtiles USGS_13_n38w122.tif

Give several elevation files if your area crosses from one into the next. The script turns the heights into grey shaded relief, in the tiles and
zooms the pager reads, and widens the area to whole map tiles. The example took under 20 seconds and made a 1.8 MB file for about 500 square
kilometres (roughly **4 MB per 1,000 square kilometres**).

**Put it on the card.** Write a short credit for your data in a text file (for the USGS: `Terrain: U.S. Geological Survey, 3D Elevation Program`)
and add it with the card tool:

    python3 tools/make_vector_card.py /Volumes/CARD --terrain hills=hills.pmtiles --credits my-credits.txt

`--credits` replaces the card's `Vector/credits.txt`: put the map's own credit (see [credits-basemap.txt](credits-basemap.txt)) in your file too.
Then restart the pager, zoom in on your area, and choose the terrain look in the menu (Settings, Map, Terrain).

**How far this has been tried:** the script has been run on USGS data and its file opened with the pager's own reading code on a computer. **A
file made this way has not yet been tried on a pager.** The author's terrain, made differently, has been used on one.

## Credits and licences

Map data usually has to be credited, and often has conditions on sharing. Put the wording your sources require in `credits.txt` in
`/LoRa_Tracker/Vector/`, and another in the raster region's folder if needed. The pager shows both at start-up, in a small window over the map
that scrolls through the text by itself: it does not close on its own before all of it has been in view (and there is a GPS position; after a
minute at the latest), and any key or the knob closes it. The credits are in Help too, page 4, which has room for 17 lines of 77 characters.
Keep them under about 60 lines of 60 characters. The screen's font is plain ASCII; `©` is shown as `(c)`. For example, OpenStreetMap asks for
"© OpenStreetMap contributors" and a note of its licence
(ODbL). **Showing a credit does not by itself give you the right to pass a file on:** check each source's terms first.
