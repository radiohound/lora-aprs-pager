// The map maker's work, tested without a network:  node test/web/test_mapcore.mjs [file-to-write]
// With a file name it also writes the large made-up map, for reading with the pager's own reader (src/vtiles.h).
import * as m from '../../web/mapmaker/mapcore.js';
import fs from 'node:fs';
let fails = 0;
const expect = (ok, what) => { if (!ok) { fails++; console.log('FAIL:', what); } };
const same = (a, b) => a.length === b.length && a.every((v, i) => v === b[i]);

// tile numbers, as in the PMTiles specification
expect(m.tileId(0, 0, 0) === 0 && m.tileId(1, 0, 0) === 1 && m.tileId(1, 0, 1) === 2 && m.tileId(1, 1, 1) === 3 && m.tileId(1, 1, 0) === 4 && m.tileId(2, 0, 0) === 5, 'tile numbers');
expect(m.tileId(14, 8451, 5882) > m.tileId(13, 8191, 8191), 'zoom 14 numbers come after zoom 13');
const ids = new Set(); for (let x = 0; x < 32; x++) for (let y = 0; y < 32; y++) ids.add(m.tileId(5, x, y));
expect(ids.size === 1024, 'every tile its own number');

// covering a shape: an L shape leaves out the notch
const t2ll = (x, y, z) => [x / 2 ** z * 360 - 180, Math.atan(Math.sinh(Math.PI * (1 - 2 * y / 2 ** z))) * 180 / Math.PI];
const L = [[100.5, 200.5], [110.5, 200.5], [110.5, 203.5], [103.5, 203.5], [103.5, 210.5], [100.5, 210.5]].map(([x, y]) => t2ll(x, y, 10));
const got = m.coverZoom(L, 10);
expect(got.has('100/200') && got.has('110/200') && got.has('110/203') && got.has('100/210') && got.has('101/205') && got.has('105/202'), 'the L is covered');
expect(!got.has('108/207') && !got.has('105/205') && !got.has('111/200') && !got.has('99/205'), 'its notch and its outside are not');
expect(got.size === 11 * 4 + 4 * 7, 'exactly its tiles: ' + got.size);
expect(m.coverZoom([t2ll(5.2, 5.2, 10), t2ll(5.8, 5.3, 10), t2ll(5.5, 5.8, 10)], 10).size === 1, 'a shape inside one tile');
const thin = m.coverZoom([t2ll(1.5, 1.5, 10), t2ll(40.5, 21.5, 10), t2ll(40.5, 21.52, 10)], 10);
let holes = 0; for (let k = 0; k <= 200; k++) { const x = 1.5 + 39 * k / 200, y = 1.5 + 20 * k / 200; if (!thin.has(Math.floor(x) + '/' + Math.floor(y))) holes++; }
expect(holes === 0, 'a thin slanting shape has no gaps');
const all = m.coverTiles(L, 10);
expect(all.every((t, i) => !i || t.id > all[i - 1].id) && all.some(t => t.z === 0) && all.filter(t => t.z === 10).length === got.size, 'all zooms, in file order');
let big = ''; try { m.coverTiles([[-120, 30], [-80, 30], [-80, 48]], 14, 50000); } catch (e) { big = e.message; }
expect(big === 'too-big', 'a huge area is refused early');
expect(m.ringCrossesItself([[0, 0], [1, 1], [1, 0], [0, 1]]) && !m.ringCrossesItself([[0, 0], [1, 0], [1, 1], [0, 1]]), 'a bow tie is noticed');

// directories survive writing and reading
const es = []; let off = 0; for (let i = 0; i < 3000; i++) { const len = 20 + (i * 7919) % 90000; es.push({ id: 5 + i * 3 + (i > 1000 ? 4e8 : 0), run: 1 + i % 3, length: len, offset: i % 10 === 9 ? 7 : off }); off += len; }
const back = m.parseDirectory(m.serializeDirectory(es));
expect(back.length === es.length && back.every((e, i) => e.id === es[i].id && e.run === es[i].run && e.length === es[i].length && e.offset === es[i].offset), 'directory round trip');

// a server that is a file in memory
const serve = bytes => async (url, o) => { const [, a, b] = o.headers.Range.match(/bytes=(\d+)-(\d+)/).map(Number); return { status: 206, arrayBuffer: async () => bytes.slice(a, b + 1).buffer }; };

