// The map maker's page: drawing the area, saying how big it is, and saving the file. The map work itself is in mapcore.js.
import * as core from './mapcore.js';
import { CONFIG } from './config.js';

const BASE = CONFIG.mapData;
export const SOURCES = [
  { id: 'us-west', label: 'western United States' }, { id: 'us-east', label: 'eastern United States' },
  { id: 'alaska', label: 'Alaska' }, { id: 'hawaii', label: 'Hawaii' }, { id: 'europe', label: 'Europe' },
].map(s => ({ ...s, url: BASE + s.id + '_z14.pmtiles' }));
const CREDITS = 'Map data (c) OpenStreetMap contributors\nOpen Database License (ODbL): openstreetmap.org/copyright\nBase map: Protomaps, protomaps.com\n';
const LARGE_BYTES = 250e6, MOST_FILES = 128;       // the pager reads at most 128 files in Vector/base
const limits = { most: core.PIECE_MOST, mostTiles: core.PIECE_TILES_MOST };   // one piece (tests make them small)

const $ = id => document.getElementById(id);
const map = L.map('map', { worldCopyJump: true }).setView([39, -98], 4);
L.tileLayer(CONFIG.tiles, { maxZoom: 19, attribution: '© <a href="https://www.openstreetmap.org/copyright">OpenStreetMap</a> contributors' }).addTo(map);

// ---- the shape ---------------------------------------------------------------------------------------------------------------------
let points = [], drawing = false, shape = null, handles = L.layerGroup().addTo(map), checked = null, busy = null, only = null;   // only: a whole-map choice keeps to that file
const ring = () => points.map(p => [p.lng, p.lat]);
function box(kind, text) { const d = document.createElement('div'); d.className = 'box ' + kind; d.innerHTML = text; return d; }
function say(where, kind, text) { $(where).replaceChildren(...(text ? [box(kind, text)] : [])); }
const closed = () => !drawing && points.length >= 3;

