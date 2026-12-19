#!/usr/bin/env python3
"""Fold/Focus mapping study (A shipped taper, B linear in depth, C audible-change-proportional) + smoothing + step size.  parity_mapstudy.py OUTDIR
Everything is rendered by the real engine (RawDubBassParity) with RAWDUB_BASS_MAPPING / RAWDUB_BASS_SMOOTH_MS in the environment."""
import json, os, subprocess, sys
import numpy as np, soundfile as sf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import parity_lib as P, parity_run as R, parity_metrics as M, parity_sweeps as S
import e6_lib as L
SR = 44100; DUR = 6.0


def run(spec, d, mapping='A', smooth=0.0):
    os.makedirs(d, exist_ok=True)
    json.dump(spec, open(f'{d}/{spec["name"]}.spec.json', 'w'))
    env = dict(os.environ, RAWDUB_BASS_MAPPING=mapping, RAWDUB_BASS_SMOOTH_MS=str(smooth))
    subprocess.run([R.TOOL, f'{d}/{spec["name"]}.spec.json', d], check=True, capture_output=True, env=env)
    y = sf.read(f'{d}/{spec["name"]}.wav')[0][:, 0]
    return y


def sweep_spec(ex, name, step=0.0, interval=0.0, curve=False):
    sp = S.engine_spec(ex, name, 'M0')
    a, b = ex['ramp']
    sp['seconds'] = DUR
    if curve:
        sp['curves'] = [dict(param=ex['param'], points=[[0.0, a], [1.0, b]])]
    else:
        sp['knobTracks'] = [dict(param=ex['param'], points=[[0.0, a], [DUR, b]], step=step, interval=interval)]
    return sp


def resid(x, f0):
    out = []
    for s in np.arange(0.5, 5.2, 0.5):
        a = int(s * SR); N = int(0.6 * SR); seg = x[a:a + N] * np.hanning(N)
        sp = np.abs(np.fft.rfft(seg, 1 << 17)) ** 2; fr = np.fft.rfftfreq(1 << 17, 1 / SR)
        tot = sp[(fr > 20) & (fr < 8000)].sum(); m = (fr > 150) & (fr < 8000)
        near = np.abs(fr - np.round(fr / f0) * f0) < 0.2 * f0
        out.append(10 * np.log10(sp[m & ~near].sum() / tot + 1e-20))
    return float(np.mean(out))


def main():
    out = sys.argv[1] + '/mapping_study'
    for d in ('tmp', 'listen', 'proj', 'plots'):
        os.makedirs(f'{out}/{d}', exist_ok=True)
    L.load_m5(f'{P.BASS_V2}/E2'); A, _ = L.A_ref()
    rep = {}; gap = np.zeros(int(0.7 * SR))
    # ---- 3. zipper: Grit drag, step size x smoothing, mapping-independent (Grit has no taper)
    ex = S.EXPS['grit']; ref = S.experiment(ex, A); zr = {}
    print('inharmonic residual re total (dB, mean over the Grit sweep); experiment', round(resid(ref, ex['f0']), 1))
    for step in (0.01, 0.005, 0.002, 0.001):
        row = {}
        for sm in (0, 1, 2, 5, 10, 20):
            y = run(sweep_spec(ex, f'z_{step}_{sm}', step=step, interval=1 / 60), f'{out}/tmp', 'A', sm)
            row[sm] = round(resid(y, ex['f0']), 1)
        zr[step] = row; print(f'  step {step}: smoothing ms -> residual', row)
    rep['zipper'] = {str(k): v for k, v in zr.items()}
    # DRAW transitions untouched by smoothing: a programmed sharp step on Grit, and a ramp
    base = S.engine_spec(ex, 'sharp', 'M0'); base['curves'] = [dict(param='Grit', points=[[0.0, 0.1], [0.5, 0.1], [0.5005, 0.9], [1.0, 0.9]])]
    y0 = run(base, f'{out}/tmp', 'A', 0); sh = {sm: float(np.abs(run(base, f'{out}/tmp', 'A', sm) - y0).max()) for sm in (1, 5, 20)}
    print('DRAW sharp step (Grit 0.1 -> 0.9 in 3 ms): max |difference| with smoothing 1/5/20 ms vs none:', sh)
    rep['draw_sharp'] = sh
    # a hand step is smoothed: the same step as a knob jump
    hs = S.engine_spec(ex, 'handjump', 'M0'); hs['knobTracks'] = [dict(param='Grit', points=[[0, 0.1], [3.0, 0.1], [3.001, 0.9]])]
    y0 = run(hs, f'{out}/tmp', 'A', 0); print('knob jump smoothed (differs from unsmoothed, as intended):', {sm: float(np.abs(run(hs, f'{out}/tmp', 'A', sm) - y0).max()) for sm in (1, 5)})
    json.dump(rep, open(f'{out}/smooth_study.json', 'w'), indent=1, default=float)


if __name__ == '__main__':
    main()