// a large made-up map: so many entries that the directory needs leaves; then read it as the page reads the server
const tiles = [], source = [];
let pos = 0;
for (let k = 0; k < 60000; k++) {
  const x = 4000 + (k % 300), y = 6000 + Math.floor(k / 300), blank = k % 5 === 0;
  const body = await m.gzip(new TextEncoder().encode(blank ? 'sea' : `tile ${x}/${y} ` + 'x'.repeat(k % 40)));
  if (blank && source.length) { tiles.push({ z: 14, x, y, id: m.tileId(14, x, y), offset: 0, length: source[0].length }); continue; }
  const body2 = blank ? await m.gzip(new TextEncoder().encode('sea')) : body;
  tiles.push({ z: 14, x, y, id: m.tileId(14, x, y), offset: pos, length: body2.length }); source.push(body2); pos += body2.length;
}
tiles.sort((a, b) => a.id - b.id);
const data = new Uint8Array(pos); { let p = 0; for (const s of source) { data.set(s, p); p += s.length; } }
const fakeMap = { header: { dataAt: 0 }, read: async (at, len) => data.slice(at, at + len) };
const made = await m.layout(tiles, { bounds: [-92.1, 38.2, -85.5, 40.9], source: { tileCompression: 2, tileType: 1 } });
const parts = []; await m.build(fakeMap, made, async b => parts.push(b));
const file = new Uint8Array(await new Blob(parts).arrayBuffer());
expect(file.length === made.size, 'the size said is the size written');
const remote = new m.RemoteMap('mem', { fetcher: serve(file) });
const h = await remote.open();
expect(h.leafLen > 0 && h.rootLen + 127 <= 16384, 'leaves used, root within the first 16 KB');
expect(h.minZoom === 14 && h.maxZoom === 14 && Math.abs(h.bounds[0] + 92.1) < 1e-6 && Math.abs(h.bounds[3] - 40.9) < 1e-6, 'zooms and bounds');
const found = await remote.locate(tiles);
expect(found.length === tiles.length, 'every tile found: ' + found.length);
let wrong = 0;
for (let i = 0; i < tiles.length; i += 97) {
  const a = data.slice(tiles[i].offset, tiles[i].offset + tiles[i].length), b = file.slice(h.dataAt + found[i].offset, h.dataAt + found[i].offset + found[i].length);
  if (!same(a, b)) wrong++;
}
expect(wrong === 0, 'tile bytes unchanged');
expect((await remote.locate([{ z: 14, x: 1, y: 1, id: m.tileId(14, 1, 1) }])).length === 0, 'a tile that is not there');
expect(m.plan(found).contents === source.length, 'the repeated sea tile is stored once');
if (process.argv[2]) fs.writeFileSync(process.argv[2], file);

// two files from one map, overlapping: each tile once, taken from the first that has it; a shape reaching beyond both keeps what there is
{
  const one = await m.gzip(new TextEncoder().encode('west only')), two = await m.gzip(new TextEncoder().encode('in both')), three = await m.gzip(new TextEncoder().encode('east only, longer'));
  const t = x => ({ z: 6, x, y: 24, id: m.tileId(6, x, 24) });
  const make = async (list, bounds) => { const parts = [], data = []; let at = 0; const found = list.map(([x, b]) => { data.push(b); const f = { ...t(x), offset: at, length: b.length }; at += b.length; return f; }).sort((a, b) => a.id - b.id);
    const bytes = new Uint8Array(await new Blob(data).arrayBuffer());
    const made = await m.layout(found, { bounds, source: { tileCompression: 2, tileType: 1 } }); await m.build({ header: { dataAt: 0 }, read: async (a, n) => bytes.slice(a, a + n) }, made, async b => parts.push(b));
    return new m.RemoteMap('f', { fetcher: serve(new Uint8Array(await new Blob(parts).arrayBuffer())) }); };
  const lon = x => x / 64 * 360 - 180;
  const west = await make([[10, one], [11, two]], [lon(10), 30, lon(12), 50]), east = await make([[11, two], [12, three]], [lon(11), 30, lon(13), 50]);
  const wanted = [9, 10, 11, 12, 13].map(t);
  const g = await m.gather([west, east], wanted);
  expect(g.found.length === 3 && g.used.join() === '0,1' && g.found.map(f => f.src).join() === g.found.map(f => f.x === 12 ? 1 : 0).join(), 'three tiles, the shared one from the first file');
  const made = await m.layout(g.found, { bounds: [lon(9), 30, lon(14), 50], source: { tileCompression: 2, tileType: 1 } }), parts = [];
  await m.build([west, east], made, async b => parts.push(b));
  const out = new m.RemoteMap('o', { fetcher: serve(new Uint8Array(await new Blob(parts).arrayBuffer())) });
  const got = await out.locate(wanted); let text = [];
  for (const f of got) text.push(new TextDecoder().decode(await m.gunzip(await out.read(out.header.dataAt + f.offset, f.length))));
  expect(got.length === 3 && text.join('|') === got.map(f => f.x === 10 ? 'west only' : f.x === 11 ? 'in both' : 'east only, longer').join('|'), 'each tile has its own bytes: ' + text.join('|'));
  expect((await m.gather([west, east], [t(40)])).found.length === 0, 'nothing for a place no file covers');
}

