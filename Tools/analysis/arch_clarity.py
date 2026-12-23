"""Melodic clarity on octave dialogue: octave/harmonic balance in the steady part, and carry-over of the previous note's fundamental into the next note. Experimental [X]."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np, soundfile as sf
from arch_fit import PRE, SR
from arch_phrases import PhraseTarget
BASE = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison'); T = PhraseTarget(4)
def lvl(seg, f):  # level of the spectral line nearest f (dB), Hann window, +-3 % search
    w = np.hanning(len(seg)); N = 1 << int(np.ceil(np.log2(len(seg))) + 2); S = np.abs(np.fft.rfft(seg * w, N)); fr = np.fft.rfftfreq(N, 1 / SR); m = np.abs(fr - f) < .03 * f
    return 20 * np.log10(S[m].max() + 1e-12)
def measure(y):
    ns = [n for n in T.notes if n['gate'] >= .15]; r = dict(h2=[], h3=[], carry=[], other=[])
    for i, nt in enumerate(ns):
        t0 = nt['t'] - PRE; f0 = nt['freq']; a = int((t0 + .12) * SR); b = int((t0 + nt['gate']) * SR); seg = y[a:b]
        if len(seg) < 2000: continue
        h1 = lvl(seg, f0); r['h2'].append(lvl(seg, 2 * f0) - h1); r['h3'].append(lvl(seg, 3 * f0) - h1)
        if i > 0:
            pf = ns[i - 1]['freq']
            if abs(pf - f0) > 3:  # previous note's fundamental still sounding in the first 40-160 ms of this note
                e = y[int((t0 + .04) * SR):int((t0 + .16) * SR)]; r['carry'].append(lvl(e, pf) - lvl(e, f0))
        # energy at the other notes' fundamentals/octaves inside this note's steady part
        others = {n['freq'] for n in ns if abs(n['freq'] - f0) > 3}; r['other'].append(max(lvl(seg, f) for f in others) - h1)
    return {k: float(np.mean(v)) if v else float('nan') for k, v in r.items()}
if __name__ == '__main__':
    print('notes', [(round(n['freq'], 1), round(n['t'] - PRE, 2), round(n['gate'], 2)) for n in T.notes])
    print(f'{"":6}{"H2-H1":>8}{"H3-H1":>8}{"carry-over":>12}{"other f0":>10}   (dB; carry-over = previous note f0 minus current f0 in the first 160 ms)')
    for tag, dirn, names in (('test5', 'wide_test', 'DCG'), ('test6', 'variants_test', ['D0', 'D1', 'D2', 'D3', 'D4', 'C'])):
        for a in names:
            y = sf.read(f'{BASE}/individual_renders/{dirn}/phrase4_{a}_matched.wav')[0]; m = measure(y); print(f'{tag}:{a:3}{m["h2"]:8.1f}{m["h3"]:8.1f}{m["carry"]:12.1f}{m["other"]:10.1f}')
