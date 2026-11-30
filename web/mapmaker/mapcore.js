// The work of the map maker, without any page: which tiles an area touches, reading a big PMTiles v3 file piece by piece over HTTP, and
// writing a small one for the pager. Runs in a browser and in node (test/web/test_mapcore.mjs). The pager reads what is written here with
// src/vtiles.h.

export const MAX_ZOOM = 14;                   // all the pager uses
const MAX_LAT = 85.05112878;

// ---- tiles ----------------------------------------------------------------------------------------------------------------------------
export function lonToX(lon, z) { return (lon + 180) / 360 * 2 ** z; }
export function latToY(lat, z) {
  const r = Math.max(-MAX_LAT, Math.min(MAX_LAT, lat)) * Math.PI / 180;
  return (1 - Math.log(Math.tan(r) + 1 / Math.cos(r)) / Math.PI) / 2 * 2 ** z;
}
// A tile's number in a PMTiles file: all tiles of lower zooms first, then along a Hilbert curve (the same as vt::tileId in src/vtiles.h).
export function tileId(z, x, y) {
  let acc = (4 ** z - 1) / 3, d = 0;
  for (let s = 2 ** z / 2; s >= 1; s /= 2) {
    const rx = (Math.floor(x / s) % 2), ry = (Math.floor(y / s) % 2);
    d += s * s * ((3 * rx) ^ ry);
    if (!ry) {
      if (rx) { const n = 2 ** z; x = n - 1 - x; y = n - 1 - y; }
      const t = x; x = y; y = t;
    }
  }
  return acc + d;
}

// The tiles at zoom z that a polygon touches. ring: [[lon, lat], ...], not crossing itself or the 180 degree line. Returns "x/y" strings.
// A tile touches it if the outline passes through the tile, or the tile lies inside.
// win: only tiles x0..x1, y0..y1 (both ends included) are wanted.
export function coverZoom(ring, z, most = Infinity, win = null) {
  const n = 2 ** z, pts = ring.map(([lon, lat]) => [lonToX(lon, z), latToY(lat, z)]), out = new Set();
  const w = win || [0, 0, n - 1, n - 1];
  const add = (x, y) => {
    if (x < 0 || y < 0 || x >= n || y >= n || x < w[0] || y < w[1] || x > w[2] || y > w[3]) return;
    out.add(x + '/' + y);
    if (out.size > most) throw new Error('too-big');
  };
  // 1. every tile the outline passes through: cut each edge at the tile lines and take the tile of each piece's middle
  for (let i = 0; i < pts.length; i++) {
    const [ax, ay] = pts[i], [bx, by] = pts[(i + 1) % pts.length];
    const cuts = [0, 1];
    for (const [a, b] of [[ax, bx], [ay, by]]) {
      if (a === b) continue;
      const lo = Math.min(a, b), hi = Math.max(a, b);
      if (hi - lo > 200000) throw new Error('too-big');
      for (let g = Math.ceil(lo); g <= Math.floor(hi); g++) cuts.push((g - a) / (b - a));
    }
    cuts.sort((p, q) => p - q);
    for (let k = 0; k + 1 < cuts.length; k++) {
      const t = (cuts[k] + cuts[k + 1]) / 2;
      add(Math.floor(ax + (bx - ax) * t), Math.floor(ay + (by - ay) * t));
    }
    add(Math.floor(ax), Math.floor(ay));
  }
  // 2. every tile whose middle is inside: row by row, between pairs of crossings of the outline
  const ys = pts.map(p => p[1]);
  for (let ty = Math.max(w[1], Math.floor(Math.min(...ys))); ty <= Math.min(w[3], Math.floor(Math.max(...ys))); ty++) {
    const y = ty + 0.5, xs = [];
    for (let i = 0; i < pts.length; i++) {
      const [ax, ay] = pts[i], [bx, by] = pts[(i + 1) % pts.length];
      if ((ay <= y) !== (by <= y)) xs.push(ax + (bx - ax) * (y - ay) / (by - ay));
    }
    xs.sort((p, q) => p - q);
    for (let k = 0; k + 1 < xs.length; k += 2)
      for (let tx = Math.max(w[0], Math.ceil(xs[k] - 0.5)); tx <= Math.min(w[2], Math.floor(xs[k + 1] - 0.5)); tx++) add(tx, ty);
  }
  return out;
}

