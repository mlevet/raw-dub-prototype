"""Alias / oversampling check (Sheet OSC-BANDLIMIT-001: measure, do not assume). Worst-case bright settings of each architecture at B0, F1, G2.
Residual = render at 8x minus render at 16x (in-band, 20 Hz-20 kHz), in dB re the 16x render RMS; also os=1 and os=2 for reference."""
import os, sys, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from arch_lib import *
from scipy.signal import butter, sosfiltfilt
BRIGHT = {'C': dict(cut=3000, mixC=1, res=.6, famt=0, lockMix=0), 'D': dict(cut=3000, sawMix=1, pw=.1, res=.6, lockMix=0), 'E': dict(ratio=2.76, idx0=8, idxS=4, idxDec=300, lockMix=0),
          'F': dict(a2=-3, a3=-3, a4=-3, a5=-3, a6=-3, a7=-3, a8=-3, ro_hz=3000, lockMix=0), 'G': dict(layDb=-3, cut=3000, layMix=0, hpRatio=1, res=.6, lockMix=0)}
out = {}
for L, P in BRIGHT.items():
    for nm, f in (('B0', 30.87), ('F1', 43.65), ('G2', 98.0)):
        notes = [dict(t=.05, gate=.5, freq=f)]; ys = {}
        for o in (1, 2, 4, 8, 16): ys[o] = run_arch(L, notes, .8, dict(P, atk_ms=3, rel_ms=60), f'al_{L}', o)[0]
        ref = ys[16]; a, b = int(.1 * SR), int(.55 * SR)
        r = {o: 20 * np.log10(np.sqrt(np.mean((ys[o][a:b] - ref[a:b]) ** 2)) / np.sqrt(np.mean(ref[a:b] ** 2)) + 1e-12) for o in (1, 2, 4, 8)}
        out[f'{L}_{nm}'] = r; print(L, nm, ' '.join(f'os{o}: {v:6.1f} dB' for o, v in r.items()))
json.dump(out, open(os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison/measurements/alias.json'), 'w'), indent=1)