function forget() { checked = null; say('size', '', ''); say('status', '', ''); buttons(); }
const edited = () => { only = null; forget(); };
const MEMORY = 'pager-mapmaker';
function remember() {                       // so that an interrupted save can be carried on after the page is reloaded: the same shape and name
  try { localStorage.setItem(MEMORY, JSON.stringify({ ring: ring(), only, name: $('name').value })); } catch {}
}
function buttons() {
  const idle = !busy;
  $('draw').disabled = $('rect').disabled = !idle;
  $('clear').disabled = !idle || !points.length;
  $('finish').hidden = !drawing; $('finish').disabled = points.length < 3;
  $('undo').hidden = !drawing || !points.length;
  $('check').disabled = !idle || !closed();
  $('toCard').disabled = !idle || !checked;
  $('download').disabled = !idle || !checked || !!checked.pieces;
  for (const b of document.querySelectorAll('[data-whole]')) b.disabled = !idle;
  $('stop').hidden = !busy;
  $('drawHelp').innerHTML = drawing ? 'Click to add corners. To close the shape, click the first corner or <b>Finish shape</b>.'
    : closed() ? 'Drag a corner to move it. Drag a small red dot to add a corner. Double-click a corner to remove it.'
    : 'Click <b>Draw a shape</b>, then click around your area.';
}
function redraw() {
  if (shape) shape.remove();
  handles.clearLayers();
  shape = (closed() ? L.polygon(points, { color: '#cf222e', weight: 2, fillOpacity: .08 }) : L.polyline(points, { color: '#cf222e', weight: 2, dashArray: '6 5' })).addTo(map);
  points.forEach((p, i) => {
    const m = L.marker(p, { draggable: !busy, icon: L.divIcon({ className: 'corner' }), keyboard: false }).addTo(handles);
    m.on('drag', () => { points[i] = m.getLatLng(); shape.setLatLngs(points); });
    m.on('dragend', () => { edited(); redraw(); });
    m.on('click', () => { if (drawing && i === 0 && points.length >= 3) finish(); });
    m.on('dblclick', e => { L.DomEvent.stop(e); if (!drawing && !busy && points.length > 3) { points.splice(i, 1); edited(); redraw(); } });
  });
  if (closed()) points.forEach((p, i) => {
    const q = points[(i + 1) % points.length];
    const m = L.marker([(p.lat + q.lat) / 2, (p.lng + q.lng) / 2], { draggable: !busy, icon: L.divIcon({ className: 'middle' }), keyboard: false }).addTo(handles);
    let added = false;
    m.on('drag', () => { if (!added) { points.splice(i + 1, 0, m.getLatLng()); added = true; } points[i + 1] = m.getLatLng(); shape.setLatLngs(points); });
    m.on('dragend', () => { edited(); redraw(); });
  });
  buttons();
}
function finish() { if (points.length < 3) return; drawing = false; map.doubleClickZoom.enable(); redraw(); check(); }
$('draw').onclick = () => { points = []; drawing = true; map.doubleClickZoom.disable(); edited(); redraw(); };
$('finish').onclick = finish;
$('undo').onclick = () => { points.pop(); redraw(); };
$('clear').onclick = () => { points = []; drawing = false; map.doubleClickZoom.enable(); edited(); redraw(); };
$('rect').onclick = () => {
  drawing = false; const b = map.getBounds().pad(-0.25);
  points = [b.getNorthWest(), b.getNorthEast(), b.getSouthEast(), b.getSouthWest()]; edited(); redraw(); check();
};
// A whole map file: its rectangle, taken from that file alone.
for (const button of document.querySelectorAll('[data-whole]')) button.onclick = async () => {
  if (busy) return;
  drawing = false; map.doubleClickZoom.enable(); forget();
  try {
    const s = SOURCES.find(x => x.id === button.dataset.whole), [w, so, e, n] = (await source(s)).header.bounds;
    points = [L.latLng(n, w), L.latLng(n, e), L.latLng(so, e), L.latLng(so, w)]; only = s.id; $('name').value = s.id;
    redraw(); map.fitBounds(shape.getBounds()); check();
  } catch (err) { say('size', 'bad', err.message); }
};
map.on('click', e => { if (drawing) { points.push(e.latlng.wrap()); redraw(); } });

// ---- search ------------------------------------------------------------------------------------------------------------------------
$('searchForm').hidden = !CONFIG.search; $('findHelp').hidden = !!CONFIG.search; $('searchCredit').hidden = !CONFIG.search;
$('dataDate').textContent = CONFIG.mapDataDate;
let searchedAt = 0;
$('searchForm').onsubmit = async e => {
  e.preventDefault();
  const q = $('search').value.trim(); if (!q || !CONFIG.search) return;
  if (Date.now() - searchedAt < 1100) return; searchedAt = Date.now();              // never more than about one a second
  say('results', '', 'Searching...');
  try {
    const r = await fetch(CONFIG.search + '?format=jsonv2&limit=5&q=' + encodeURIComponent(q));
    const found = await r.json();
    if (!found.length) return say('results', 'warn', 'Nothing found.');
    $('results').replaceChildren(...found.map(f => {
      const b = document.createElement('button'); b.type = 'button'; b.textContent = f.display_name; b.style.textAlign = 'left';
      b.onclick = () => { const [s, n, w, e2] = f.boundingbox.map(Number); map.fitBounds([[s, w], [n, e2]], { maxZoom: 13 }); $('results').replaceChildren(); };
      return b;
    }));
  } catch { say('results', 'bad', 'The search did not work. You can still move the map yourself.'); }
};

// ---- how big -----------------------------------------------------------------------------------------------------------------------
const opened = new Map();
async function source(s, signal) { if (!opened.has(s.id)) opened.set(s.id, new core.RemoteMap(s.url)); const m = opened.get(s.id); await m.open(signal); return m; }
const holds = (h, b) => b[0] >= h.bounds[0] && b[1] >= h.bounds[1] && b[2] <= h.bounds[2] && b[3] <= h.bounds[3];

