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
for key, key_i in (('fold', 'w'), ('focus', 'f')):
    res[key] = {}
    for mp, fn in MAPS[key].items():
        steps = []
        for base in BASES:
            prev = None
            for u in us:
                lv = ladder(base, **{key_i: float(fn(float(u)))})
                if prev is not None: steps.append(float(np.sqrt(np.mean((lv - prev) ** 2))))
                prev = lv
        st = np.array(steps).reshape(len(BASES), -1).mean(0)               # per 0.01 step, averaged over the bases
        res[key][mp] = dict(median=float(np.median(st)), p90=float(np.percentile(st, 90)), max=float(st.max()), dead=int((st < 0.3).sum()), coarse=int((st > 3.0).sum()),
                            by_decile=[round(float(st[i:i + 10].mean()), 2) for i in range(0, 100, 10)])
        r = res[key][mp]
        print(f'{key:5s} {mp}: dB per 0.01 step: median {r["median"]:.2f}, p90 {r["p90"]:.2f}, max {r["max"]:.1f}; steps <0.3 dB (dead): {r["dead"]}, >3 dB (coarse): {r["coarse"]}; by tenth of travel {r["by_decile"]}', flush=True)
json.dump(res, open(f'{out}/step_resolution.json', 'w'), indent=1)

# listening: Grit hand drag, step size x smoothing; and Fold/Focus hand drag under mapping B
gap = np.zeros(int(0.7 * SR)); fade = np.ones(6 * SR); fade[-int(0.2 * SR):] = 0.5 + 0.5 * np.cos(np.pi * np.arange(int(0.2 * SR)) / int(0.2 * SR))
ex = S.EXPS['grit']; ref = S.experiment(ex, A)
parts = [ref]; names = ['experiment']
for step, sm in ((0.01, 0), (0.01, 2), (0.01, 5), (0.002, 0), (0.002, 5), (0.001, 5)):
    y = MS.run(MS.sweep_spec(ex, f'g_{step}_{sm}', step=step, interval=1 / 60), f'{out}/tmp', 'A', sm)[:len(ref)]
    g = np.sqrt(np.mean(ref[int(.3 * SR):int(5.6 * SR)] ** 2) / np.mean(y[int(.3 * SR):int(5.6 * SR)] ** 2)); parts += [gap, y * g * fade]; names.append(f'step{step}_smooth{sm}ms')
z = np.concatenate(parts); z *= 0.89 / np.abs(z).max()
sf.write(f'{out}/listen/L3_B0_grit_sweep__hand_drag__A_experiment__then_{"__".join(names[1:])}.wav', z.astype(np.float32), SR, subtype='PCM_24'); print('grit hand-drag file:', names)
for key in ('fold', 'focus'):
    ex = S.EXPS[key]; ref = S.experiment(ex, A); parts = [ref]; names = ['experiment']
    for step, sm in ((0.01, 0), (0.01, 5), (0.002, 0), (0.002, 5)):
        y = MS.run(MS.sweep_spec(ex, f'{key}_{step}_{sm}', step=step, interval=1 / 60), f'{out}/tmp', 'B', sm)[:len(ref)]
        g = np.sqrt(np.mean(ref[int(.3 * SR):int(5.6 * SR)] ** 2) / np.mean(y[int(.3 * SR):int(5.6 * SR)] ** 2)); parts += [gap, y * g * fade]; names.append(f'step{step}_smooth{sm}ms')
    z = np.concatenate(parts); z *= 0.89 / np.abs(z).max()
    sf.write(f'{out}/listen/{ex["name"]}__mappingB_hand_drag__A_experiment__then_{"__".join(names[1:])}.wav', z.astype(np.float32), SR, subtype='PCM_24')