// All the tiles for zooms 0..maxZoom as [{z, x, y, id}], in file order. The wider zooms are the parents of the closest ones.
export function coverTiles(ring, maxZoom = MAX_ZOOM, most = 120000) {
  let level = [...coverZoom(ring, maxZoom, most)].map(s => s.split('/').map(Number));
  const all = [];
  for (let z = maxZoom; z >= 0; z--) {
    for (const [x, y] of level) all.push({ z, x, y, id: tileId(z, x, y) });
    const up = new Set(level.map(([x, y]) => (x >> 1) + '/' + (y >> 1)));
    level = [...up].map(s => s.split('/').map(Number));
  }
  return all.sort((a, b) => a.id - b.id);
}

// ---- pieces ---------------------------------------------------------------------------------------------------------------------------
// Large areas are cut into pieces for the card, as tools/shard_map.py does: a rectangle of zoom 10 tiles [x0, y0, x1, y1) (x1, y1 not
// included) is halved across its longer side until each piece is small enough. From zoom 10 in no tile is in two pieces; wider tiles are
// repeated in each piece that needs them.
export const SPLIT_Z = 10, PIECE_MOST = 500e6, PIECE_TILES_MOST = 400000;

const windowAt = ([x0, y0, x1, y1], z) => z >= SPLIT_Z
  ? [x0 * 2 ** (z - SPLIT_Z), y0 * 2 ** (z - SPLIT_Z), x1 * 2 ** (z - SPLIT_Z) - 1, y1 * 2 ** (z - SPLIT_Z) - 1]
  : [Math.floor(x0 / 2 ** (SPLIT_Z - z)), Math.floor(y0 / 2 ** (SPLIT_Z - z)), Math.floor((x1 - 1) / 2 ** (SPLIT_Z - z)), Math.floor((y1 - 1) / 2 ** (SPLIT_Z - z))];

// The tiles of the shape that belong to one piece, all zooms, in file order.
export function pieceTiles(ring, box, maxZoom = MAX_ZOOM) {
  let level = [...coverZoom(ring, maxZoom, Infinity, windowAt(box, maxZoom))].map(s => s.split('/').map(Number));
  const all = [];
  for (let z = maxZoom; z >= 0; z--) {
    for (const [x, y] of level) all.push({ z, x, y, id: tileId(z, x, y) });
    const up = new Set(level.map(([x, y]) => (x >> 1) + '/' + (y >> 1)));
    level = [...up].map(s => s.split('/').map(Number));
  }
  return all.sort((a, b) => a.id - b.id);
}

export function wholeBox(bounds) {
  return [Math.floor(lonToX(bounds[0], SPLIT_Z)), Math.floor(latToY(bounds[3], SPLIT_Z)), Math.ceil(lonToX(bounds[2], SPLIT_Z)), Math.ceil(latToY(bounds[1], SPLIT_Z))];
}
export function halve([x0, y0, x1, y1]) {
  let wide = x1 - x0 >= y1 - y0;
  if ((wide ? x1 - x0 : y1 - y0) < 2) { wide = !wide; if ((wide ? x1 - x0 : y1 - y0) < 2) return null; }
  const mid = Math.floor((wide ? x0 + x1 : y0 + y1) / 2);
  return wide ? [[x0, y0, mid, y1], [mid, y0, x1, y1]] : [[x0, y0, x1, mid], [x0, mid, x1, y1]];
}
const lonAt = x => x / 2 ** SPLIT_Z * 360 - 180;
const latAt = y => Math.atan(Math.sinh(Math.PI * (1 - 2 * y / 2 ** SPLIT_Z))) * 180 / Math.PI;
// What a piece's header says it covers: the shape's rectangle, cut to the piece.
export function pieceBounds(box, bounds) {
  return [Math.max(bounds[0], lonAt(box[0])), Math.max(bounds[1], latAt(box[3])), Math.min(bounds[2], lonAt(box[2])), Math.min(bounds[3], latAt(box[1]))];
}

// What one piece is made of: found in the map files, and laid out as the file it will be. null: no close-up data in it.
export async function makePiece(maps, ring, bounds, box, signal) {
  const tiles = pieceTiles(ring, box);
  if (!tiles.length || !tiles.some(t => t.z === MAX_ZOOM)) return null;
  const { found } = await gather(maps, tiles, signal);
  if (!found.some(t => t.z === MAX_ZOOM)) return null;
  const first = maps[found[0].src];
  const made = await layout(found, { bounds: pieceBounds(box, bounds), source: first.header, metadata: await first.metadata(signal) });
  return { made, tiles: found.length, close: found.filter(t => t.z === MAX_ZOOM).length, closeWanted: tiles.filter(t => t.z === MAX_ZOOM).length };
}