// The map files whose rectangle the area touches. The area may reach beyond them (out to sea, or across the line between two files):
// every tile comes from whichever file has it.
async function touched(bounds, signal) {
  const list = [];
  for (const s of SOURCES) {
    if (only && s.id !== only) continue;
    const m = await source(s, signal), h = m.header.bounds;
    if (bounds[0] < h[2] && bounds[2] > h[0] && bounds[1] < h[3] && bounds[3] > h[1]) list.push({ s, m });
  }
  return list;
}
const MB = n => n >= 1e9 ? (n / 1e9).toFixed(2) + ' GB' : n >= 10e6 ? Math.round(n / 1e6) + ' MB' : (n / 1e6).toFixed(1) + ' MB';

async function check() {
  if (!closed() || busy) return;
  forget();
  const r = ring(), bounds = core.ringBounds(r);
  if (core.ringCrossesItself(r)) return say('size', 'bad', 'The outline crosses itself. Move a corner so it does not.');
  if (bounds[0] < -180 || bounds[2] > 180 || bounds[2] - bounds[0] > 180) return say('size', 'bad', 'An area across the 180° line is not supported.');
  busy = new AbortController(); redraw(); say('size', '', 'Working out the size...');
  try {
    const none = '<b>There is no map for this area here.</b> There are maps for the United States, Alaska, Hawaii and Europe. For the rest of the world, see the <a href="https://github.com/radiohound/lora-aprs-pager/blob/main/docs/map-files.md" target="_blank" rel="noopener">map instructions</a>.';
    const tooMany = `<b>That area is too large:</b> it would be more than the ${MOST_FILES} map files the pager reads. Draw a smaller one, or a narrower strip along your route.`;
    const list = await touched(bounds, busy.signal);
    if (!list.length) return say('size', 'bad', none);
    const maps = list.map(l => l.m);
    // how big could it be? (zoom 10 tiles hold 256 close-up tiles each; counting them is quick)
    let rough;
    try { rough = core.coverZoom(r, core.SPLIT_Z, MOST_FILES * limits.mostTiles / 256 * 2).size * 256; }
    catch (e) { if (e.message === 'too-big') return say('size', 'bad', tooMany); throw e; }
    let one = null;
    if (rough <= limits.mostTiles) {                       // small enough to try as one file
      const tiles = core.coverTiles(r, core.MAX_ZOOM, limits.mostTiles * 2);
      const { found, used } = await core.gather(maps, tiles, busy.signal, (k, a, n) => say('size', '', `Working out the size... ${list[k].s.label}: ${a} of ${n}`));
      if (!found.length) return say('size', 'bad', none);
      const size = core.plan(found).dataBytes + found.length * 4;
      if (size <= limits.most) one = { found, used, size, close: found.filter(t => t.z === core.MAX_ZOOM).length, closeWanted: tiles.filter(t => t.z === core.MAX_ZOOM).length };
    }
    let html, share;
    if (one) {
      if (!one.close) return say('size', 'bad', 'There is no map data in this area.');
      checked = { ring: r, bounds, maps, found: one.found, size: one.size, used: one.used.map(k => list[k].s) };
      const names = checked.used.map(x => x.label);
      html = `<span class="big">about ${MB(one.size)}</span><br>one file, from the ${names.join(' and ')} ${names.length > 1 ? 'maps' : 'map'}`;
      share = one.close / one.closeWanted;
    } else {
      let planned;
      try { planned = await core.planPieces(maps, r, { signal: busy.signal, ...limits, mostPieces: MOST_FILES, progress: (n, bytes) => say('size', '', `Working out the pieces... ${n} so far, ${MB(bytes)}`) }); }
      catch (e) { if (e.message === 'too-many') return say('size', 'bad', tooMany); throw e; }
      if (!planned.pieces.length) return say('size', 'bad', 'There is no map data in this area.');
      checked = { ring: r, bounds, maps, pieces: planned.pieces, size: planned.bytes, used: list.map(l => l.s) };
      html = `<span class="big">about ${MB(planned.bytes)}</span><br>in <b>${planned.pieces.length} pieces</b> (the largest ${MB(Math.max(...planned.pieces.map(p => p.size)))}), made automatically. The card needs that much free space.`;
      share = planned.close / planned.closeWanted;
    }
    remember();
    $('size').replaceChildren(box('good', html));
    if (share < 0.98) $('size').append(box('warn', `About ${Math.round(100 * share)}% of your area has close-up map data. The rest (open sea, or outside the areas the map files cover) is left out.`));
    if (checked.size > LARGE_BYTES) $('size').append(box('warn', checked.size > 2e9 ? '<b>This is a very large download.</b> It can take a long time: keep this page open and the computer awake. If it is interrupted, save again and it carries on.' : 'This is a large download. Keep this page open until it finishes.'));
    if (checked.pieces) $('size').append(box(window.showDirectoryPicker ? '' : 'bad', window.showDirectoryPicker ? 'An area this large can only be saved straight to the card (<b>Save to SD card</b>).' : '<b>This browser cannot save an area this large.</b> Use Chrome or Edge on a computer, or draw a smaller area.'));
  } catch (e) {
    say('size', e.message === 'stopped' ? 'warn' : 'bad', e.message === 'stopped' ? 'Stopped.' : e.message);
  } finally { busy = null; redraw(); }
}
$('check').onclick = check;
$('stop').onclick = () => busy?.abort();

