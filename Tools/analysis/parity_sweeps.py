#!/usr/bin/env python3
"""Continuous-transformation parity: L3_B0_grit_sweep, L3b_C2_fold_sweep, L4a_B0_focus_VPS_full (E6) through the production engine.
Per experiment, the experiment's corr-lock segment (re-rendered with e6_lib exactly as e6_listen does: same f0, 6 s, same trajectory, 20 ms/200 ms envelope, gain 0.5/A)
against five productions:
  M1 direct       the production voice DSP only, driven with the experiment's INTERNAL trajectory (no UI mapping/envelope/mix/master)
  M2 slider       real engine, the slider moved linearly in UI space 0 -> 1 over 6 s with plain parameter stores every audio block (what the knob does)
  M3 draw         real engine, a 2-point DRAW ramp 0 -> 1 over the 6 s pattern
  M3b draw-fit    real engine, a 16-point DRAW curve fitted to the experiment's internal trajectory through the inverse taper (the best the UI can draw)
  M4 manual       real engine, a hand-speed drag: slider steps of 0.01 at 60 Hz, linear over 6 s
OUTDIR/sweeps/{proj,wav,plots}, listening files OUTDIR/sweeps/listen/<exp>__matched.wav  (A experiment, then M1,M2,M3,M3b,M4; 0.7 s apart, level-matched)."""
import json, os, subprocess, sys
import numpy as np, soundfile as sf
import matplotlib; matplotlib.use('Agg')
import matplotlib.pyplot as plt
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import parity_lib as P, parity_run as R, parity_metrics as M
import e6_lib as L
SR = L.SR; DUR = 6.0
EXPS = {
    'grit':  dict(name='L3_B0_grit_sweep',        f0=30.87, semi=-6, param='Grit',  key='g', focus='none',     base=dict(g=0.05), ramp=(0.05, 1.0), ui0=dict(Grit=0.05)),
    'fold':  dict(name='L3b_C2_fold_sweep',       f0=65.41, semi=+7, param='Fold',  key='w', focus='none',     base=dict(g=0.5),  ramp=(0.0, 1.0),  ui0=dict(Grit=0.5)),
    'focus': dict(name='L4a_B0_focus_VPS_full',   f0=30.87, semi=-6, param='Focus', key='f', focus='vps_full', base=dict(g=0.4),  ramp=(0.0, 1.0),  ui0=dict(Grit=0.4)),
}
TAB = {'Grit': None, 'Fold': 'kFoldTaper', 'Focus': 'kFocusTaper'}


def env_exp(n):
    e = np.ones(n); na, nr = int(0.02 * SR), int(0.2 * SR)
    e[:na] = 0.5 - 0.5 * np.cos(np.pi * np.arange(na) / na); e[-nr:] *= 0.5 + 0.5 * np.cos(np.pi * np.arange(nr) / nr)
    return e


def internal_of_u(ex, u):
    return u if TAB[ex['param']] is None else P.fwd(TAB[ex['param']], u)


def u_of_internal(ex, v):
    if TAB[ex['param']] is None:
        return v
    return float(np.interp(v, P.TAP[TAB[ex['param']]], np.arange(33) / 32.0))


def fit_curve(ex, npts=16):
    """Douglas-Peucker on u(t) = inverse-taper of the experiment's linear internal ramp -> <= npts points (t, u)."""
    ts = np.linspace(0, DUR, 601)
    a, b = ex['ramp']
    us = np.array([u_of_internal(ex, a + (b - a) * t / DUR) for t in ts])
    keep = [0, len(ts) - 1]
    while len(keep) < npts:
        keep.sort(); worst = (0, None)
        for i0, i1 in zip(keep[:-1], keep[1:]):
            lin = np.interp(ts[i0:i1 + 1], [ts[i0], ts[i1]], [us[i0], us[i1]])
            # error measured in the INTERNAL domain (what is heard)
            err = np.abs(np.array([internal_of_u(ex, x) for x in lin]) - np.array([internal_of_u(ex, x) for x in us[i0:i1 + 1]]))
            j = int(np.argmax(err))
            if err[j] > worst[0]: worst = (err[j], i0 + j)
        if worst[1] is None: break
        keep.append(worst[1])
    keep.sort()
    return [[float(ts[i]), float(us[i])] for i in keep]