// the server that sends everything: cut off unread, tried again
let calls = 0, bodiesRead = 0, aborted = 0;
const flaky = async (url, o) => {
  calls++;
  if (calls < 3) { o.signal.addEventListener('abort', () => aborted++); return { status: 200, arrayBuffer: async () => { bodiesRead++; return new ArrayBuffer(0); } }; }
  return { status: 206, arrayBuffer: async () => new Uint8Array(10).buffer };
};
const noWait = async () => {};
expect((await m.fetchRange('u', 0, 10, { fetcher: flaky, wait: noWait })).length === 10 && calls === 3, 'tried again until a piece came');
expect(bodiesRead === 0 && aborted === 2, 'the whole-file answers were cut off without being read');
let msg = ''; try { await m.fetchRange('u', 0, 10, { fetcher: async () => ({ status: 200 }), wait: noWait }); } catch (e) { msg = e.message; }
expect(msg.includes('whole file'), 'gives up in the end, and says why');
calls = 0; try { await m.fetchRange('u', 0, 10, { fetcher: async () => { calls++; return { status: 403 }; }, wait: noWait }); } catch {}
expect(calls === 1, 'refused: not asked again');
msg = ''; try { await m.fetchRange('u', 0, 10, { fetcher: async () => ({ status: 206, arrayBuffer: async () => new ArrayBuffer(4) }), wait: noWait }); } catch (e) { msg = e.message; }
expect(msg.includes('4 bytes'), 'a short piece is not accepted');
const stopper = new AbortController(); stopper.abort(); msg = ''; try { await m.fetchRange('u', 0, 10, { signal: stopper.signal, fetcher: flaky }); } catch (e) { msg = e.message; }
expect(msg === 'stopped', 'stop means stop');

// splitting into pieces: halving down to small boxes, the pieces together hold exactly the shape's tiles, and from zoom 10 in each tile once
{
  const ring = [[-122.9, 36.4], [-120.8, 36.9], [-121.2, 38.3], [-122.1, 37.2], [-122.8, 38.0]];     // a shape with a notch in it
  let boxes = [m.wholeBox(m.ringBounds(ring))];
  for (let k = 0; k < 4; k++) boxes = boxes.flatMap(b => m.halve(b) || [b]);
  const want = new Set(m.coverTiles(ring, m.MAX_ZOOM, 1e6).map(t => t.id)), seen = new Map();
  for (const b of boxes) for (const t of m.pieceTiles(ring, b)) { const was = seen.get(t.id); seen.set(t.id, { z: t.z, n: (was?.n || 0) + 1 }); }
  if (boxes.length < 8) throw new Error('too few boxes to test with');
  if (seen.size !== want.size || [...want].some(id => !seen.has(id))) throw new Error(`pieces hold ${seen.size} tiles, the shape ${want.size}`);
  if ([...seen.values()].some(v => v.z >= m.SPLIT_Z && v.n !== 1)) throw new Error('a close tile is in two pieces');
  if (m.halve([5, 5, 6, 6]) !== null) throw new Error('one zoom 10 tile cannot be halved');
}
// every file of the page must at least be readable as a module (a page with a syntax error does nothing at all)
for (const f of ['app.js', 'mapcore.js', 'config.js']) {
  const r = (await import('node:child_process')).spawnSync(process.execPath, ['--input-type=module', '--check'], { input: fs.readFileSync(new URL('../../web/mapmaker/' + f, import.meta.url)) });
  if (r.status !== 0) throw new Error(f + ': ' + r.stderr.toString().split('\n').slice(0, 5).join(' '));
}
console.log(fails ? `${fails} FAILED` : 'all map maker tests passed');
process.exit(fails ? 1 : 0);