// ---- saving ------------------------------------------------------------------------------------------------------------------------
const stem = () => $('name').value.toLowerCase().replace(/\.pmtiles$/, '').replace(/[^a-z0-9_-]+/g, '-').replace(/^-+|-+$/g, '') || 'my-area';
const progress = (done, total, extra = '') => { $('bar').value = done / total; say('status', '', `${extra}Downloading: ${MB(done)} of ${MB(total)}`); };
async function make(write, signal) {                       // the single file
  const { found, bounds, maps } = checked, first = maps[found[0].src];
  const made = await core.layout(found, { bounds, source: first.header, metadata: await first.metadata(signal) });
  await core.build(maps, made, write, { signal, progress: (a, n, done, total) => progress(done, total) });
  return made.size;
}
async function run(task) {
  busy = new AbortController(); $('bar').hidden = false; $('bar').value = 0; redraw();
  const hold = e => e.preventDefault(); addEventListener('beforeunload', hold);
  try { await task(busy.signal); }
  catch (e) {
    const carry = e.kept ? ` <b>${e.kept} of ${e.of} pieces are on the card.</b> Save to the card again with the same shape and name, and it carries on from there.` : '';
    say('status', e.message === 'stopped' ? 'warn' : 'bad', (e.message === 'stopped' ? 'Stopped. The map is not complete.' : `<b>The map was not saved completely.</b> ${e.message}`) + carry);
  } finally { removeEventListener('beforeunload', hold); busy = null; $('bar').hidden = true; redraw(); }
}
const exists = async (dir, name, kind = 'getFileHandle') => { try { await dir[kind](name); return true; } catch (e) { if (e.name === 'NotFoundError') return false; throw e; } };
const mapFiles = async dir => { const out = []; for await (const n of dir.keys()) if (n.endsWith('.pmtiles') && !n.startsWith('.')) out.push(n); return out; };
// Is the file on the card this piece, whole? (The browser puts a file in place only when it is complete; the size and the start, which holds
// where every tile is, settle that it is the same piece.)
async function already(base, name, made) {
  try {
    const f = await (await base.getFileHandle(name)).getFile();
    if (f.size !== made.size) return false;
    const want = new Uint8Array(await new Blob(made.head).arrayBuffer()), got = new Uint8Array(await f.slice(0, want.length).arrayBuffer());
    return got.length === want.length && got.every((v, i) => v === want[i]);
  } catch (e) { if (e.name === 'NotFoundError') return false; throw e; }
}
async function writeFile(base, name, fill) {
  const had = await exists(base, name);
  const handle = await base.getFileHandle(name, { create: true });
  const out = await handle.createWritable();                    // the browser writes aside and puts it in place only on close
  try { await fill(bytes => out.write(bytes)); await out.close(); }
  catch (e) { try { await out.abort(); if (!had) await base.removeEntry(name); } catch {} if (e.name === 'QuotaExceededError' || /space/i.test(e.message)) e = new Error('The card seems to be full.'); throw e; }
}