def experiment(ex, A):
    n = int(DUR * SR)
    Pm = L.const(n, f0=ex['f0'])
    for k, v in ex['base'].items():
        Pm[k] = np.full(n, v)
    a, b = ex['ramp']
    Pm[ex['key']] = L.ramp(n, a, b, 0.0, DUR)
    y = L.render(Pm, A, lock='corr', comp=True, focus=ex['focus'], nquad=1024)['y']
    return y * env_exp(n) * 0.5 / A


def engine_spec(ex, name, mode):
    a, b = ex['ramp']
    ui = dict(Weight=0.216, Grit=0.4, Fold=0.0, Focus=0.0, Metal=0.0, Instability=0.0, MetalRatio=1.41)
    ui.update(ex['ui0']); ui[ex['param']] = a if mode != 'M3b' else u_of_internal(ex, a)
    params = dict(ui, Length=4000.0, Tune=43.65)
    spec = dict(name=name, bpm=80.0, length=32, seconds=DUR, params=params, notes=[dict(step=0, semi=ex['semi'], accent=False, scale=1.5422108254079407)])
    if mode == 'M2':
        spec['knobTracks'] = [dict(param=ex['param'], points=[[0.0, a], [DUR, b]])]
    elif mode == 'M4':
        spec['knobTracks'] = [dict(param=ex['param'], points=[[0.0, a], [DUR, b]], step=0.002, interval=1 / 60)]
    elif mode == 'M3':
        spec['curves'] = [dict(param=ex['param'], points=[[0.0, a], [1.0, b]])]
    elif mode == 'M3b':
        pts = fit_curve(ex)
        spec['curves'] = [dict(param=ex['param'], points=[[t / DUR, u] for t, u in pts])]
        spec['fit_points'] = pts
    return spec


def run_engine(spec, d):
    os.makedirs(d, exist_ok=True)
    json.dump(spec, open(f'{d}/{spec["name"]}.spec.json', 'w'), indent=1)
    subprocess.run([R.TOOL, f'{d}/{spec["name"]}.spec.json', d], check=True, capture_output=True)
    y = sf.read(f'{d}/{spec["name"]}.wav')[0][:, 0]
    sf.write(f'{d}/{spec["name"]}.wav', y.astype(np.float32), SR, subtype='FLOAT')
    return y


def run_direct(ex, A, d):
    a, b = ex['ramp']
    base = dict(b=0.07, g=0.4, w=0.0, f=0.0, I=0.0, sigma=0.0, R=1.41); base.update(ex['base'])
    spec = dict(name=f'{ex["name"]}__M1_direct', mode='direct', f0=ex['f0'], seconds=DUR, base=base, tracks={ex['key']: [[0.0, a], [DUR, b]]})
    json.dump(spec, open(f'{d}/{spec["name"]}.spec.json', 'w'))
    subprocess.run([R.TOOL, f'{d}/{spec["name"]}.spec.json', d], check=True, capture_output=True)
    y = sf.read(f'{d}/{spec["name"]}.wav')[0]
    y = np.pad(y, (0, int(DUR * SR) - len(y)))[:int(DUR * SR)]
    return y * env_exp(len(y)) * 0.5 / A