// Plans the pieces. Only each piece's box, size and counts are kept (its tiles are found again when it is made), so the memory needed does
// not grow with the area. Returns { pieces: [{box, size, tiles}], bytes, close, closeWanted }. Throws 'too-many' past mostPieces.
export async function planPieces(maps, ring, { signal, most = PIECE_MOST, mostTiles = PIECE_TILES_MOST, mostPieces = 128, progress = () => {} } = {}) {
  const bounds = ringBounds(ring), pieces = [];
  let bytes = 0, close = 0, closeWanted = 0;
  const waiting = [wholeBox(bounds)];
  while (waiting.length) {
    if (signal?.aborted) throw new Error('stopped');
    const box = waiting.shift();
    // a cheap first look at zoom 10: how many close-up tiles could be here (256 to a zoom 10 tile)
    const rough = coverZoom(ring, SPLIT_Z, Infinity, windowAt(box, SPLIT_Z)).size;
    if (!rough) continue;
    const halves = halve(box);
    if (rough * 256 > mostTiles * 2 && halves) { waiting.unshift(...halves); continue; }
    const p = await makePiece(maps, ring, bounds, box, signal);
    if (!p) continue;
    if ((p.made.size > most || p.tiles > mostTiles) && halves) { waiting.unshift(...halves); continue; }
    pieces.push({ box, size: p.made.size, tiles: p.tiles });
    bytes += p.made.size; close += p.close; closeWanted += p.closeWanted;
    if (pieces.length > mostPieces) throw new Error('too-many');
    progress(pieces.length, bytes);
  }
  return { pieces, bytes, bounds, close, closeWanted };
}

export function ringBounds(ring) {
  const lons = ring.map(p => p[0]), lats = ring.map(p => p[1]);
  return [Math.min(...lons), Math.min(...lats), Math.max(...lons), Math.max(...lats)];
}
// Does the outline cross itself? (Then "inside" is not what it looks like.)
export function ringCrossesItself(ring) {
  const side = (a, b, c) => Math.sign((b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]));
  const n = ring.length;
  for (let i = 0; i < n; i++) for (let j = i + 2; j < n; j++) {
    if (i === 0 && j === n - 1) continue;
    const a = ring[i], b = ring[(i + 1) % n], c = ring[j], d = ring[(j + 1) % n];
    if (side(a, b, c) * side(a, b, d) < 0 && side(c, d, a) * side(c, d, b) < 0) return true;
  }
  return false;
}

// ---- bytes ----------------------------------------------------------------------------------------------------------------------------
async function pipe(bytes, stream) { return new Uint8Array(await new Response(new Blob([bytes]).stream().pipeThrough(stream)).arrayBuffer()); }
export const gunzip = b => pipe(b, new DecompressionStream('gzip'));
export const gzip = b => pipe(b, new CompressionStream('gzip'));

const u64 = (v, at) => Number(v.getBigUint64(at, true));
export function parseHeader(b) {
  if (b.length < 127 || new TextDecoder().decode(b.subarray(0, 7)) !== 'PMTiles' || b[7] !== 3) throw new Error('not a PMTiles version 3 file');
  const v = new DataView(b.buffer, b.byteOffset, 127);
  const e7 = at => v.getInt32(at, true) / 1e7;
  return {
    rootAt: u64(v, 8), rootLen: u64(v, 16), metaAt: u64(v, 24), metaLen: u64(v, 32), leafAt: u64(v, 40), leafLen: u64(v, 48),
    dataAt: u64(v, 56), dataLen: u64(v, 64), addressed: u64(v, 72), entries: u64(v, 80), contents: u64(v, 88), clustered: b[96],
    internalCompression: b[97], tileCompression: b[98], tileType: b[99], minZoom: b[100], maxZoom: b[101],
    bounds: [e7(102), e7(106), e7(110), e7(114)],
  };
}