// card: the folder handle of the card's top level. Only ever adds (or, when asked, replaces) its own files in LoRa_Tracker/Vector/base and
// adds to the credits; nothing is deleted.
export async function saveToCard(card, name, signal, ask = text => confirm(text)) {
  name = name.replace(/\.pmtiles$/, '');
  // not a folder on the card, nor a look-alike such as LoRa-Tracker
  if (/^(lora[-_ ]?tracker.*|vector|base|maps)$/i.test(card.name)) throw new Error(`You picked the folder “${card.name}”. Pick the card itself (its top level).`);
  const hadTracker = await exists(card, 'LoRa_Tracker', 'getDirectoryHandle');
  if (!hadTracker && !ask(`“${card.name || 'This folder'}” has no LoRa_Tracker folder yet. If this is the top level of your pager's SD card, press OK and the folders are made. Otherwise press Cancel.`)) throw new Error('stopped');
  const tracker = await card.getDirectoryHandle('LoRa_Tracker', { create: true });
  const vector = await tracker.getDirectoryHandle('Vector', { create: true });
  const base = await vector.getDirectoryHandle('base', { create: true });
  const { pieces } = checked;
  const names = pieces ? pieces.map((_, i) => `${name}-${String(i + 1).padStart(3, '0')}.pmtiles`) : [`${name}.pmtiles`];
  const there = await mapFiles(base), others = there.filter(n => !names.includes(n));
  if (others.length + names.length > MOST_FILES) throw new Error(`The card's Vector/base folder already has ${others.length} other map files. With ${names.length} more it would be over the ${MOST_FILES} the pager reads. Nothing was downloaded.`);
  const stale = others.filter(n => new RegExp(`^${name}(-\\d{3})?\\.pmtiles$`).test(n));
  if (stale.length && !ask(`The card has ${stale.length} older map file(s) named “${name}” that are not part of this area (${stale.slice(0, 3).join(', ')}${stale.length > 3 ? ', ...' : ''}). They are left on the card and the pager will use them too. Carry on?`)) throw new Error('stopped');
  let allowReplace = false, skipped = 0, size = 0;
  const mayReplace = n => { if (!allowReplace && !ask(`The card already has a different map file called ${n}. Replace it (and any others of this name)?`)) throw new Error('stopped'); allowReplace = true; };
  if (!pieces) {
    if (there.includes(names[0])) mayReplace(names[0]);
    await writeFile(base, names[0], write => make(write, signal));
    size = (await (await base.getFileHandle(names[0])).getFile()).size;
  } else {
    let done = 0, kept = 0;
    const total = checked.size;
    try {
      for (let i = 0; i < pieces.length; i++) {
        if (signal.aborted) throw new Error('stopped');
        say('status', '', `Piece ${i + 1} of ${pieces.length}...`);
        for (const m of checked.maps) if (m.leaves.size > 400) m.leaves.clear();      // the tile lists of places already done
        const { made } = await core.makePiece(checked.maps, checked.ring, checked.bounds, pieces[i].box, signal);
        if (await already(base, names[i], made)) skipped++;
        else {
          if (there.includes(names[i])) mayReplace(names[i]);
          await writeFile(base, names[i], write => core.build(checked.maps, made, write, { signal, progress: (a, n, d) => progress(done + d, total, `Piece ${i + 1} of ${pieces.length}. `) }));
        }
        done += made.size; size += made.size; kept = i + 1; progress(done, total, `Piece ${i + 1} of ${pieces.length}. `);
      }
    } catch (e) { e.kept = kept; e.of = pieces.length; throw e; }
  }
  // credits: added to, never replaced
  const credits = await vector.getFileHandle('credits.txt', { create: true });
  const old = await (await credits.getFile()).text();
  if (!old.includes('Base map: Protomaps')) {
    const w = await credits.createWritable();
    await w.write(old + (old && !old.endsWith('\n') ? '\n' : '') + (old ? '\n' : '') + CREDITS); await w.close();
  }
  const raster = await exists(tracker, 'Maps', 'getDirectoryHandle');
  return { size, files: names.length, skipped, others: others.length, raster };
}

