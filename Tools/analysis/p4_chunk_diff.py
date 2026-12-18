#!/usr/bin/env python3
"""P4: how large, how long and how often a voice's render differs between two chunkings of the same engine (lanes present vs not).
  p4_chunk_diff.py A.wav B.wav [sr]    (voice soloed, same length)"""
import sys, numpy as np, soundfile as sf
a, b = sf.read(sys.argv[1])[0], sf.read(sys.argv[2])[0]; sr = int(sys.argv[3]) if len(sys.argv) > 3 else 48000
d = (a - b).mean(1) if a.ndim > 1 else a - b; s = a.mean(1) if a.ndim > 1 else a
rms = lambda x: np.sqrt(np.mean(x ** 2) + 1e-30); db = lambda v: 20 * np.log10(v + 1e-30)
act = np.abs(s) > 1e-4                                   # where the voice sounds at all
big = np.abs(d) > 1e-4
first = np.argmax(big) / sr if big.any() else float('nan')
# regions of difference: merge gaps shorter than 50 ms
idx = np.where(big)[0]; reg = []
if len(idx):
    st = idx[0]; pv = idx[0]
    for i in idx[1:]:
        if i - pv > 0.05 * sr: reg.append((st, pv)); st = i
        pv = i
    reg.append((st, pv))
dur = sum(e - s0 + 1 for s0, e in reg) / sr
print(f'{sys.argv[1].split("/")[-1]:24} signal rms {db(rms(s)):6.1f} dBFS | diff rms {db(rms(d)):6.1f} dBFS ({db(rms(d)) - db(rms(s)):+6.1f} dB re signal) | diff peak {db(np.abs(d).max()):6.1f} dBFS'
      f' | first {first:6.2f} s | {len(reg):3d} regions, {dur:5.2f} s of {len(s) / sr:.0f} s ({100 * dur / (len(s) / sr):4.1f}%), longest {max([(e - s0 + 1) / sr for s0, e in reg] + [0]):.2f} s | sounding {100 * act.mean():4.1f}% of the time, of which differing {100 * (big & act).sum() / max(1, act.sum()):4.1f}%')