function readVarint(b, pos) {
  let v = 0, mul = 1;
  for (;;) {
    const c = b[pos.i++];
    v += (c & 0x7f) * mul;
    if (!(c & 0x80)) return v;
    mul *= 128;
    if (pos.i > b.length) throw new Error('damaged directory');
  }
}
export function parseDirectory(b) {
  const pos = { i: 0 }, n = readVarint(b, pos), out = [];
  let id = 0;
  for (let i = 0; i < n; i++) { id += readVarint(b, pos); out.push({ id, run: 0, length: 0, offset: 0 }); }
  for (const e of out) e.run = readVarint(b, pos);
  for (const e of out) e.length = readVarint(b, pos);
  for (let i = 0; i < n; i++) {
    const v = readVarint(b, pos);
    out[i].offset = v === 0 && i > 0 ? out[i - 1].offset + out[i - 1].length : v - 1;
  }
  return out;
}
function writeVarint(out, v) {
  while (v >= 128) { out.push((v % 128) | 128); v = Math.floor(v / 128); }
  out.push(v);
}
export function serializeDirectory(entries) {
  const out = [];
  writeVarint(out, entries.length);
  let last = 0;
  for (const e of entries) { writeVarint(out, e.id - last); last = e.id; }
  for (const e of entries) writeVarint(out, e.run);
  for (const e of entries) writeVarint(out, e.length);
  for (let i = 0; i < entries.length; i++) {
    const e = entries[i], p = entries[i - 1];
    writeVarint(out, i > 0 && e.offset === p.offset + p.length ? 0 : e.offset + 1);
  }
  return Uint8Array.from(out);
}

// ---- reading pieces over HTTP --------------------------------------------------------------------------------------------------------
// One piece of a file, bytes at..at+length-1. The server MUST answer with just that piece (206). The author's largest file has been seen to
// answer a first request with the WHOLE file (200, 24 GB): such an answer is cut off before its body is read, and the request tried again.
export async function fetchRange(url, at, length, { signal, tries = 5, fetcher = fetch, wait = ms => new Promise(r => setTimeout(r, ms)) } = {}) {
  let problem = '';
  for (let k = 0; k < tries; k++) {
    if (signal?.aborted) throw new Error('stopped');
    const stop = new AbortController(), onStop = () => stop.abort();
    signal?.addEventListener('abort', onStop);
    try {
      const r = await fetcher(url, { headers: { Range: `bytes=${at}-${at + length - 1}` }, signal: stop.signal, cache: 'no-store' });
      if (r.status !== 206) {
        stop.abort();                                     // before a single byte of a wrong answer is kept
        problem = r.status === 200 ? 'the server sent the whole file instead of a piece' : `the server answered ${r.status}`;
        if (r.status === 403 || r.status === 404) break;  // asking again will not help
      } else {
        const b = new Uint8Array(await r.arrayBuffer());
        if (b.length === length) return b;
        problem = `a piece arrived with ${b.length} bytes instead of ${length}`;
      }
    } catch (e) {
      if (signal?.aborted) throw new Error('stopped');
      problem = e.message || String(e);
    } finally { signal?.removeEventListener('abort', onStop); }
    await wait(400 * 2 ** k);
  }
  throw new Error('Could not read from the map server: ' + problem);
}

// Pieces wanted [{at, length}] joined into fewer, larger requests: neighbours less than `gap` apart, up to `most` bytes each.
export function joinRanges(pieces, gap = 65536, most = 8 * 1024 * 1024) {
  const sorted = [...pieces].sort((a, b) => a.at - b.at), out = [];
  for (const p of sorted) {
    const g = out[out.length - 1];
    if (g && p.at - (g.at + g.length) <= gap && p.at + p.length - g.at <= most) {
      g.length = Math.max(g.length, p.at + p.length - g.at); g.parts.push(p);
    } else out.push({ at: p.at, length: p.length, parts: [p] });
  }
  return out;
}

async function pool(items, width, work) {
  let next = 0;
  await Promise.all(Array.from({ length: Math.min(width, items.length) }, async () => {
    while (next < items.length) await work(items[next++]);
  }));
}

