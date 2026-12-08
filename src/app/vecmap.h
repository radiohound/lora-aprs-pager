// The close-up map: zooms 15 to 17 drawn from vector files, in the application's own screen buffer (zoom 14 and below stay raster tiles).
// Card layout, all of it optional (without a roads file for the place, the map stops at zoom 14 and nothing changes):
//   /LoRa_Tracker/Vector/roads/n36w122.pmtiles    roads, trails, points of interest; named by 2 x 2 degree square (vfiles.h)
//   /LoRa_Tracker/Vector/trails/n36w122.pmtiles   agency trails, the same names
//   /LoRa_Tracker/Vector/land/<any>.pmtiles       streams, water, contours; picked by what each file says it covers
//   /LoRa_Tracker/Vector/terrain/<any>.pmtiles    shaded relief (grey JPEG tiles, up to zoom 17, e.g. a park's 1 m lidar); picked the same way
//   /LoRa_Tracker/Vector/base/<any>.pmtiles       the public base map (Protomaps layout, vbase.h); used for a tile whose roads file is not there
// The files are PMTiles with Mapbox Vector Tiles inside (src/vtiles.h), drawn by src/vrender.h up to zoom 17 from their zoom 14 tiles.
// Only a few files are open at a time (the card library has a fixed number of file slots). Everything is closed before the card is
// powered down (vmClose) and opened again when next needed. Nothing is written to the card.
#pragma once
#if __has_include(<esp32s3/rom/miniz.h>)
#include <esp32s3/rom/miniz.h>      // ESP-IDF 4.4
#else
#include <miniz.h>                    // ESP-IDF 5: the ROM decompressor header moved to esp_rom/include
#endif
#include "../vrender.h"
#include "../vfiles.h"
#include "../vterrain.h"

static const char *const VM_DIR = "/LoRa_Tracker/Vector";
enum VmKind { VM_LAND, VM_ROADS, VM_TRAILS };
struct VmFile { String path; File f; vt::PmTiles map; uint32_t used = 0; };
static const size_t VM_BASE_MOST = 128;                              // base map files: large areas are split into many (tools/shard_map.py)
static const size_t VM_OPEN = 4;                                        // at most this many vector files open (SD.begin allows 8 files)
static std::vector<VmFile *> vmFiles;
struct VmLand { String path; vt::Bounds b; uint8_t maxZoom; };
static std::vector<VmLand> vmLands; static bool vmLandsRead = false;
static std::vector<VmLand> vmBases; static bool vmBasesRead = false;
static std::vector<String> vmAbsent;                                    // files already found not to be there
struct VmTile { String path; int z, x, y; std::vector<uint8_t> data; uint32_t used; };
static std::vector<VmTile *> vmTiles;
static const size_t VM_TILES = 20, VM_TILE_BYTES = 1500 * 1024;         // unpacked vector tiles kept in memory
static uint32_t vmTick = 0, vmFails = 0, vmDrawMs = 0, vmDraws = 0, vmWorstMs = 0;
// Terrain pictures, decoded (128 KB each, in PSRAM). They and the raster tiles are not kept at the same time: each side frees the other's.
static std::vector<VmLand> vmTerrains; static bool vmTerrainsRead = false;
struct VmPic { int z, x, y; bool light; lgfx::LGFX_Sprite *s; uint32_t used; };
static std::vector<VmPic> vmPics; static const size_t VM_PICS = 22;                    // the turning picture can touch 16 tiles, plus the coarser ones being enlarged
static std::vector<uint64_t> vmNoPic;                                                  // places known to have no terrain
static uint32_t vmPicFails = 0, vmReliefMs = 0;
static void vmPicsClear() { for (auto &p : vmPics) { p.s->deleteSprite(); delete p.s; } vmPics.clear(); }

