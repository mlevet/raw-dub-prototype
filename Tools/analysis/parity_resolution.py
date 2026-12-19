#!/usr/bin/env python3
"""Slider resolution audit: for each timbre slider, the audible change per UI step. Held note (43.65 Hz) from the python model (parity-checked against the engine),
spectral distance = RMS over H1..H40 of the level difference (dB re H1, harmonics above -70 dB only) between u and u + 0.02 (two UI steps, so the numbers are per 2 steps)."""
import json, os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import parity_lib as P, parity_metrics as M
import e6_lib as L
SR = L.SR
L.load_m5(f'{P.BASS_V2}/E2'); A, _ = L.A_ref()
n = int(0.6 * SR)
BASEUI = dict(Weight=0.216, Grit=0.4, Fold=0.0, Focus=0.0, Metal=0.0, Instability=0.0, MetalRatio=1.41)


def ladder(ui):
    v = dict(b=1.5 * ui['Weight'] ** 2, g=ui['Grit'], w=P.fwd('kFoldTaper', ui['Fold']), f=P.fwd('kFocusTaper', ui['Focus']), I=P.fwd('kMetalTaper', ui['Metal']),
             sig=P.fwd('kInstabTaper', ui['Instability']), R=ui['MetalRatio'])
    Pm = L.const(n, f0=43.65, **v)
    y = L.render(Pm, A, lock='corr', comp=True, focus='vps_full', os_=4, nquad=256)['y']
    lv, _ = M.harmonic_ladder(y, 43.65, 0.25, 0.3, 40)
    return np.maximum(lv, -70.0)


SWEEPS = {'Weight': {}, 'Grit': {}, 'Fold': {}, 'Focus': {}, 'Metal': dict(Fold=0.0), 'Instability': dict(Metal=0.4)}
res = {}
us = np.round(np.arange(0.0, 1.0001, 0.02), 2)
for name, base in SWEEPS.items():
    prev = None; d = []
    for u in us:
        ui = dict(BASEUI); ui.update(base); ui[name] = float(u)
        lv = ladder(ui)
        if prev is not None:
            d.append(float(np.sqrt(np.mean((lv - prev) ** 2))))
        prev = lv
    res[name] = d
    print(f'{name:12s} change per 0.02 (dB rms over the ladder), u from 0: ' + ' '.join(f'{x:4.1f}' for x in d), flush=True)
json.dump(dict(us=us.tolist(), res=res), open(os.path.join(sys.argv[1], 'resolution.json'), 'w'))
