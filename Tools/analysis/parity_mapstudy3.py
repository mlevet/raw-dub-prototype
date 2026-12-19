#!/usr/bin/env python3
"""Mapping study part 2: audible change per slider step for A/B/C (model, parity-verified) and the smoothing/step listening files (engine)."""
import json, os, sys
import numpy as np, soundfile as sf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import parity_lib as P, parity_metrics as M, parity_sweeps as S, parity_mapstudy as MS
import e6_lib as L
SR = L.SR
out = sys.argv[1] + '/mapping_study'
L.load_m5(f'{P.BASS_V2}/E2'); A, _ = L.A_ref()
C = json.load(open(f'{sys.argv[1]}/mapping_c.json'))
us129 = np.linspace(0, 1, 129)
MAPS = {'fold': {'A': lambda u: P.fwd('kFoldTaper', u), 'B': lambda u: u, 'C': lambda u: float(np.interp(u, us129, C['w']['table']))},
        'focus': {'A': lambda u: P.fwd('kFocusTaper', u), 'B': lambda u: u, 'C': lambda u: float(np.interp(u, us129, C['f']['table']))}}
n = int(0.5 * SR)
BASES = [dict(f0=43.65, b=0.07, g=0.4), dict(f0=65.41, b=0.07, g=0.8)]


def ladder(base, **kw):
    Pm = L.const(n, **base); [Pm.__setitem__(k, np.full(n, v)) for k, v in kw.items()]
    y = L.render(Pm, A, lock='corr', comp=True, focus='vps_full', os_=4, nquad=256)['y']
    lv, _ = M.harmonic_ladder(y, base['f0'], 0.2, 0.25, 40)
    return np.maximum(lv, -70.0)


res = {}
us = np.round(np.arange(0, 1.0001, 0.01), 2)
def cent(lv):
    p = 10 ** (lv / 10); k = np.arange(1, len(lv) + 1); return float(np.sum(p * k) / np.sum(p))
for key, key_i in (('fold', 'w'), ('focus', 'f')):
    res[key] = {}
    for mp, fn in MAPS[key].items():
        steps, wsteps, csteps = [], [], []
        for base in BASES:
            prev = None
            for u in us:
                lv = ladder(base, **{key_i: float(fn(float(u)))})
                if prev is not None:
                    steps.append(float(np.sqrt(np.mean((lv - prev) ** 2))))
                    p = 10 ** (np.maximum(lv, prev) / 10); wsteps.append(float(np.sqrt(np.sum(p * (lv - prev) ** 2) / np.sum(p))))      # energy-weighted: loud harmonics count more
                    csteps.append(abs(np.log2(cent(lv) / cent(prev))))
                prev = lv
        out_ = {}
        for nm, arr in (('ladder_dB', steps), ('weighted_dB', wsteps), ('centroid_oct', csteps)):
            st = np.array(arr).reshape(len(BASES), -1).mean(0)
            out_[nm] = dict(median=float(np.median(st)), p90=float(np.percentile(st, 90)), max=float(st.max()), by_decile=[round(float(st[i:i + 10].mean()), 3) for i in range(0, 100, 10)])
        res[key][mp] = out_
        w_ = out_['weighted_dB']; c_ = out_['centroid_oct']
        print(f'{key:5s} {mp}: per 0.01 step - weighted dB median {w_["median"]:.2f} p90 {w_["p90"]:.2f} max {w_["max"]:.1f} | centroid oct median {c_["median"]:.3f} p90 {c_["p90"]:.3f} max {c_["max"]:.3f} | weighted by tenth {w_["by_decile"]}', flush=True)
json.dump(res, open(f'{out}/step_resolution.json', 'w'), indent=1)