export class RemoteMap {
  constructor(url, options = {}) { this.url = url; this.options = options; this.leaves = new Map(); this.requests = 0; this.got = 0; }
  async read(at, length, signal) {
    const b = await fetchRange(this.url, at, length, { ...this.options, signal });
    this.requests++; this.got += b.length;
    return b;
  }
  async open(signal) {
    if (this.header) return this.header;
    this.header = parseHeader(await this.read(0, 127, signal));
    const h = this.header;
    if (h.internalCompression !== 2) throw new Error('unexpected directory compression');
    this.root = parseDirectory(await gunzip(await this.read(h.rootAt, h.rootLen, signal)));
    return h;
  }
  static find(dir, id) {                     // the last entry at or before id
    let lo = 0, hi = dir.length;
    while (lo < hi) { const m = (lo + hi) >> 1; if (dir[m].id <= id) lo = m + 1; else hi = m; }
    return lo ? dir[lo - 1] : null;
  }
  // Where each wanted tile is in the file. Returns [{...tile, offset, length}] for those the file has; fetches the directories needed.
  async locate(tiles, signal, progress = () => {}) {
    await this.open(signal);
    const found = [];
    let waiting = tiles.map(t => ({ t, dir: this.root }));
    for (let depth = 0; depth < 4 && waiting.length; depth++) {
      const next = [], wanted = new Map();
      for (const w of waiting) {
        const e = RemoteMap.find(w.dir, w.t.id);
        if (!e) continue;
        if (e.run === 0) {
          const key = e.offset + ':' + e.length;
          if (!wanted.has(key)) wanted.set(key, { at: this.header.leafAt + e.offset, length: e.length, key, who: [] });
          wanted.get(key).who.push(w.t);
        } else if (w.t.id - e.id < e.run) found.push({ ...w.t, offset: e.offset, length: e.length });
      }
      const need = [...wanted.values()].filter(p => !this.leaves.has(p.key));
      let done = 0;
      const groups = joinRanges(need);
      await pool(groups, 4, async g => {
        const b = await this.read(g.at, g.length, signal);
        for (const p of g.parts) this.leaves.set(p.key, parseDirectory(await gunzip(b.subarray(p.at - g.at, p.at - g.at + p.length))));
        progress(++done, groups.length);
      });
      for (const p of wanted.values()) for (const t of p.who) next.push({ t, dir: this.leaves.get(p.key) });
      waiting = next;
    }
    return found.sort((a, b) => a.id - b.id);
  }
  async metadata(signal) {
    const h = await this.open(signal);
    return h.metaLen ? this.read(h.metaAt, h.metaLen, signal) : null;      // still gzipped, as it goes into the new file
  }
}

// Does any part of tile t lie inside the rectangle [west, south, east, north]?
export function tileInBounds(t, b) {
  return t.x + 1 > lonToX(b[0], t.z) && t.x < lonToX(b[2], t.z) && t.y + 1 > latToY(b[3], t.z) && t.y < latToY(b[1], t.z);
}

// Several files cut from the same map (the same copy of the public map, so a tile that is in two of them is the same in both): each tile is
// taken from the first file that has it. A file is only asked for tiles inside its own rectangle, and a shape may reach beyond all of them:
// what no file has is left out. Returns { found (in tile order, each with .src), used: the indexes of the files tiles came from }.
export async function gather(maps, tiles, signal, progress = () => {}) {
  const found = [], used = [];
  let left = tiles;
  for (let src = 0; src < maps.length && left.length; src++) {
    const h = await maps[src].open(signal);
    const ask = left.filter(t => tileInBounds(t, h.bounds));
    if (!ask.length) continue;
    const got = await maps[src].locate(ask, signal, (a, n) => progress(src, a, n));
    if (!got.length) continue;
    used.push(src);
    for (const t of got) found.push({ ...t, src });
    const have = new Set(got.map(t => t.id));
    left = left.filter(t => !have.has(t.id));
  }
  return { found: found.sort((a, b) => a.id - b.id), used };
}

// How much a file with these tiles will be (tiles that share their bytes count once), and the pieces to download.
export function plan(found) {
  const unique = new Map();
  for (const t of found) { const key = (t.src || 0) + ':' + t.offset; if (!unique.has(key)) unique.set(key, { offset: t.offset, length: t.length }); }
  let bytes = 0;
  for (const u of unique.values()) bytes += u.length;
  return { tiles: found.length, contents: unique.size, dataBytes: bytes, unique: [...unique.values()] };
}

// ---- writing --------------------------------------------------------------------------------------------------------------------------
const ROOT_MOST = 16384 - 127;               // header and root directory fit the first 16 KB, as the format asks
async function directories(entries) {
  const whole = await gzip(serializeDirectory(entries));
  if (whole.length <= ROOT_MOST) return { root: whole, leaves: [] };
  for (let size = 4096; ; size *= 2) {
    const root = [], leaves = [];
    let at = 0;
    for (let i = 0; i < entries.length; i += size) {
      const leaf = await gzip(serializeDirectory(entries.slice(i, i + size)));
      root.push({ id: entries[i].id, offset: at, length: leaf.length, run: 0 });
      leaves.push(leaf); at += leaf.length;
    }
    const r = await gzip(serializeDirectory(root));
    if (r.length <= ROOT_MOST) return { root: r, leaves };
  }
}

