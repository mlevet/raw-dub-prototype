#!/usr/bin/env python3
"""P3 gain comparison: renders of the real engine (dry, master tanh(0.9 x)) at voice gain +0/+3/+6 dB. Pre-master signals are recovered exactly with atanh(y)/0.9
(valid below full scale); the kick contribution of a mix is M(all) - M(all - kick), so 'kick line change' compares it with and without the bass, inside a window after each kick hit.
  p3_gain.py GAIN_DIR STAGE_DIR"""
import sys, numpy as np, soundfile as sf
G, S = sys.argv[1:3]; GAINS = [int(x) for x in sys.argv[3:]] or [0, 3, 6]
M = lambda x: np.tanh(0.9 * x)
inv = lambda y: np.arctanh(np.clip(y, -0.999999, 0.999999)) / 0.9
db = lambda v: 20 * np.log10(max(v, 1e-12))
rd = lambda f: sf.read(f)[0][: 40 * 44100]
old = {'Steppers149': 'steppers', 'Rockers96': 'rockers96'}
for nm in ('Steppers149', 'Rockers96', 'Roots76'):
    print(f'== {nm}')
    for g in GAINS:
        a, b, k = (rd(f'{G}/{nm}_g{g}_{t}_dry.wav') for t in ('all', 'bass', 'kick'))
        A, B, K = inv(a), inv(b), inv(k)
        # onsets of the kick: local maxima of |kick| envelope above 50% of the peak, 150 ms apart
        e = np.abs(K).max(1); thr = 0.5 * e.max(); on = []; i = 0
        cand = np.where(e > thr)[0]
        for c in cand:
            if not on or c - on[-1] > int(0.15 * 44100): on.append(int(c))
        ch = []
        for o in on:
            w = slice(o, o + int(0.12 * 44100))
            with_b = M(A[w]) - M(A[w] - K[w]); no_b = M(A[w] - B[w]) - M(A[w] - B[w] - K[w])
            ch.append(db(np.abs(with_b).max()) - db(np.abs(no_b).max()))
        ch = np.array(ch)
        print(f'  gain +{g} dB | pre-master mix peak {db(np.abs(A).max()):+5.1f} dBFS, post-master {db(np.abs(a).max()):+5.1f} | bass pre peak {db(np.abs(B).max()):+5.1f}, rms {db(np.sqrt((B**2).mean())):+5.1f} (post-master solo peak {db(np.abs(b).max()):+5.1f})'
              f' | kick line with bass vs without: median {np.median(ch):+.2f} dB, worst {ch.min():+.2f} dB over {len(ch)} hits')
    if nm in old:
        o = sf.read(f'{S}/{old[nm]}_bass.wav')[0][: 40 * 44100]; print(f'  old bass (post-master solo): peak {db(np.abs(o).max()):+5.1f}, rms {db(np.sqrt((o**2).mean())):+5.1f}')
