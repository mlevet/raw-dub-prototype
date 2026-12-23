#!/usr/bin/env python3
"""Octave/sub-harmonic audit: for each pitch group, level at f/2 and f/3 re f (median, stem and original), notes >= 150 ms.
   Flags groups whose assigned 'fundamental' is really an overtone of a lower component."""
import sys, os, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ref5_lib import *
SEL = {'truth': (60, 200, [42.5, 38.0, 86.4]), 'heights': (60, 200, [46.4, 92.7]), 'warming': (60, 300, [66.4, 78.6, 58.8]),
       'kitachi': (30, 330, [41.2, 55.0, 65.5, 82.0, 110.0, 97.4]), 'highrise': (40, 100, [59.4, 56.1, 37.3, 74.6])}
for k, (t0, t1, fs) in SEL.items():
    N = [n for n in json.load(open(f'{W}/analysis/{k}/notes_full.json'))['notes'] if t0 <= n['t'] < t1 and n['dur'] >= .15]
    ys = {w: load(k, w)[0] for w in ('bass', 'orig')}; sr = load(k, 'bass')[1]
    for f in fs:
        ns = [n for n in N if abs(np.log2(n['f0'] / f)) < .05]
        if len(ns) < 5: continue
        res = {}
        for w, y in ys.items():
            v = []
            for n in ns[:80]:
                a = int((n['t'] + .3 * n['dur']) * sr); e = int((n['t'] + .85 * n['dur']) * sr); seg = y[a:e]
                M = len(seg); nf = 1 << int(np.ceil(np.log2(M * 8))); S = np.abs(np.fft.rfft(seg * np.hanning(M), nf)); F = np.fft.rfftfreq(nf, 1 / sr)
                pk = lambda g: 20 * np.log10(S[(F > g * .94) & (F < g * 1.06)].max() + 1e-9)
                v.append((pk(n['f0'] / 2) - pk(n['f0']), pk(n['f0'] / 3) - pk(n['f0'])))
            res[w] = np.median(v, 0)
        flag = '  <-- sub-octave present: f is an overtone' if res['bass'][0] > -12 else ''
        print('%-9s %6.1f Hz n=%3d  f/2 re f: stem %6.1f orig %6.1f | f/3 re f: stem %6.1f%s' % (k, f, len(ns), res['bass'][0], res['orig'][0], res['bass'][1], flag))