# ------------------------------------------------------------------------------------------------------------- analysis
def frames(x, f0, win=0.3, hop=0.1, t0=0.3, t1=5.6, nh=40):
    N = int(win * SR); H = []; C = []; B = []; F1 = []
    edges = [20, 150, 400, 1000, 3000, 8000]
    for s in np.arange(t0, t1 - win, hop):
        a = int(s * SR); seg = x[a:a + N] * np.hanning(N)
        nf = 1 << 17
        sp = np.abs(np.fft.rfft(seg, nf)) ** 2; fr = np.fft.rfftfreq(nf, 1 / SR)
        lv = []
        for k in range(1, nh + 1):
            m = (fr > k * f0 * 0.96) & (fr < k * f0 * 1.04)
            lv.append(10 * np.log10(sp[m].max() + 1e-20) if m.any() else -200)
        H.append(lv)
        m1 = (fr > f0 * 0.9) & (fr < f0 * 1.1); i = np.argmax(np.where(m1, sp, 0))
        l, c, r = np.log(sp[i - 1] + 1e-30), np.log(sp[i] + 1e-30), np.log(sp[i + 1] + 1e-30)
        F1.append(fr[i] + 0.5 * (l - r) / (l - 2 * c + r) * (fr[1] - fr[0]))
        ok = fr < 10000
        C.append(float((fr[ok] * sp[ok]).sum() / sp[ok].sum()))
        B.append([10 * np.log10(sp[(fr >= lo) & (fr < hi)].sum() + 1e-20) for lo, hi in zip(edges[:-1], edges[1:])])
    return np.array(H), np.array(C), np.array(B), np.array(F1)


def compare(ref, y, f0):
    Hr, Cr, Br, Fr = frames(ref, f0); Hy, Cy, By, Fy = frames(y, f0)
    fl = Br.max() - 90.0                                                   # band floor: 90 dB below the loudest band (inaudible), clipped on both sides
    Br, By = np.maximum(Br, fl), np.maximum(By, fl)
    sig = Hr > (Hr.max() - 70)                                            # harmonics within 70 dB of the loudest ladder level
    dH = np.abs(Hy - Hr)[sig]
    per_h = [np.corrcoef(Hr[:, k], Hy[:, k])[0, 1] for k in range(0, 20) if Hr[:, k].std() > 0.5 and Hy[:, k].std() > 0.0]
    return dict(harm_abs_dB=float(dH.mean()), harm_p95_dB=float(np.percentile(dH, 95)), harm_traj_corr=float(np.nanmean(per_h)) if per_h else float('nan'),
                bands_abs_dB=np.round(np.abs(By - Br).mean(0), 2).tolist(), centroid_corr=float(np.corrcoef(Cr, Cy)[0, 1]), centroid_range_oct=[float(np.log2(Cr.max() / Cr.min())), float(np.log2(Cy.max() / Cy.min()))],
                H1_std_dB=[float(Hr[:, 0].std()), float(Hy[:, 0].std())], f1_std_cents=[float(1200 * np.log2(Fr / Fr.mean()).std()), float(1200 * np.log2(Fy / Fy.mean()).std())],
                f1_offset_cents=float(1200 * np.log2(Fy.mean() / Fr.mean()))), (Hr, Hy, Cr, Cy, Br, By)


