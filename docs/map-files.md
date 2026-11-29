# Map files on the SD card

The pager draws two kinds of map from a FAT32 card, which it only reads.

* **Raster tiles**, up to zoom 14: `/LoRa_Tracker/Maps/<REGION>/<z>/<x>/<y>.png|jpg`, 256 px, in the standard web-map numbering. Zoom
  levels 6, 7, 8, 10, 12 and 14. This is the T-Deck LoRa APRS firmware's layout, so one card serves both. **Required** (the first region
  folder found is used).
* **Close-up maps**, zooms 15 to 17, in `/LoRa_Tracker/Vector/`. **All optional.** Where there is no roads file, the zoom stops at 14.

There are **no ready-made close-up map downloads yet**. The author's files come from their own map-making pipeline, which is not published.
What follows is what a file needs, so that you can make your own.

```
/LoRa_Tracker/Vector/
    roads/n36w122.pmtiles      roads, trails and points of interest
    trails/n36w122.pmtiles     more trails (for example from land agencies)
    land/anything.pmtiles      streams, water, contour lines
    terrain/anything.pmtiles   shaded relief pictures
    credits.txt                who to credit; shown at start-up and in Help
```

`tools/make_vector_card.py` copies files into this layout under these names and checks each copy.

## How the pager picks files

* **roads/ and trails/** are named by a 2 x 2 degree square, after its south and west edges: `n36w122` covers latitude 36 to 38 and
  longitude -122 to -120; `n50e006` covers 50 to 52 north, 6 to 8 east. The name is worked out from the position, so it must be exact.
* **land/ and terrain/** may have any name ending in `.pmtiles`. The pager reads each file's coverage (the bounds in its header) and uses
  the files that cover the place, trying the next one when a file has no tile there.

## Format

All files are [PMTiles](https://github.com/protomaps/PMTiles) version 3 with gzip-compressed directories. The first three kinds hold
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

**terrain/** holds ordinary pictures: 256 px JPEG tiles (grey shaded relief works well) **at zooms 15, 16 and 17**; the pager does not enlarge
lower zooms. The author's are shaded relief from 1 m lidar, which stays sharp at these zooms; coarser elevation data looks blurred.

## Credits and licences

Map data usually has to be credited, and often has conditions on sharing. Put the wording your sources require in `credits.txt` in
`/LoRa_Tracker/Vector/`, and another in the raster region's folder if needed. The pager shows both at start-up, in a small window over the map
that scrolls through the text by itself: it does not close on its own before all of it has been in view (and there is a GPS position; after a
minute at the latest), and any key or the knob closes it. The credits are in Help too, page 4, which has room for 17 lines of 77 characters.
Keep them under about 60 lines of 60 characters. The screen's font is plain ASCII; `©` is shown as `(c)`. For example, OpenStreetMap asks for
"© OpenStreetMap contributors" and a note of its licence
(ODbL). **Showing a credit does not by itself give you the right to pass a file on:** check each source's terms first.
