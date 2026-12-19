#!/usr/bin/env python3
"""Do the controls move during a held note, and who wins, automation or hand? Grit, one held note (B0), engine only.
A  no movement, Grit 0.1                    B  hand: Grit 0.1 -> 0.9 at 3 s (plain store between blocks)
C  DRAW curve flat at 0.1 + the same hand move   D  DRAW ramp 0.1 -> 1.0 + hand move to 0.0 at 3 s     E  the DRAW ramp alone
Measure: energy 1-8 kHz in 2.0-2.9 s and 3.2-4.1 s (dB re the same note's 20-150 Hz energy)."""
import json, os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import parity_sweeps as S, parity_lib as P
out = sys.argv[1] + '/sweeps'
SR = 44100
base = dict(Weight=0.216, Grit=0.1, Fold=0.0, Focus=0.0, Metal=0.0, Instability=0.0, MetalRatio=1.41, Length=4000.0, Tune=43.65)
step = [dict(param='Grit', points=[[0, 0.1], [3.0, 0.1], [3.001, 0.9]])]
to0 = [dict(param='Grit', points=[[0, 0.1], [3.0, 0.1], [3.001, 0.0]])]
flat = [dict(param='Grit', points=[[0, 0.1], [1, 0.1]])]; ramp = [dict(param='Grit', points=[[0, 0.1], [1, 1.0]])]
cases = dict(A=dict(), B=dict(knobTracks=step), C=dict(curves=flat, knobTracks=step), D=dict(curves=ramp, knobTracks=to0), E=dict(curves=ramp))
res = {}
def hf(y, t0, t1):
    a, b = int(t0 * SR), int(t1 * SR); sp = np.abs(np.fft.rfft(y[a:b] * np.hanning(b - a), 1 << 16)) ** 2; fr = np.fft.rfftfreq(1 << 16, 1 / SR)
    return 10 * np.log10(sp[(fr > 1000) & (fr < 8000)].sum() / sp[(fr > 20) & (fr < 150)].sum() + 1e-20)
ys = {}
for k, extra in cases.items():
    spec = dict(name=f'ctl_{k}', bpm=80.0, length=32, seconds=6.0, params=base, notes=[dict(step=0, semi=-6, accent=False, scale=1.5422108254079407)]); spec.update(extra)
    ys[k] = S.run_engine(spec, f'{out}/tmp')[:6 * SR]
    res[k] = (hf(ys[k], 2.0, 2.9), hf(ys[k], 3.2, 4.1))
    print(k, 'HF/LF before %.1f dB, after the hand move %.1f dB' % res[k])
print('C vs A max |diff|:', float(np.abs(ys['C'] - ys['A']).max()), ' D vs E max |diff|:', float(np.abs(ys['D'] - ys['E']).max()))
