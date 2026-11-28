#!/usr/bin/env python3
"""What the gyro costs while asleep, from a power analyser recording of env:gyropower.

Usage: tools/analyze_gyropower.py capture.csv [graph.png]     CSV columns Timestamp(ms),Current(uA), as exported by the Nordic PPK2 software.
       tools/analyze_gyropower.py --selftest
Needs numpy and Pillow. Record from before the test starts until after it has finished. AVERAGES are compared (the gyro's cost includes
short wake-ups, which a median would hide). Each ON block is compared with the mean of the OFF blocks before and after it. A second figure
leaves out 10 ms slices above 40 mA (received packets, the buzz's tail), to show whether such bursts matter.
"""
import sys
import numpy as np
from analyze_powertest import load_bins, find_markers, BIN_MS

BLOCKS, BLOCK_S, MARK_S, SKIP_S, END_S, PER = 7, 180, 6, 20, 2, 1000 // BIN_MS     # KEEP IN STEP WITH src/app/gyropower.h
SPIKE_MA = 40.0


def analyse(m, graph=None, quiet=False):
    marks = find_markers(m)
    want = (MARK_S + BLOCKS * BLOCK_S) * PER
    start = next((a for a in marks if any(abs((b - a) - want) <= 12 * PER for b in marks)), None)
    if start is None:
        sys.exit(f"could not find the start and end markers about {want / PER:.0f} s apart (markers seen at {[round(x / PER) for x in marks]} s). "
                 "Record from before the test starts until after it has finished.")
    t0 = start + MARK_S * PER
    rows = []
    for i in range(BLOCKS):
        seg = m[t0 + (i * BLOCK_S + SKIP_S) * PER: t0 + ((i + 1) * BLOCK_S - END_S) * PER]
        calm = seg[seg < SPIKE_MA]
        rows.append((i % 2 == 1, float(seg.mean()), float(calm.mean()), 100.0 * (seg.size - calm.size) / seg.size))
    out = []
    say = (lambda *a: None) if quiet else print
    say(f"test starts at {start / PER:.0f} s\n\nblock  gyro   average   without bursts   share in bursts   (mA)")
    for i, (on, avg, calm, share) in enumerate(rows):
        say(f"{i + 1:5d}  {'ON ' if on else 'off'}   {avg:7.2f}   {calm:14.2f}   {share:14.2f} %")
    for k, name in ((1, "average"), (2, "without bursts")):
        d = [rows[i][k] - (rows[i - 1][k] + rows[i + 1][k]) / 2 for i in range(1, BLOCKS, 2)]
        off = [r[k] for r in rows if not r[0]]
        say(f"\n{name}: the gyro adds {', '.join(f'{x:+.2f}' for x in d)} mA; mean {np.mean(d):+.2f} mA (the three differ by {max(d) - min(d):.2f}; "
            f"the off blocks differ by {max(off) - min(off):.2f})")
        out.append((float(np.mean(d)), d))
    if graph:
        draw(m, t0, rows, graph)
        say("graph:", graph)
    return out


def draw(m, t0, rows, path):
    from PIL import Image, ImageDraw, ImageFont
    f = ImageFont.load_default(size=16)
    W, H, L, T, B = 1400, 520, 60, 40, 60
    top = max(r[1] for r in rows) * 1.35
    im = Image.new('RGB', (W, H), (255, 255, 255)); g = ImageDraw.Draw(im)
    Y = lambda v: T + (H - T - B) * (1 - min(v, top) / top)
    for v in range(0, int(top) + 1, 2):
        g.line([(L, Y(v)), (W - 10, Y(v))], fill=(232, 232, 232)); g.text((20, Y(v) - 9), str(v), fill=(0, 0, 0), font=f)
    w = (W - 10 - L) / BLOCKS
    for i, r in enumerate(rows):
        x = L + i * w
        g.rectangle([x + 14, Y(r[1]), x + w - 14, Y(0)], fill=(214, 120, 40) if r[0] else (70, 110, 190))
        g.text((x + 28, Y(r[1]) - 22), f'{r[1]:.2f} mA', fill=(0, 0, 0), font=f)
        g.text((x + 28, H - B + 10), 'gyro ON' if r[0] else 'gyro off', fill=(0, 0, 0), font=f)
    g.text((L, 10), 'Average current asleep, each 3 minute block (first 20 s after a change left out)', fill=(0, 0, 0), font=f)
    im.save(path)


def selftest():
    import tempfile, os
    rng = np.random.default_rng(1)
    def mk(level, n): return level + rng.normal(0, 0.4, n)
    parts = [mk(11.0, 30 * PER)]
    def marker(): return np.concatenate([np.concatenate([mk(40, PER), mk(11, PER)]) for _ in range(3)])
    parts.append(marker())
    for i in range(BLOCKS):
        b = mk(11.0 + (1.25 if i % 2 else 0) + 0.03 * i, BLOCK_S * PER)          # a slow drift, which the neighbour comparison cancels
        b[::100] += 3.0                                                          # a short wake each second
        b[50 * PER:50 * PER + 100] = 90 if i == 3 else b[50 * PER:50 * PER + 100]   # a burst in one block
        parts.append(b)
    parts += [marker(), mk(11.0, 30 * PER)]
    m = np.concatenate(parts)
    fd, path = tempfile.mkstemp(suffix='.csv'); os.close(fd)
    with open(path, 'w') as f:                                                    # written like a PPK2 export (1 ms steps here), read by the real loader
        f.write('Timestamp(ms),Current(uA)\n')
        f.write(''.join(f'{k},{v * 1000:.1f}\n' for k, v in enumerate(np.repeat(m, BIN_MS))))
    res = analyse(load_bins(path), quiet=True); os.remove(path)
    calm_mean, calm = res[1]; avg_mean, avg = res[0]
    ok = abs(calm_mean - 1.25) < 0.05 and max(calm) - min(calm) < 0.1 and avg_mean > calm_mean + 0.05
    print('selftest', 'passed' if ok else f'FAILED: {res}')
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    if '--selftest' in sys.argv:
        selftest()
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    analyse(load_bins(sys.argv[1]), sys.argv[2] if len(sys.argv) > 2 else sys.argv[1].rsplit('.', 1)[0] + '-gyro.png')