if (!window.showDirectoryPicker) {
  $('toCard').hidden = true;
  $('cardNote').textContent = 'This browser cannot write to a card. Use Chrome or Edge on a computer for that, or download the file and copy it yourself (smaller areas only).';
} else $('cardNote').textContent = 'Save to SD card asks you to pick the card. It only adds the map and its credits.';

$('toCard').onclick = async () => {
  let card;
  try { card = await showDirectoryPicker({ mode: 'readwrite' }); } catch { return; }
  const name = stem(); remember();
  await run(async signal => {
    const r = await saveToCard(card, name, signal);
    say('status', 'good', `<b>Saved to the card:</b> ${r.files === 1 ? `LoRa_Tracker/Vector/base/${name}.pmtiles` : `${r.files} pieces in LoRa_Tracker/Vector/base/`}, ${MB(r.size)}.`
      + (r.skipped ? ` ${r.skipped} were already there.` : '') + ' Eject the card safely before removing it, and switch the pager off and on after putting it in.'
      + (r.others ? ` The card also has ${r.others} other map file(s) there, which the pager uses too.` : '')
      + (r.raster ? ' This card also has picture maps: the pager shows those first at zooms 6 to 14.' : ''));
  });
};
function offer(blob, name) {
  const a = document.createElement('a'); a.href = URL.createObjectURL(blob); a.download = name; document.body.append(a); a.click(); a.remove();
  setTimeout(() => URL.revokeObjectURL(a.href), 60000);
}
export async function makeBlob(signal) { const parts = []; await make(async b => parts.push(b), signal); return new Blob(parts); }
$('download').onclick = () => run(async signal => {
  const name = stem() + '.pmtiles';
  offer(await makeBlob(signal), name);
  say('status', 'good', `<b>Downloaded ${name}.</b> Copy it to your card, into the folder <b>LoRa_Tracker/Vector/base/</b> (make the folders if they are not there). <button id="getCredits">Download the credits</button> Save that as <b>LoRa_Tracker/Vector/credits.txt</b>; if the card already has that file, add these lines to it instead of replacing it.`);
  $('getCredits').onclick = () => offer(new Blob([CREDITS], { type: 'text/plain' }), 'credits.txt');
});

// A shape given in the address (#shape=lon,lat;...) is drawn and checked: for sharing an area, and for tests. Otherwise the last one checked.
const wanted = /^#shape=([-0-9.,;]+)$/.exec(location.hash);
let last = null; try { last = JSON.parse(localStorage.getItem(MEMORY)); } catch {}
if (wanted) {
  points = wanted[1].split(';').map(x => x.split(',').map(Number)).map(([lon, lat]) => L.latLng(lat, lon));
  redraw(); if (shape) map.fitBounds(shape.getBounds().pad(0.2), { animate: false }); check();
} else if (last?.ring?.length >= 3) {
  points = last.ring.map(([lon, lat]) => L.latLng(lat, lon)); only = last.only || null; $('name').value = last.name || 'my-area';
  redraw(); map.fitBounds(shape.getBounds().pad(0.2), { animate: false });
  say('status', '', 'This is the area you last worked on. Press <b>Check the size</b> to use it again, or <b>Clear</b>.');
}
window.mapmaker = { ready: true, state: () => ({ busy: !!busy, size: checked?.size, pieces: checked?.pieces?.length || (checked ? 1 : 0), source: checked?.used.map(u => u.id).join('+') }),
  saveToCard, makeBlob, check, limits };
redraw();