def main():
    out = sys.argv[1] + '/sweeps'
    for d in ('proj', 'wav', 'plots', 'listen', 'tmp'):
        os.makedirs(f'{out}/{d}', exist_ok=True)
    L.load_m5(f'{P.BASS_V2}/E2'); A, _ = L.A_ref()
    report = {}
    for key, ex in EXPS.items():
        ref = experiment(ex, A)
        pub = sf.read(f'{P.BASS_V2}/E6/wav/{ex["name"]}.wav')[0]
        seg = pub[2 * int(6.5 * SR): 2 * int(6.5 * SR) + len(ref)]
        k = np.dot(seg, ref) / np.dot(ref, ref)
        print(f'{key}: re-render vs published corr segment: correlation {np.corrcoef(seg, ref)[0, 1]:.5f}, scale {20 * np.log10(abs(k)):+.2f} dB')
        sf.write(f'{out}/wav/{ex["name"]}__A_experiment_corr.wav', ref.astype(np.float32), SR, subtype='FLOAT')
        prods = {'M1_direct': run_direct(ex, A, f'{out}/tmp')}
        for mode, nm in (('M2', 'M2_slider_linear'), ('M3', 'M3_draw_ramp'), ('M3b', 'M3b_draw_fit16'), ('M4', 'M4_manual_60Hz_step0.002')):
            sp = engine_spec(ex, f'{ex["name"]}__{nm}', mode)
            y = run_engine(sp, f'{out}/tmp'); y = y[:int(DUR * SR)]
            prods[nm] = y
            os.replace(f'{out}/tmp/{sp["name"]}.json', f'{out}/proj/{sp["name"]}.json')
        # the starting state for hand movement: held note, slider at its start value
        sp = engine_spec(ex, f'{ex["name"]}__manual_start', 'M0'); run_engine(sp, f'{out}/tmp'); os.replace(f'{out}/tmp/{sp["name"]}.json', f'{out}/proj/{sp["name"]}.json')
        rep = {}; gap = np.zeros(int(0.7 * SR)); parts = [ref]; traces = {}
        for nm, y in prods.items():
            ym = M.match_rms(ref, np.pad(y, (0, len(ref) - len(y)))[:len(ref)] if len(y) < len(ref) else y[:len(ref)]) if False else None
        for nm, y in prods.items():
            y = np.pad(y, (0, max(0, len(ref) - len(y))))[:len(ref)]
            snd = np.abs(ref) > 0.003
            g = np.sqrt(np.mean(ref[int(0.3 * SR):int(5.6 * SR)] ** 2) / np.mean(y[int(0.3 * SR):int(5.6 * SR)] ** 2))
            ym = y * g
            r, tr = compare(ref, ym, ex['f0'] * (2 ** 0 if True else 1))
            r['gain_to_match_dB'] = float(20 * np.log10(g)); r['peak_raw_dBFS'] = float(20 * np.log10(np.abs(y).max()))
            rep[nm] = r; traces[nm] = tr
            fade = np.ones(len(ym)); nr = int(0.2 * SR); fade[-nr:] = 0.5 + 0.5 * np.cos(np.pi * np.arange(nr) / nr)
            parts += [gap, ym * fade]
            print(f'{key:5s} {nm:26s} harm |d| {r["harm_abs_dB"]:5.1f} dB (p95 {r["harm_p95_dB"]:5.1f}) traj corr {r["harm_traj_corr"]:.2f} | bands |d| {r["bands_abs_dB"]} | centroid corr {r["centroid_corr"]:.2f} range oct {r["centroid_range_oct"][0]:.1f}/{r["centroid_range_oct"][1]:.1f} | H1 std {r["H1_std_dB"][0]:.2f}/{r["H1_std_dB"][1]:.2f} dB | f1 {r["f1_offset_cents"]:+.1f} c, std {r["f1_std_cents"][0]:.1f}/{r["f1_std_cents"][1]:.1f} c | gain {r["gain_to_match_dB"]:+.1f}')
        z = np.concatenate(parts); z *= 0.89 / np.abs(z).max()
        sf.write(f'{out}/listen/{ex["name"]}__A_experiment__then_M1_M2_M3_M3b_M4__matched.wav', z.astype(np.float32), SR, subtype='PCM_24')
        report[key] = dict(methods=rep, fit_points=engine_spec(ex, 'x', 'M3b').get('fit_points'))
        # plot
        fig, ax = plt.subplots(1, 3, figsize=(16, 3.8)); t = np.arange(len(traces['M3_draw_ramp'][2])) * 0.1 + 0.3 + 0.15
        Hr, _, Cr, _, Br, _ = traces['M3_draw_ramp']
        ax[0].plot(t, Cr, 'k', lw=2, label='experiment')
        for nm, tr in traces.items(): ax[0].plot(t, tr[3], label=nm, lw=1)
        ax[0].set_title(f'{ex["name"]} centroid (Hz)'); ax[0].legend(fontsize=6); ax[0].set_yscale('log')
        ax[1].plot(t, Hr[:, 0], 'k', lw=2)
        for nm, tr in traces.items(): ax[1].plot(t, tr[1][:, 0], lw=1)
        ax[1].set_title('H1 level (dB)')
        ax[2].plot(t, Br[:, 3], 'k', lw=2)
        for nm, tr in traces.items(): ax[2].plot(t, tr[5][:, 3], lw=1)
        ax[2].set_title('1-3 kHz energy (dB)')
        fig.tight_layout(); fig.savefig(f'{out}/plots/{ex["name"]}.png', dpi=80); plt.close(fig)
    json.dump(report, open(f'{out}/sweeps_report.json', 'w'), indent=1)


if __name__ == '__main__':
    main()