// Where the time of a draw goes, in microseconds (added up during the draw; the longest draw's figures are kept too).
struct VmTimes { uint32_t total, open, read, unpack, jpeg, relief, lines, names; uint16_t reads, pics, files; uint32_t kb; };
static VmTimes vmT = {}, vmWorstT = {};
static bool vmRead(void *f, uint64_t at, uint32_t n, uint8_t *to) {
  uint32_t u0 = micros();
  File &F = *(File *)f; bool ok = F.seek((uint32_t)at) && F.read(to, n) == n;
  vmT.read += micros() - u0; vmT.reads++; vmT.kb += n;
  if (!ok) vmFails++;
  return ok;
}
static bool vmGunzip(const uint8_t *in, size_t n, std::vector<uint8_t> &out) {
  static tinfl_decompressor *inf = nullptr;
  if (!inf) inf = (tinfl_decompressor *)ps_malloc(sizeof(tinfl_decompressor));   // about 11 KB: too big for the stack
  size_t s = vt::gzipStart(in, n); uint32_t size = vt::gzipSize(in, n);
  if (!inf || !s || !size || size > 2000000) return false;
  uint32_t u0 = micros();
  out.resize(size);
  tinfl_init(inf); size_t inLen = n - s - 8, outLen = size;
  tinfl_status st = tinfl_decompress(inf, in + s, &inLen, out.data(), out.data(), &outLen, TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
  vmT.unpack += micros() - u0;
  bool ok = st == TINFL_STATUS_DONE && outLen == size; if (!ok) vmFails++;
  return ok;
}
static void vmReadCoverage(const char *folder, std::vector<VmLand> &list, bool &done, size_t most);
// Read which files the public base map is in, ahead of the first map that wants it (3.6 s with 108 files).
static void vmListFiles() { vmReadCoverage("base", vmBases, vmBasesRead, VM_BASE_MOST); }
// Close every file and forget the tiles: before the card's power goes off. The lists of which files cover what are kept across that (reading
// them again took 2.6 s with the 108 files of a split map): a card is looked for at start-up only, so after changing it the pager is
// restarted. forgetLists: read them afresh too (a test command).
static void vmClose(bool forgetLists = false) {
  for (auto *f : vmFiles) { f->f.close(); delete f; }
  vmFiles.clear();
  for (auto *t : vmTiles) delete t;
  vmTiles.clear();
  vmAbsent.clear();
  vmPicsClear(); vmNoPic.clear();
  if (forgetLists) { vmLands.clear(); vmLandsRead = false; vmBases.clear(); vmBasesRead = false; vmTerrains.clear(); vmTerrainsRead = false; }
}
// The file, opened if need be (the one used longest ago is closed to make room). nullptr = not on the card, or not a map file.
static VmFile *vmOpen(const String &path) {
  if (sdUnpowered) return nullptr;                                      // not "missing": nothing is remembered while the card is off
  for (auto *f : vmFiles) if (f->path == path) { f->used = ++vmTick; return f; }
  for (const String &a : vmAbsent) if (a == path) return nullptr;
  VmFile *f = new VmFile(); f->path = path; uint32_t u0 = micros(), r0 = vmT.read, z0 = vmT.unpack; f->f = SD.open(path);
  vmT.files++;
  if (!f->f || f->f.isDirectory() || !f->map.open(vmRead, &f->f, vmGunzip)) { if (f->f) f->f.close(); delete f; if (vmAbsent.size() < 24) vmAbsent.push_back(path); return nullptr; }
  if (vmFiles.size() >= VM_OPEN) {
    size_t lru = 0; for (size_t i = 1; i < vmFiles.size(); i++) if (vmFiles[i]->used < vmFiles[lru]->used) lru = i;
    vmFiles[lru]->f.close(); delete vmFiles[lru]; vmFiles.erase(vmFiles.begin() + lru);
  }
  vmT.open += micros() - u0 - (vmT.read - r0) - (vmT.unpack - z0);             // opening, apart from the reading and unpacking counted above
  f->used = ++vmTick; vmFiles.push_back(f);
  return f;
}
static String vmCellPath(const char *folder, double lat, double lon) { char c[10]; vt::gridCell(lat, lon, c, sizeof c); return String(VM_DIR) + "/" + folder + "/" + c + ".pmtiles"; }
static const std::vector<uint8_t> *vmBaseTile(int z, int x, int y);
// Is there a close-up map for this place? A roads file for its square, or a base map file that has the tile here. (A file cut to the outline of
// a country or state also "covers", by its bounds, places it has nothing for.)
static bool vmCovers(double lat, double lon) {
  if (vmOpen(vmCellPath("roads", lat, lon))) return true;
  if (sdUnpowered) return false;
  double x, y; vt::worldPx(lat, lon, 14, x, y);
  return vmBaseTile(14, (int)(x / 256), (int)(y / 256)) != nullptr;            // read once, then from memory
}
// Zoomed out (14 and below): from which zoom's tiles can the base map draw this place? The view's own zoom, else the nearest wider one with a
// tile here (up to four levels), whose lines are then drawn larger; they show no more than that zoom holds. -1: none.
// (A downloaded area has wider tiles reaching further than its close ones, so this happens at the edge of every download.)
static const int VM_MOST_ENLARGED = 4;
static int vmWideDataZoom(int z, double lat, double lon) {
  if (sdUnpowered) return -1;
  for (int dz = z; dz >= 0 && dz >= z - VM_MOST_ENLARGED; dz--) {
    double x, y; vt::worldPx(lat, lon, dz, x, y);
    if (vmBaseTile(dz, (int)(x / 256), (int)(y / 256))) return dz;
  }
  return -1;
}
// Is this tile to come from the base map? Only where there is no roads file for it.
static void vmReadCoverage(const char *folder, std::vector<VmLand> &list, bool &done, size_t most);
static bool vmUsesBase(int z, int x, int y) {
  double lat, lon; vt::tileCentre(z, x, y, lat, lon);
  if (vmOpen(vmCellPath("roads", lat, lon))) return false;
  vmReadCoverage("base", vmBases, vmBasesRead, VM_BASE_MOST);
  for (const VmLand &b : vmBases) if (b.b.overlapsTile(z, x, y)) return true;
  return false;
}
// What each land or terrain file covers (read once: a few bytes from each).
static void vmReadCoverage(const char *folder, std::vector<VmLand> &list, bool &done, size_t most) {
  if (done || sdUnpowered) return;                       // with the card off nothing could be read: an empty list must not be remembered
  done = true;
  File d = SD.open(String(VM_DIR) + "/" + folder); if (!d) return;
  while (list.size() < most) {
    File e = d.openNextFile(); if (!e) break;
    String name = e.name(); uint8_t h[127];
    if (!e.isDirectory() && !name.startsWith(".") && name.endsWith(".pmtiles") && e.read(h, 127) == 127 && memcmp(h, "PMTiles", 7) == 0)
      list.push_back({String(VM_DIR) + "/" + folder + "/" + name, vt::headerBounds(h), h[101]});
    e.close(); esp_task_wdt_reset();
  }
  d.close();
}
// One unpacked tile of one file, from memory or the card. nullptr = the file has none.
static const std::vector<uint8_t> *vmTileFrom(const String &path, int z, int x, int y) {
  for (auto *t : vmTiles) if (t->z == z && t->x == x && t->y == y && t->path == path) { t->used = ++vmTick; return t->data.empty() ? nullptr : &t->data; }
  VmFile *f = vmOpen(path); if (!f) return nullptr;
  VmTile *t = new VmTile(); t->path = path; t->z = z; t->x = x; t->y = y; t->used = ++vmTick;
  if (!f->map.tile(z, x, y, t->data)) t->data.clear();
  else if (path.indexOf("/base/") >= 0) vt::keepBaseLayers(t->data);        // only what is drawn is kept in memory
  vmTiles.push_back(t);
  size_t bytes = 0; for (auto *k : vmTiles) bytes += k->data.size();
  while (vmTiles.size() > VM_TILES || (bytes > VM_TILE_BYTES && vmTiles.size() > 1)) {     // never the one just read: it is the newest
    size_t lru = 0; for (size_t i = 1; i < vmTiles.size(); i++) if (vmTiles[i]->used < vmTiles[lru]->used) lru = i;
    bytes -= vmTiles[lru]->data.size(); delete vmTiles[lru]; vmTiles.erase(vmTiles.begin() + lru);
  }
  return t->data.empty() ? nullptr : &t->data;
}
// The tile of one kind for a place on the grid of tiles. The pointer is good until the next call.
static const std::vector<uint8_t> *vmTile(VmKind kind, int z, int x, int y) {
  double lat, lon; vt::tileCentre(z, x, y, lat, lon);
  if (kind != VM_LAND) return vmTileFrom(vmCellPath(kind == VM_ROADS ? "roads" : "trails", lat, lon), z, x, y);
  vmReadCoverage("land", vmLands, vmLandsRead, 16);
  for (const VmLand &l : vmLands) if (l.b.contains(lat, lon)) if (const std::vector<uint8_t> *d = vmTileFrom(l.path, z, x, y)) return d;   // at a state line two may claim it
  return nullptr;
}

// The base map's tile. Where pieces overlap, the first file that has the tile gives it. The pointer is good until the next call.
static const std::vector<uint8_t> *vmBaseTile(int z, int x, int y) {
  vmReadCoverage("base", vmBases, vmBasesRead, VM_BASE_MOST);
  for (const VmLand &b : vmBases) if (b.b.overlapsTile(z, x, y)) if (const std::vector<uint8_t> *d = vmTileFrom(b.path, z, x, y)) return d;
  return nullptr;
}

// ---- terrain ----
// "Light": the shades pulled towards white (255 - (255 - v) * 0.6), so that lines and names stand out. Done once, when a tile is decoded.
static void vmLighten(lgfx::LGFX_Sprite *s) {
  static uint16_t lut[64]; static bool made = false;
  if (!made) { made = true; for (int g = 0; g < 64; g++) { int v = g * 255 / 63; v = 255 - (255 - v) * 6 / 10; uint16_t c = (uint16_t)(((v >> 3) << 11) | ((v >> 2) << 5) | (v >> 3)); lut[g] = (uint16_t)((c << 8) | (c >> 8)); } }
  uint16_t *px = (uint16_t *)s->getBuffer();                                  // pixels are stored byte-swapped
  for (int i = 0; i < 256 * 256; i++) { uint16_t c = (uint16_t)((px[i] << 8) | (px[i] >> 8)); px[i] = lut[(c >> 5) & 63]; }
}
// Room for one more terrain picture: the one used longest ago goes.
static void vmPicRoom() {
  if (vmPics.size() < VM_PICS) return;
  size_t lru = 0; for (size_t i = 1; i < vmPics.size(); i++) if (vmPics[i].used < vmPics[lru].used) lru = i;
  vmPics[lru].s->deleteSprite(); delete vmPics[lru].s; vmPics.erase(vmPics.begin() + lru);
}
// One decoded terrain tile of exactly this zoom (or one already made for it), from memory or the card. nullptr = no file has it. Where files
// overlap, the one that goes closest (the most detailed) is asked first.
static lgfx::LGFX_Sprite *vmExactPicture(int z, int x, int y, bool light) {
  for (auto &p : vmPics) if (p.z == z && p.x == x && p.y == y && p.light == light) { p.used = ++vmTick; return p.s; }
  uint64_t key = ((uint64_t)z << 48) | ((uint64_t)(uint32_t)x << 24) | (uint32_t)y;
  for (uint64_t k : vmNoPic) if (k == key) return nullptr;
  if (sdUnpowered) return nullptr;
  if (!vmTerrainsRead) {
    vmReadCoverage("terrain", vmTerrains, vmTerrainsRead, 64);
    std::stable_sort(vmTerrains.begin(), vmTerrains.end(), [](const VmLand &a, const VmLand &b) { return a.maxZoom > b.maxZoom; });
  }
  static std::vector<uint8_t> jpg;
  for (const VmLand &t : vmTerrains) {
    if (!t.b.overlapsTile(z, x, y)) continue;                                    // parks' boxes overlap: the first that has the tile wins
    VmFile *f = vmOpen(t.path);
    if (!f || !f->map.tile(z, x, y, jpg) || jpg.empty()) continue;
    vmPicRoom();
    lgfx::LGFX_Sprite *s = new lgfx::LGFX_Sprite(&tft); s->setPsram(true); s->setColorDepth(16);
    uint32_t u0 = micros(); vmT.pics++;
    if (!s->createSprite(256, 256) || !s->drawJpg(jpg.data(), jpg.size(), 0, 0)) { s->deleteSprite(); delete s; vmPicFails++; return nullptr; }
    if (light) vmLighten(s);
    vmT.jpeg += micros() - u0;
    vmPics.push_back({z, x, y, light, s, ++vmTick});
    return s;
  }
  if (vmNoPic.size() >= 128) vmNoPic.erase(vmNoPic.begin());
  vmNoPic.push_back(key);
  return nullptr;
}
// The terrain for one tile: its own picture, else the piece of a coarser one (up to three zooms out) enlarged. nullptr = no terrain there.
static lgfx::LGFX_Sprite *vmPicture(int z, int x, int y, bool light) {
  if (lgfx::LGFX_Sprite *s = vmExactPicture(z, x, y, light)) return s;
  for (int up = 1; up <= vt::TERRAIN_MOST_UP && z - up >= 0; up++) {
    lgfx::LGFX_Sprite *from = vmExactPicture(z - up, x >> up, y >> up, light);          // already lightened, if asked for
    if (!from) continue;
    lgfx::LGFX_Sprite *s = new lgfx::LGFX_Sprite(&tft); s->setPsram(true); s->setColorDepth(16);
    if (!s->createSprite(256, 256)) { delete s; vmPicFails++; return nullptr; }
    uint32_t u0 = micros();
    vt::enlargeTerrain((const uint16_t *)from->getBuffer(), up, (uint32_t)x, (uint32_t)y, (uint16_t *)s->getBuffer());
    vmT.jpeg += micros() - u0;                                          // before making room: that may drop the picture it came from
    vmPicRoom();
    vmPics.push_back({z, x, y, light, s, ++vmTick});
    return s;
  }
  return nullptr;
}
// The terrain under a view: tiles put together north-up in the app's turning picture (rotMap), then turned onto D as one. Where there is no
// terrain the plain background shows. Returns false, drawing nothing, when no tile in sight has any.
static bool vmRelief(lgfx::LovyanGFX &D, const vt::View &v, bool light) {
  if (!rotMapReady()) return false;
  uint32_t t0 = millis();
  double cx, cy; vt::worldPx(v.lat, v.lon, v.zoom, cx, cy);
  double ox = cx - ROT_SZ / 2.0, oy = cy - ROT_SZ / 2.0;
  int side = (int)ceil(sqrt((double)v.w * v.w + (double)v.h * v.h)) + 2; if (side > ROT_SZ) side = ROT_SZ;
  int a0 = (ROT_SZ - side) / 2, a1 = a0 + side;
  int tx0 = (int)floor((ox + a0) / 256.0), tx1 = (int)floor((ox + a1 - 1) / 256.0), ty0 = (int)floor((oy + a0) / 256.0), ty1 = (int)floor((oy + a1 - 1) / 256.0);
  uint16_t plain = rotMap.color565(233, 232, 224);
  rotMap.fillSprite(plain);
  int have = 0;
  for (int ty = ty0; ty <= ty1; ty++) for (int tx = tx0; tx <= tx1; tx++) {
    if (lgfx::LGFX_Sprite *s = vmPicture(v.zoom, tx, ty, light)) { s->pushSprite(&rotMap, (int)floor(tx * 256.0 - ox), (int)floor(ty * 256.0 - oy)); have++; }
    esp_task_wdt_reset();
  }
  if (!have) return false;
  uint32_t u1 = micros();
  rotMap.setPivot(ROT_SZ / 2.0f, ROT_SZ / 2.0f);
  rotMap.pushRotateZoom(&D, v.x0 + v.w / 2.0f, v.y0 + v.h / 2.0f, (float)-v.headingDeg, 1.0f, 1.0f);
  vmT.relief += micros() - u1;                                              // turning the assembled picture
  vmReliefMs = millis() - t0;
  return true;
}

// ---- drawing ----
struct VmPainter {
  lgfx::LovyanGFX &D; uint32_t lastRgb = 0xFFFFFFFF; uint16_t c = 0;
  int trailWidth = 1;                                                  // 2 over terrain: a thin dashed line gets lost on shaded ground
  VmPainter(lgfx::LovyanGFX &d) : D(d) {}
  void span(int xa, int xb, int y, uint32_t rgb) {                       // a level run of a filled area
    if (rgb != lastRgb) { lastRgb = rgb; c = D.color565(rgb >> 16, (rgb >> 8) & 255, rgb & 255); }
    D.drawFastHLine(xa, y, xb - xa + 1, c);
  }
  void segment(float x0, float y0, float x1, float y1, const vt::Style &st) {
    if (st.rgb != lastRgb) { lastRgb = st.rgb; c = D.color565(st.rgb >> 16, (st.rgb >> 8) & 255, st.rgb & 255); }
    if (st.dash) {                                                       // dashes along this piece
      float dx = x1 - x0, dy = y1 - y0, len = sqrtf(dx * dx + dy * dy);
      bool steep = fabsf(dy) > fabsf(dx);
      for (float d = 0; d < len; d += st.dash * 2) { float a = d / len, b = std::min(len, d + st.dash) / len; int ax = (int)(x0 + dx * a), ay = (int)(y0 + dy * a), bx = (int)(x0 + dx * b), by = (int)(y0 + dy * b);
        D.drawLine(ax, ay, bx, by, c); if (trailWidth > 1) D.drawLine(ax + (steep ? 1 : 0), ay + (steep ? 0 : 1), bx + (steep ? 1 : 0), by + (steep ? 0 : 1), c); }
      return;
    }
    if (st.width <= 1) { D.drawLine((int)x0, (int)y0, (int)x1, (int)y1, c); return; }
    float dx = x1 - x0, dy = y1 - y0, len = sqrtf(dx * dx + dy * dy); if (len < 0.5f) return;
    float hx = -dy / len * st.width / 2.0f, hy = dx / len * st.width / 2.0f;
    int ax = (int)lroundf(x0 + hx), ay = (int)lroundf(y0 + hy), bx = (int)lroundf(x0 - hx), by = (int)lroundf(y0 - hy), cx = (int)lroundf(x1 + hx), cy = (int)lroundf(y1 + hy), ex = (int)lroundf(x1 - hx), ey = (int)lroundf(y1 - hy);
    D.fillTriangle(ax, ay, bx, by, cx, cy, c); D.fillTriangle(bx, by, cx, cy, ex, ey, c);
    if (st.width >= 4) D.fillCircle((int)lroundf(x1), (int)lroundf(y1), (st.width - 1) / 2, c);        // round joints on wide lines
  }
};
static void vmHalo(lgfx::LovyanGFX &D, int x, int y, const char *text, uint16_t ink) {     // dark text with a light edge
  uint16_t edge = D.color565(250, 249, 244);
  D.setTextColor(edge); for (int k = 0; k < 4; k++) { D.setCursor(x + (k == 0) - (k == 1), y + (k == 2) - (k == 3)); D.print(text); }
  D.setTextColor(ink); D.setCursor(x, y); D.print(text);
}
// A street or trail name along its line: written level into a small picture, then turned onto the map with smoothed edges (turned without
// smoothing, the small letters break into steps). A street name lies on a strip of the road's own colour, which covers the road's dark
// edges behind the letters; a trail name lies on a tan plate.
static void vmAlong(lgfx::LovyanGFX &D, int cx, int cy, const char *text, float angle, uint16_t ink, bool plate, uint32_t road) {   // road: the road's fill colour (not used with a plate)
  static lgfx::LGFX_Sprite strip(&tft); static bool made = false, ok = false;
  const int SW = 6 * 28 + 4, SH = 12;
  if (!made) { made = true; strip.setColorDepth(16); ok = strip.createSprite(SW, SH) != nullptr; }
  if (!ok) return;
  const uint16_t CLEAR = 0xF81F;                                             // a colour the map does not use: left out when the strip is turned
  int tw = 6 * (int)strlen(text), x = (SW - tw) / 2;
  strip.fillSprite(CLEAR); strip.setTextSize(1);
  if (plate) { strip.fillRect(x - 2, 0, tw + 3, SH, strip.color565(236, 214, 170)); strip.drawRect(x - 2, 0, tw + 3, SH, strip.color565(150, 120, 80)); }
  else strip.fillRect(x - 3, 1, tw + 5, 10, strip.color565(road >> 16, (road >> 8) & 255, road & 255));
  strip.setTextColor(ink); strip.setCursor(x, 2); strip.print(text);
  strip.setPivot(SW / 2.0f, SH / 2.0f);
  strip.pushRotateZoomWithAA(&D, (float)cx, (float)cy, angle, 1.0f, 1.0f, CLEAR);
}
// Draw the map into the area x0 .. x0+w-1, 0 .. h-1 of D: `lat`, `lon` in its middle, `headingDeg` at the top. `keepClear` (in the area's
// own coordinates): places where the application draws its things, which names and symbols leave free.
static void vmDraw(lgfx::LovyanGFX &D, int x0, int w, int h, double lat, double lon, int zoom, double headingDeg, const std::vector<vt::Box> &keepClear, int terrain, bool trailEdge) {
  uint32_t t0 = millis(); vmT = {};
  vt::View v{lat, lon, zoom, headingDeg, x0, 0, w, h};
  if (zoom <= vt::WIDE_MOST) v.from = vmWideDataZoom(zoom, lat, lon);       // normally the view's own zoom
  static std::vector<vt::Candidate> cand; cand.clear();
  D.setClipRect(x0, 0, w, h);
  v.trailCasing = trailEdge;
  D.fillRect(x0, 0, w, h, D.color565(233, 232, 224));
  bool relief = terrain != 2 && vmRelief(D, v, terrain == 1);              // off: no terrain file is read at all
  int tx0, ty0, tx1, ty1; vt::tileRange(v, tx0, ty0, tx1, ty1); int dz = v.dataZoom();
  VmPainter paint(D); vt::DrawCount count;
  paint.trailWidth = relief ? 2 : 1;
  vt::View bv = v; bv.base = true;                                          // for tiles from the base map
  bool wide = zoom <= vt::WIDE_MOST;                                        // zoomed out: only the base map, whatever else the card has
  bool anyBase = false;
  for (int ty = ty0; ty <= ty1; ty++) for (int tx = tx0; tx <= tx1; tx++) if (wide || vmUsesBase(dz, tx, ty)) {      // its water areas first, under everything
    if (const std::vector<uint8_t> *d = vmBaseTile(dz, tx, ty)) { vt::drawBaseAreas(bv, d->data(), d->size(), tx, ty, paint, count); anyBase = true; }
    esp_task_wdt_reset();
  }
  for (int pass = 0; pass < vt::PASS_COUNT; pass++) {
    bool trail = pass == vt::PASS_TRAIL_CASING || pass == vt::PASS_TRAIL;
    if (pass == vt::PASS_CONTOUR && (relief || terrain == 2)) continue;    // shaded terrain shows the ground better than contour lines; off: neither
    for (int ty = ty0; ty <= ty1; ty++) for (int tx = tx0; tx <= tx1; tx++) {
      bool base = wide || vmUsesBase(dz, tx, ty);                          // then: contours still from a land file; everything else from the base map
      if (wide && pass == vt::PASS_CONTOUR) {}
      else if (base && pass != vt::PASS_CONTOUR) { if (const std::vector<uint8_t> *d = vmBaseTile(dz, tx, ty)) vt::drawPass(bv, pass, d->data(), d->size(), tx, ty, paint, count, &cand); }
      else if (const std::vector<uint8_t> *d = vmTile(vt::passUsesRoadFile(pass) ? VM_ROADS : VM_LAND, dz, tx, ty)) vt::drawPass(v, pass, d->data(), d->size(), tx, ty, paint, count, &cand);
      if (trail && !wide) if (const std::vector<uint8_t> *d = vmTile(VM_TRAILS, dz, tx, ty)) vt::drawPass(v, pass, d->data(), d->size(), tx, ty, paint, count, &cand, "trails");
      esp_task_wdt_reset();
    }
  }
  for (int ty = ty0; ty <= ty1; ty++) for (int tx = tx0; tx <= tx1; tx++) {
    if (wide || vmUsesBase(dz, tx, ty)) { if (const std::vector<uint8_t> *d = vmBaseTile(dz, tx, ty)) vt::collectPoints(bv, d->data(), d->size(), tx, ty, cand); }
    else if (const std::vector<uint8_t> *d = vmTile(VM_ROADS, dz, tx, ty)) vt::collectPoints(v, d->data(), d->size(), tx, ty, cand);
  }
  if (anyBase) vt::dropTrailTwins(cand);
  static std::vector<vt::Placed> marks, texts;
  uint32_t nameAt = micros();
  static std::vector<vt::Place> places, shownPlaces; static std::vector<vt::Shield> signs, shownSigns;
  places.clear(); signs.clear(); shownPlaces.clear(); shownSigns.clear();
  std::vector<vt::Box> keep = keepClear;
  if (wide) {                                                                // place names and route signs take their room first
    for (int ty = ty0; ty <= ty1; ty++) for (int tx = tx0; tx <= tx1; tx++) { if (const std::vector<uint8_t> *d = vmBaseTile(dz, tx, ty)) vt::collectWide(bv, d->data(), d->size(), tx, ty, places, signs); esp_task_wdt_reset(); }
    vt::placeWide(places, signs, zoom, w, h, keep, shownPlaces, shownSigns);
  }
  vt::placeLabels(cand, w, h, keep, marks, texts);
  if (anyBase) vt::dropBarePeaks(marks, texts);
  D.setTextSize(1);
  for (auto &m : marks) {
    int X = x0 + m.x, Y = m.y;
    if (m.c->kind == vt::LB_PEAK) { D.drawLine(X - 3, Y - 3, X + 3, Y + 3, TFT_BLACK); D.drawLine(X - 3, Y + 3, X + 3, Y - 3, TFT_BLACK); continue; }
    int nb; const vt::Badge &b = vt::badges(nb)[m.c->badge];                    // a lettered circle, as on the raster tiles
    uint16_t fill = D.color565(b.rgb >> 16, (b.rgb >> 8) & 255, b.rgb & 255);
    bool two = strlen(b.letters) > 1;
    if (two) { D.fillRoundRect(X - 9, Y - 7, 19, 15, 7, TFT_WHITE); D.fillRoundRect(X - 8, Y - 6, 17, 13, 6, fill); }
    else { D.fillCircle(X, Y, 7, TFT_WHITE); D.fillCircle(X, Y, 6, fill); }
    D.setTextColor(TFT_WHITE);
    if (two) { D.setCursor(X - 6, Y - 3); D.print(b.letters[0]); D.setCursor(X + 2, Y - 3); D.print(b.letters[1]); }
    else { D.setCursor(X - 2, Y - 3); D.print(b.letters); }
  }
  for (auto &t : texts) {
    if (t.c->text[0] == ' ') continue;
    bool line = t.c->kind == vt::LB_ROAD || t.c->kind == vt::LB_TRAIL;
    uint16_t ink = t.c->kind == vt::LB_TRAIL ? D.color565(130, 10, 10) : t.c->kind == vt::LB_POINT ? D.color565(20, 60, 140) : D.color565(20, 20, 20);
    uint32_t road = t.c->kind != vt::LB_ROAD ? 0 : t.c->prio >= 56 ? 0xFFC85A : t.c->prio >= 52 ? 0xFFE182 : 0xFFFFFF;   // the priority says the road's rank (vrender.h)
    if (line) vmAlong(D, x0 + t.x, t.y, t.c->text, t.angle, ink, t.c->kind == vt::LB_TRAIL, road); else vmHalo(D, x0 + t.x, t.y, t.c->text, ink);
  }
  D.setTextSize(1);
  for (auto &p : shownPlaces) vmHalo(D, x0 + (int)p.x - 3 * (int)strlen(p.text), (int)p.y - 4, p.text, p.big ? D.color565(30, 30, 30) : D.color565(75, 75, 75));
  for (auto &q : shownSigns) {                                               // route number signs
    int half = vt::shieldHalfWidth(q.text), X = x0 + (int)q.x, Y = (int)q.y;
    D.fillRoundRect(X - half, Y - 7, 2 * half + 1, 15, 4, q.style ? D.color565(30, 70, 160) : TFT_WHITE);
    D.drawRoundRect(X - half, Y - 7, 2 * half + 1, 15, 4, q.style ? TFT_WHITE : D.color565(40, 40, 40));
    D.setTextColor(q.style ? TFT_WHITE : TFT_BLACK); D.setCursor(X - 3 * (int)strlen(q.text) + 1, Y - 3); D.print(q.text);
  }
  vmT.names = micros() - nameAt;
  D.clearClipRect();
  D.setTextColor(TFT_WHITE, TFT_BLACK);
  vmDrawMs = millis() - t0; vmDraws++;
  vmT.total = vmDrawMs * 1000;
  { uint32_t other = vmT.open + vmT.read + vmT.unpack + vmT.jpeg + vmT.relief + vmT.names; vmT.lines = vmT.total > other ? vmT.total - other : 0; }   // the rest: mostly drawing lines
  if (vmDrawMs > vmWorstMs) { vmWorstMs = vmDrawMs; vmWorstT = vmT; }
}
