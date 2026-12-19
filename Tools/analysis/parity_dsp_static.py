#!/usr/bin/env python3
"""Bass V2 parity audit, step 3: constant-parameter DSP parity. One held note (Tune 43.65 Hz, 1.6 s) rendered by the production engine with slider
values only, against the python model (corr lock, 8x) at the internal values those sliders map to. Compares the harmonic ladder (H1..H40) and
third-octave spectrum of the steady part, normalised to the fundamental (the gain staging is handled separately)."""
import json, os, subprocess, sys
import numpy as np, soundfile as sf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import parity_lib as P, parity_metrics as M, parity_run as R
import e6_lib as L
SR = L.SR
CONF = {
    'plain':        dict(),
    'fold_.5':      dict(Fold=0.5),
    'fold_1':       dict(Fold=1.0),
    'metal_.5':     dict(Metal=0.5, Fold=0.3),
    'metal_1':      dict(Metal=1.0, Fold=0.6, MetalRatio=2.76),
    'focus_.05':    dict(Focus=0.05),
    'focus_.2':     dict(Focus=0.2),
    'focus_.5':     dict(Focus=0.5),
    'focus_1':      dict(Focus=1.0),
    'focus_.8':     dict(Focus=0.8),
    'focus_.9':     dict(Focus=0.9),
    'focus_.95':    dict(Focus=0.95),
    'focus_.98':    dict(Focus=0.98),
    'grit_.2':      dict(Grit=0.2),
    'grit_.8':      dict(Grit=0.8),
    'weight_.7':    dict(Weight=0.7),
    'instab_.5':    dict(Instability=0.5),
    'all_hi':       dict(Grit=0.8, Fold=0.8, Metal=0.8, Focus=0.6, Instability=0.0, MetalRatio=2.76),
}
DEF = dict(Weight=0.216, Grit=0.4, Fold=0.0, Focus=0.0, Metal=0.0, Instability=0.0, MetalRatio=1.41)


THR = float(os.environ.get('THR', '-60'))


def internal(ui):
    return dict(b=1.5 * ui['Weight'] ** 2, g=ui['Grit'], w=P.fwd('kFoldTaper', ui['Fold']), f=P.fwd('kFocusTaper', ui['Focus']),
                I=P.fwd('kMetalTaper', ui['Metal']), sig=P.fwd('kInstabTaper', ui['Instability']), R=ui['MetalRatio'])


def main():
    out = sys.argv[1]
    os.makedirs(f'{out}/static', exist_ok=True)
    L.load_m5(f'{P.BASS_V2}/E2'); A, _ = L.A_ref()
    res = {}
    for name, ch in CONF.items():
        ui = dict(DEF); ui.update(ch)
        spec = dict(name=name, bpm=60.0, length=16, seconds=2.2, params=dict(ui, Length=1600.0), notes=[dict(step=0, semi=0, accent=False)])
        json.dump(spec, open(f'{out}/static/{name}.json', 'w'))
        subprocess.run([R.TOOL, f'{out}/static/{name}.json', f'{out}/static'], check=True, capture_output=True)
        y = sf.read(f'{out}/static/{name}.wav')[0][:, 0]
        v = internal(ui)
        n = int(2.2 * SR)
        Pm = L.const(n, f0=43.65, b=v['b'], g=v['g'], w=v['w'], f=v['f'], I=v['I'], R=v['R'], sig=v['sig'])
        m = L.render(Pm, A, lock='corr', comp=True, focus='vps_full', os_=8, nquad=512)['y']
        # steady window 0.6-1.4 s, harmonic ladders
        lp, a1 = M.harmonic_ladder(y, 43.65, 0.6, 0.8); lm, a2 = M.harmonic_ladder(m, 43.65, 0.6, 0.8)
        d = lp - lm
        sig_ = lm[:40] > THR                       # harmonics the model has above -60 dB re H1 (below that is the noise floor)
        ds = d[:40][sig_]
        fp, pp = M.ltas(y[int(.6 * SR):int(1.4 * SR)], 8192); fm, pm_ = M.ltas(m[int(.6 * SR):int(1.4 * SR)], 8192)
        bd = M.broad_bands(fp, pp) - M.broad_bands(fm, pm_)
        res[name] = dict(h1_db_diff=float(a1 - a2), ladder_max_abs=float(np.abs(ds).max()), ladder_rms=float(np.sqrt(np.mean(ds ** 2))), n_sig=int(sig_.sum()), worst_h=int(np.argmax(np.abs(np.where(sig_, d[:40], 0))) + 1), floor_prod=float(np.sort(lp[:40])[0]), floor_model=float(np.sort(lm[:40])[0]), bands=np.round(bd - bd[1], 2).tolist())
        print(f'{name:10s} H1 prod-model {a1 - a2:+5.2f} dB | ladder diff rms {res[name]["ladder_rms"]:.2f} max {res[name]["ladder_max_abs"]:.2f} dB (H<=40 above -60 dB, n={res[name]["n_sig"]}, worst H{res[name]["worst_h"]}) | bands(shape) {np.round(bd - bd[1], 1)}')
    json.dump(res, open(f'{out}/static_parity.json', 'w'), indent=1)


if __name__ == '__main__':
    main()
