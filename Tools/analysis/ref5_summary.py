#!/usr/bin/env python3
"""Track-level summary from ref5_analyze notes: grid, pitch vocabulary, durations/gaps, sections, pattern length."""
import sys, os, json, argparse
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ref5_lib import *
from ref5_analyze import analyse


def grid_fit(onsets, lo=55, hi=180):
    """Return best (bpm, subdivision, score) for onsets against grids with 2/3-per-beat..."""
    t = np.asarray(onsets); res = []
    for bpm in np.arange(lo, hi, .05):
        for sub in (2, 3, 4, 6):
            p = 60 / bpm / sub
            ph = (t / p) % 1; ph = np.minimum(ph, 1 - ph)
            # circular concentration after removing a global offset
            z = np.exp(2j * np.pi * (t / p)); R = abs(z.mean())
            res.append((R, bpm, sub))
    res.sort(reverse=True)
    return res[:6]


def main():
    ap = argparse.ArgumentParser(); ap.add_argument('key'); ap.add_argument('--fc', type=float, default=130)
    ap.add_argument('--bpm', type=float, default=None)
    a = ap.parse_args()
    notes, dr, tempo, ref = analyse(a.key, fc=a.fc)
    J = f'{W}/analysis/{a.key}'; os.makedirs(J, exist_ok=True)
    json.dump(dict(notes=notes, drums=dr), open(f'{J}/notes_full.json', 'w'))
    on = np.array([n['t'] for n in notes if n['dur'] > .08])
    kicks = np.array([x[0] for x in dr if x[3] > .3])
    print(f'{a.key}: {len(notes)} notes, {len(kicks)} low-heavy drum onsets, duration {notes[-1]["t"]:.0f}s')
    print('grid fits on bass onsets (R, bpm, subdiv/beat):')
    for r in grid_fit(on)[:5]:
        print('   R=%.3f  %.2f bpm  x%d' % r)
    if len(kicks) > 20:
        print('grid fits on low drum onsets:')
        for r in grid_fit(kicks)[:3]:
            print('   R=%.3f  %.2f bpm  x%d' % r)
    f0 = np.array([n['f0'] for n in notes if n['dur'] > .08])
    names = [n['note'] for n in notes if n['dur'] > .08]
    from collections import Counter
    c = Counter(names)
    print('pitch classes (note: count): ' + ', '.join(f'{k}:{v}' for k, v in sorted(c.items(), key=lambda x: -x[1])[:12]))
    # duration / gap stats
    dur = np.array([n['dur'] for n in notes if n['dur'] > .08])
    ts = np.array([n['t'] for n in notes]); de = np.array([n['dur'] for n in notes])
    gap = ts[1:] - (ts[:-1] + de[:-1])
    print('dur ms pct 10/50/90: %s ; gap ms 10/50/90: %s' % (np.percentile(dur * 1000, [10, 50, 90]).round(), np.percentile(gap * 1000, [10, 50, 90]).round()))
    # sections: per 16 s block, notes/s, median f0, median level, pitch range
    print('blocks of 16 s: notes, median f0, f0 10-90, median dur ms, mean level, H2 med, H3 med')
    T = ts[-1]
    for b0 in np.arange(0, T, 16):
        m = [n for n in notes if b0 <= n['t'] < b0 + 16 and n['dur'] > .08]
        if not m: print('  %4.0f  -' % b0); continue
        print('  %4.0f  %3d  %5.1f  %5.1f-%5.1f  %4.0f  %5.1f  %4.1f %4.1f' % (b0, len(m), np.median([n['f0'] for n in m]), np.percentile([n['f0'] for n in m], 10), np.percentile([n['f0'] for n in m], 90), np.median([n['dur'] for n in m]) * 1000, np.mean([n['lvl'] for n in m]), np.median([n['H'][1] for n in m]), np.median([n['H'][2] for n in m])))
    # pattern length: autocorrelation of the bass low envelope
    b, sr = load(a.key, 'bass'); lo = lp(b, sr, a.fc); e = envdb(lo, sr, 20); e = e[::int(sr * .01)]
    e = e - e.mean(); ac = np.correlate(e[:12000], e[:12000], 'full')[11999:]; ac /= ac[0]
    pk, _ = find_peaks(ac[10:1200], prominence=.05); pk += 10
    top = sorted(pk, key=lambda i: -ac[i])[:8]
    print('envelope autocorr peaks (s, r): ' + ', '.join('%.2f(%.2f)' % (i * .01, ac[i]) for i in sorted(top)))


if __name__ == '__main__':
    main()
