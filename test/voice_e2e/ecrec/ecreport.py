#!/usr/bin/env python3
"""Turns a serial log of the T-Deck/pager (the 'voice: ecrec' lines of a 2400 EC reception) into, per transmission: a WAV file, a CSV of every packet
(signal, how it came in), and one report.html with a signal/loss strip, the numbers and an audio player.
Usage: ecreport.py serial.log outdir [path/to/ecplay]      Run it again on the same growing log whenever you like."""
import sys, os, re, subprocess, html, statistics
log, out = sys.argv[1], sys.argv[2]; play = sys.argv[3] if len(sys.argv) > 3 else os.path.join(os.path.dirname(os.path.abspath(__file__)), 'ecplay')
os.makedirs(out, exist_ok=True)
tx, cur = [], None
for ln in open(log, errors='replace'):
    m = re.match(r'(?:(\d\d:\d\d:\d\d) )?voice: ecrec (\w+)\s*(.*)', ln.strip())
    if not m: continue
    t, kind, rest = m.groups(); a = rest.split()
    if kind == 'begin': cur = dict(time=t or '', n=int(a[1]), frm=a[3] if len(a) > 3 else '', pk={}, blk=[]); 
    elif cur is None: continue
    elif kind == 'pk' and len(a) >= 2: cur['pk'][int(a[0])] = (int(a[1]), float(a[2]) if len(a) > 2 else None, float(a[3]) if len(a) > 3 else None)
    elif kind == 'blk' and len(a) >= 3: cur['blk'].append((int(a[0]), a[1], a[2]))
    elif kind == 'end': tx.append(cur); cur = None
rows = []
for i, t in enumerate(tx, 1):
    name = 'tx%02d' % i; n = t['n']
    with open(f'{out}/{name}.frames', 'w') as f:
        for b, ok, hx in t['blk']: f.write(f'{b} {ok} {hx}\n')
    info = subprocess.run([play, f'{out}/{name}.frames', f'{out}/{name}.wav'], capture_output=True, text=True).stdout.strip()
    st = [t['pk'].get(k, (0, None, None)) for k in range(n)]
    with open(f'{out}/{name}.csv', 'w') as f:
        f.write('packet,how(0 missing 1 good 2 repaired),rssi,snr\n')
        for k, (s, r, q) in enumerate(st): f.write(f'{k},{s},{"" if r is None else r},{"" if q is None else q}\n')
    rs = [r for s, r, q in st if s and r is not None]; lost = sum(1 for s, _, _ in st if s == 0); fixed = sum(1 for s, _, _ in st if s == 2)
    runs, run = [], 0
    for s, _, _ in st:
        if s == 0: run += 1
        elif run: runs.append(run); run = 0
    if run: runs.append(run)
    W, H = 640, 120; sx = W / max(n, 1)
    lo, hi = -125, -30
    ys = lambda r: H - 10 - (min(max(r, lo), hi) - lo) / (hi - lo) * (H - 20)
    svg = [f'<svg viewBox="0 0 {W} {H}" width="100%" role="img" aria-label="signal per packet">']
    for k, (s, r, q) in enumerate(st):
        x = k * sx
        if s == 0: svg.append(f'<rect x="{x:.1f}" y="0" width="{max(sx,1.5):.1f}" height="{H}" fill="#d9534f" opacity=".45"/>')
        elif s == 2: svg.append(f'<rect x="{x:.1f}" y="0" width="{max(sx,1.5):.1f}" height="{H}" fill="#e0a526" opacity=".5"/>')
        if r is not None: svg.append(f'<circle cx="{x+sx/2:.1f}" cy="{ys(r):.1f}" r="1.6" fill="#1c7ea3"/>')
    for g in (-110, -90, -70, -50): svg.append(f'<line x1="0" x2="{W}" y1="{ys(g):.1f}" y2="{ys(g):.1f}" stroke="currentColor" opacity=".18"/><text x="3" y="{ys(g)-2:.1f}" font-size="9" fill="currentColor" opacity=".6">{g} dBm</text>')
    svg.append('</svg>')
    rows.append(f'''<section><h2>{name} <small>{html.escape(t["time"])} from {html.escape(t["frm"])}</small></h2>
<audio controls preload="none" src="{name}.wav"></audio>
<div class="sig">{"".join(svg)}</div>
<p>{n} packets: <b>{n-lost}</b> heard ({n-lost-fixed} clean, {fixed} repaired from damaged), <b>{lost}</b> missing ({100*lost/max(n,1):.1f}%); longest gap {max(runs) if runs else 0} packets.
Signal {"%.0f to %.0f dBm, average %.0f" % (min(rs), max(rs), statistics.mean(rs)) if rs else "n/a"}. Sound: {html.escape(info)}.</p>
<p class="k">Red: a packet that never arrived. Amber: arrived damaged and was repaired. Dots: signal strength of each packet. <a href="{name}.csv">CSV</a></p></section>''')
    print(name, t['time'], f'{n} packets, lost {lost}, repaired {fixed}', f'rssi avg {statistics.mean(rs):.0f}' if rs else '', '|', info)
open(f'{out}/report.html', 'w').write('''<!doctype html><meta charset="utf-8"><title>2400 EC recordings</title><meta name="viewport" content="width=device-width,initial-scale=1">
<style>body{font:15px/1.5 system-ui;max-width:760px;margin:20px auto;padding:0 14px;color:#1d2329;background:#f6f7f8}@media(prefers-color-scheme:dark){body{color:#e6eaee;background:#14181c}}
section{border:1px solid #8884;border-radius:8px;padding:10px 14px;margin:14px 0}h2{margin:0 0 6px;font-size:1.1rem}small{font-weight:normal;opacity:.7}audio{width:100%}.k{opacity:.7;font-size:.85rem}</style>
<h1>2400 EC recordings</h1>''' + '\n'.join(rows) if rows else '<p>No recordings found in the log.</p>')