// found: tiles in id order with their source offset and length. Returns what the new file starts with, and the order its tile data comes in.
export async function layout(found, { bounds, source, metadata }) {
  const place = new Map(), order = [], entries = [];
  let at = 0;
  for (const t of found) {
    const key = (t.src || 0) + ':' + t.offset;
    let p = place.get(key);
    if (p === undefined) { p = at; place.set(key, p); order.push({ src: t.src || 0, offset: t.offset, length: t.length }); at += t.length; }
    const e = entries[entries.length - 1];
    if (e && e.offset === p && e.id + e.run === t.id) e.run++;
    else entries.push({ id: t.id, offset: p, length: t.length, run: 1 });
  }
  const { root, leaves } = await directories(entries);
  const leafBytes = leaves.reduce((s, l) => s + l.length, 0), meta = metadata || await gzip(new TextEncoder().encode('{}'));
  const rootAt = 127, metaAt = rootAt + root.length, leafAt = metaAt + meta.length, dataAt = leafAt + leafBytes;
  const h = new Uint8Array(127), v = new DataView(h.buffer);
  h.set(new TextEncoder().encode('PMTiles')); h[7] = 3;
  const put = (o, n) => v.setBigUint64(o, BigInt(n), true);
  [[8, rootAt], [16, root.length], [24, metaAt], [32, meta.length], [40, leafAt], [48, leafBytes], [56, dataAt], [64, at],
   [72, found.length], [80, entries.length], [88, order.length]].forEach(([o, n]) => put(o, n));
  const zs = found.map(t => t.z), minZoom = zs.reduce((a, b) => Math.min(a, b), 99), maxZoom = zs.reduce((a, b) => Math.max(a, b), 0);
  h[96] = 1; h[97] = 2; h[98] = source.tileCompression; h[99] = source.tileType; h[100] = minZoom; h[101] = maxZoom;
  const e7 = (o, d) => v.setInt32(o, Math.round(d * 1e7), true);
  e7(102, bounds[0]); e7(106, bounds[1]); e7(110, bounds[2]); e7(114, bounds[3]);
  h[118] = Math.min(maxZoom, Math.max(minZoom, 10)); e7(119, (bounds[0] + bounds[2]) / 2); e7(123, (bounds[1] + bounds[3]) / 2);
  return { head: [h, root, meta, ...leaves], order, size: dataAt + at };
}

// Downloads the tile data and hands the new file, in order, to write(bytes). Nothing larger than one joined request is held at once,
// beyond what a few requests in flight need. maps: the file, or the list of files, that the tiles' .src numbers point into.
export async function build(maps, made, write, { signal, progress = () => {}, width = 4 } = {}) {
  const list = Array.isArray(maps) ? maps : [maps];
  for (const part of made.head) await write(part);
  // pieces in the order they go into the file; each run that is also close together in the source becomes one request
  const groups = [];
  for (const p of made.order) {
    const map = list[p.src], at = map.header.dataAt + p.offset, g = groups[groups.length - 1];
    if (g && g.map === map && at >= g.at + g.length && at - (g.at + g.length) <= 65536 && at + p.length - g.at <= 4 * 1024 * 1024) {
      g.length = at + p.length - g.at; g.parts.push({ at, length: p.length });
    } else groups.push({ map, at, length: p.length, parts: [{ at, length: p.length }] });
  }
  let done = 0, written = made.head.reduce((s, b) => s + b.length, 0);
  const flying = [];
  for (let next = 0, out = 0; out < groups.length; out++) {
    while (next < groups.length && next < out + width) {
      const g = groups[next++];
      const q = g.map.read(g.at, g.length, signal); q.catch(() => {});
      flying.push(q);
    }
    const g = groups[out], b = await flying.shift();
    for (const p of g.parts) { const piece = b.slice(p.at - g.at, p.at - g.at + p.length); await write(piece); written += piece.length; }
    progress(++done, groups.length, written, made.size);
  }
  if (written !== made.size) throw new Error(`the file came out ${written} bytes instead of ${made.size}`);
  return { requests: groups.length, bytes: written };
}
