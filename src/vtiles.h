// Reading vector map tiles: PMTiles version 3 (one file holding many tiles) with Mapbox Vector Tiles inside, as terrain-pipeline writes them.
// Plain C++: the file is read through a function you give, and gzip is undone by another (zlib on the Mac, the ROM's inflater on the pager).
// Tested in test/host/test_vtiles.cpp; tools/check_vtiles.py compares it with the Python readers on real files.
#pragma once
#include <stdint.h>
#include <string.h>
#include <vector>

namespace vt {

typedef bool (*ReadFn)(void *file, uint64_t offset, uint32_t length, uint8_t *into);
// Undo gzip: `in` is a whole gzip stream; `out` is resized to the result. Returns false if it is damaged.
typedef bool (*GunzipFn)(const uint8_t *in, size_t n, std::vector<uint8_t> &out);

// The size a gzip stream says it unpacks to (its last four bytes), and where its compressed data starts (0 = not gzip).
inline uint32_t gzipSize(const uint8_t *p, size_t n) { return n < 18 ? 0 : (uint32_t)p[n - 4] | ((uint32_t)p[n - 3] << 8) | ((uint32_t)p[n - 2] << 16) | ((uint32_t)p[n - 1] << 24); }
inline size_t gzipStart(const uint8_t *p, size_t n) {
  if (n < 18 || p[0] != 0x1f || p[1] != 0x8b || p[2] != 8) return 0;
  uint8_t flg = p[3]; size_t i = 10;
  if (flg & 4) { if (i + 2 > n) return 0; i += 2 + (p[i] | (p[i + 1] << 8)); }
  if (flg & 8) { while (i < n && p[i]) i++; i++; }
  if (flg & 16) { while (i < n && p[i]) i++; i++; }
  if (flg & 2) i += 2;
  return i < n - 8 ? i : 0;
}

inline uint64_t varint(const uint8_t *&p, const uint8_t *end) {
  uint64_t v = 0; int shift = 0;
  while (p < end && shift < 64) { uint8_t b = *p++; v |= (uint64_t)(b & 0x7f) << shift; if (!(b & 0x80)) break; shift += 7; }
  return v;
}

// A tile's number in a PMTiles file: all tiles of lower zooms first, then along a Hilbert curve.
inline uint64_t tileId(int z, uint32_t x, uint32_t y) {
  uint64_t acc = 0; for (int i = 0; i < z; i++) acc += 1ULL << (2 * i);
  uint64_t n = 1ULL << z, d = 0, px = x, py = y;
  for (uint64_t s = n / 2; s > 0; s /= 2) {
    uint64_t rx = (px & s) ? 1 : 0, ry = (py & s) ? 1 : 0;
    d += s * s * ((3 * rx) ^ ry);
    if (!ry) { if (rx) { px = n - 1 - px; py = n - 1 - py; } uint64_t t = px; px = py; py = t; }
  }
  return acc + d;
}

struct Entry { uint64_t id, offset; uint32_t length, run; };

inline bool parseDirectory(const uint8_t *p, size_t n, std::vector<Entry> &out) {
  const uint8_t *end = p + n; uint64_t count = varint(p, end);
  if (count > 200000) return false;
  out.assign((size_t)count, Entry{0, 0, 0, 0});
  uint64_t id = 0; for (auto &e : out) { id += varint(p, end); e.id = id; }
  for (auto &e : out) e.run = (uint32_t)varint(p, end);
  for (auto &e : out) e.length = (uint32_t)varint(p, end);
  for (size_t i = 0; i < out.size(); i++) { uint64_t v = varint(p, end); out[i].offset = (v == 0 && i > 0) ? out[i - 1].offset + out[i - 1].length : v - 1; }
  return true;
}

class PmTiles {
public:
  uint8_t minZoom = 0, maxZoom = 0; unsigned long reads = 0;
  uint8_t header[127] = {0};                                  // as read (headerBounds() in vfiles.h)
  bool open(ReadFn read, void *file, GunzipFn gunzip) {
    _read = read; _file = file; _gunzip = gunzip; _leaves.clear();
    uint8_t *h = header;
    if (!_read(_file, 0, 127, h) || memcmp(h, "PMTiles", 7) != 0 || h[7] != 3) return false;
    auto u64 = [&](int at) { uint64_t v = 0; for (int i = 7; i >= 0; i--) v = (v << 8) | h[at + i]; return v; };
    _rootOff = u64(8); _rootLen = u64(16); _leafOff = u64(40); _dataOff = u64(56);
    _dirGzip = h[97] == 2; _tileGzip = h[98] == 2; minZoom = h[100]; maxZoom = h[101];
    return directory(_rootOff, (uint32_t)_rootLen, _root);
  }
  // The tile's bytes, unpacked. false = the file has no such tile (or it could not be read).
  bool tile(int z, uint32_t x, uint32_t y, std::vector<uint8_t> &out, uint32_t *stored = nullptr) {
    uint64_t id = tileId(z, x, y); const std::vector<Entry> *dir = &_root;
    for (int depth = 0; depth < 4; depth++) {
      size_t lo = 0, hi = dir->size();
      while (lo < hi) { size_t m = (lo + hi) / 2; if ((*dir)[m].id <= id) lo = m + 1; else hi = m; }
      if (!lo) return false;
      const Entry e = (*dir)[lo - 1];
      if (e.run == 0) { dir = leaf(_leafOff + e.offset, e.length); if (!dir) return false; continue; }
      if (id - e.id >= e.run) return false;
      std::vector<uint8_t> raw(e.length);
      reads++; if (!_read(_file, _dataOff + e.offset, e.length, raw.data())) return false;
      if (stored) *stored = e.length;
      if (!_tileGzip) { out.swap(raw); return true; }
      return _gunzip(raw.data(), raw.size(), out);
    }
    return false;
  }
private:
  ReadFn _read = nullptr; void *_file = nullptr; GunzipFn _gunzip = nullptr;
  uint64_t _rootOff = 0, _rootLen = 0, _leafOff = 0, _dataOff = 0; bool _dirGzip = true, _tileGzip = true;
  std::vector<Entry> _root;
  struct Leaf { uint64_t at; std::vector<Entry> e; };
  std::vector<Leaf> _leaves;                                     // the last few leaf directories, so moving about does not read them again
  bool directory(uint64_t at, uint32_t len, std::vector<Entry> &out) {
    if (len == 0 || len > 4u * 1024 * 1024) return false;
    std::vector<uint8_t> raw(len);
    reads++; if (!_read(_file, at, len, raw.data())) return false;
    if (!_dirGzip) return parseDirectory(raw.data(), raw.size(), out);
    std::vector<uint8_t> plain; return _gunzip(raw.data(), raw.size(), plain) && parseDirectory(plain.data(), plain.size(), out);
  }
  const std::vector<Entry> *leaf(uint64_t at, uint32_t len) {
    for (size_t i = 0; i < _leaves.size(); i++) if (_leaves[i].at == at) { if (i) { Leaf t = std::move(_leaves[i]); _leaves.erase(_leaves.begin() + i); _leaves.insert(_leaves.begin(), std::move(t)); } return &_leaves[0].e; }
    Leaf l; l.at = at; if (!directory(at, len, l.e)) return nullptr;
    _leaves.insert(_leaves.begin(), std::move(l)); if (_leaves.size() > 4) _leaves.pop_back();
    return &_leaves[0].e;
  }
};

// ---- Mapbox Vector Tile ----
struct Slice { const uint8_t *p = nullptr; size_t n = 0; bool is(const char *s) const { return n == strlen(s) && memcmp(p, s, n) == 0; } };
struct Field { uint32_t number; uint32_t wire; uint64_t value; Slice bytes; };
inline bool nextField(const uint8_t *&p, const uint8_t *end, Field &f) {
  if (p >= end) return false;
  uint64_t key = varint(p, end); f.number = (uint32_t)(key >> 3); f.wire = (uint32_t)(key & 7);
  if (f.wire == 0) { f.value = varint(p, end); return true; }
  if (f.wire == 2) { uint64_t len = varint(p, end); if (len > (uint64_t)(end - p)) return false; f.bytes.p = p; f.bytes.n = (size_t)len; p += len; return true; }
  if (f.wire == 5) { if (end - p < 4) return false; f.bytes.p = p; f.bytes.n = 4; p += 4; return true; }
  if (f.wire == 1) { if (end - p < 8) return false; f.bytes.p = p; f.bytes.n = 8; p += 8; return true; }
  return false;
}

struct Layer { Slice name; uint32_t extent = 4096; std::vector<Slice> keys, values, features; };

// Calls each(layer) for every layer, or only for the layer named `only` (the others are skipped without being gone through). The slices
// point into `data`.
template <class F> inline void forEachLayer(const uint8_t *data, size_t n, F each, const char *only = nullptr) {
  const uint8_t *p = data, *end = data + n; Field f;
  while (nextField(p, end, f)) {
    if (f.number != 3 || f.wire != 2) continue;
    Layer L; const uint8_t *q = f.bytes.p, *qe = q + f.bytes.n; Field g;
    if (only) {                                                             // find the name first: it is a few bytes, skipped over cheaply
      const uint8_t *r = q; bool match = false; Field h;
      while (nextField(r, qe, h)) if (h.number == 1) { match = h.bytes.is(only); break; }
      if (!match) continue;
    }
    while (nextField(q, qe, g)) {
      if (g.number == 1) L.name = g.bytes; else if (g.number == 2) L.features.push_back(g.bytes); else if (g.number == 3) L.keys.push_back(g.bytes);
      else if (g.number == 4) L.values.push_back(g.bytes); else if (g.number == 5) L.extent = (uint32_t)g.value;
    }
    each(L);
  }
}

struct Feature { uint32_t type = 0; Slice tags, geometry; };          // type: 1 point, 2 line, 3 polygon
inline Feature feature(const Slice &s) {
  Feature r; const uint8_t *p = s.p, *end = p + s.n; Field f;
  while (nextField(p, end, f)) { if (f.number == 2) r.tags = f.bytes; else if (f.number == 3) r.type = (uint32_t)f.value; else if (f.number == 4) r.geometry = f.bytes; }
  return r;
}
// One of a layer's values: a number and (for text) the text.
inline bool value(const Layer &L, size_t v, double &number, Slice &text);
// A property of a feature by name: the value as a number and (for text) the text. Returns false if the feature has no such property.
inline bool property(const Layer &L, const Feature &ft, const char *name, double &number, Slice &text) {
  const uint8_t *p = ft.tags.p, *end = p + ft.tags.n;
  while (p < end) {
    uint64_t k = varint(p, end), v = varint(p, end);
    if (k >= L.keys.size() || v >= L.values.size() || !L.keys[(size_t)k].is(name)) continue;
    return value(L, (size_t)v, number, text);
  }
  return false;
}
inline bool value(const Layer &L, size_t v, double &number, Slice &text) {
  const uint8_t *q = L.values[v].p, *qe = q + L.values[v].n; Field g;
  number = 0; text = Slice();
  if (!nextField(q, qe, g)) return false;
  if (g.number == 1) text = g.bytes;
  else if (g.number == 2) { float x; memcpy(&x, g.bytes.p, 4); number = x; }
  else if (g.number == 3) { double x; memcpy(&x, g.bytes.p, 8); number = x; }
  else if (g.number == 6) number = (double)(int64_t)((g.value >> 1) ^ (~(g.value & 1) + 1));
  else number = (double)(int64_t)g.value;
  return true;
}
// Walks a line or polygon: moveTo(x, y) starts a part, lineTo(x, y) continues it, close() joins it back to its start. Tile coordinates 0..extent.
template <class M, class Ln, class C> inline void forEachPoint(const Feature &ft, M moveTo, Ln lineTo, C close) {
  const uint8_t *p = ft.geometry.p, *end = p + ft.geometry.n; int32_t x = 0, y = 0;
  while (p < end) {
    uint32_t cmd = (uint32_t)varint(p, end), id = cmd & 7, count = cmd >> 3;
    if (id == 7) { close(); continue; }
    if (id != 1 && id != 2) return;
    for (uint32_t i = 0; i < count && p < end; i++) {
      uint32_t a = (uint32_t)varint(p, end), b = (uint32_t)varint(p, end);
      x += (int32_t)((a >> 1) ^ (~(a & 1) + 1)); y += (int32_t)((b >> 1) ^ (~(b & 1) + 1));
      if (id == 1) moveTo(x, y); else lineTo(x, y);
    }
  }
}
}  // namespace vt
