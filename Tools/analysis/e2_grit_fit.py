#!/usr/bin/env python3
"""E2 (BASS_ARCHITECTURE_ASSESSMENT section 4.1): refit Weight/Grit against E1 stem targets.

Three Grit mechanisms, one Grit coordinate g in [0,1] each, Weight b free per target:
  A  drive:          y = tanh(k(g) * (sin(phi) + b))                    k = 0.3 .. 32 (log in g)
  B  PD knee:        y = tanh(1.0 * (sin(2*pi*psi(phi, d(g))) + b))     d = 0.5 .. 0.02, k fixed
  C  hybrid path:    g < g1: k rises 0.3 -> k1, d = 0.5 ; g >= g1: k = k1, d falls 0.5 -> dmin
                     (k1, dmin global, chosen once for all targets; one control, drawable)
  C* (reference only) k, d, b all free per target: the best any drive+knee mix could do.
DC removed. Analytic one-cycle spectrum (N = 16384 per cycle), so no aliasing is counted.

Targets: E1 stem medians per pitch group (H2..H40 by number, bands up to 3 kHz by frequency) and, as a
second column, the H2..H5 targets of REFERENCE_MEASUREMENTS (assessment 2.2).
Terms where the stem is < 6 dB above the residue are ceilings: only a model above the value is an error.
Accent is one shared Grit push (delta g) fitted on the groups that have accents.

  e2_grit_fit.py E1DIR OUT_DIR
"""
import json
import sys

import numpy as np

N = 16384
GRID_G = np.linspace(0, 1, 81)
GRID_B = np.linspace(0, 1.5, 46)
HARMS = (2, 3, 4, 5, 6, 8, 10, 15, 20, 30, 40)
BANDS = [(300, 600), (600, 1200), (1200, 2400), (2400, 3000)]
K0, KMAX, DMIN_B = 0.3, 32.0, 0.02

# H2..H5 dB re H1 from assessment 2.2 (None = not given / residue floor)
DOC = {'Babylon': (65.4, [-23, -26, -35, -44]), 'Solomon': (65.4, [-18, -38, None, None]),
       'Mixman': (65.4, [-20, -40, -49, None]), 'Nomadix': (65.4, [-8, -25, -35, None]),
       'TNT': (65.4, [-4.4, -30, -35, None]), 'Salvation': (65.4, [-53.9, -35.1, None, None])}


def warp(phi, d):
    psi = np.where(phi < d, phi / (2 * d), 0.5 + (phi - d) / (2 * (1 - d)))
    return psi


def spec(opt, g, b, k1=8.0, dmin=0.1, free=None):
    """complex first harmonics c_1..c_N/2 of one cycle, for arrays g, b (same shape)."""
    phi = (np.arange(N) / N)[None, :]
    g = np.asarray(g, float)[:, None]
    b = np.asarray(b, float)[:, None]
    if opt == 'A':
        k, d = K0 * (KMAX / K0) ** g, 0.5
    elif opt == 'B':
        k, d = 1.0, 0.5 - (0.5 - DMIN_B) * g
    elif opt == 'C':
        g1 = 0.5
        gl, gu = np.minimum(g, g1) / g1, np.maximum(g - g1, 0) / (1 - g1)
        k, d = K0 * (k1 / K0) ** gl, 0.5 - (0.5 - dmin) * gu
    else:  # 'C*': g carries k (log), free = d
        k, d = K0 * (KMAX / K0) ** g, free[:, None]
    x = np.sin(2 * np.pi * warp(phi, d))
    y = np.tanh(k * (x + b))
    y = y - y.mean(1, keepdims=True)
    return np.fft.rfft(y, axis=1)[:, 1:N // 2] / (N / 2)


def features(C, f0):
    """(harm dB re H1 for HARMS, band dB re H1 power) per row."""
    a = np.abs(C) + 1e-14
    h = 20 * np.log10(a[:, [n - 1 for n in HARMS]] / a[:, :1])
    n = np.arange(1, a.shape[1] + 1)
    bd = []
    for lo, hi in BANDS:
        m = (n * f0 >= lo) & (n * f0 < hi)
        bd.append(10 * np.log10((a[:, m] ** 2).sum(1) / a[:, 0] ** 2 + 1e-20))
    return h, np.stack(bd, 1)


def batch(opt, gs, bs, f0, **kw):
    H, B = [], []
    for i in range(0, len(gs), 400):
        extra = dict(kw)
        if 'free' in extra:
            extra['free'] = extra['free'][i:i + 400]
        h, b = features(spec(opt, gs[i:i + 400], bs[i:i + 400], **extra), f0)
        H.append(h)
        B.append(b)
    return np.vstack(H), np.vstack(B)


def err(model, tgt, ceil):
    """per-term error; ceilings only count when the model is above them. NaN target = ignored."""
    e = np.where(ceil, np.maximum(model - tgt, 0), model - tgt)
    return np.where(np.isnan(tgt), 0.0, e), ~np.isnan(tgt)


def load_group(path, midi, accent):
    d = json.load(open(path))
    notes = [n for n in d['notes'] if abs(69 + 12 * np.log2(n['f0'] / 440) - midi) < 0.5 and n['accent'] == accent]
    f0 = float(np.median([n['f0'] for n in notes]))
    th, ch, tb, cb = [], [], [], []
    for h in HARMS:
        v = [n['harm'][str(h)] for n in notes if str(h) in n['harm']]
        r = [n['residue_harm'][str(h)] for n in notes if str(h) in n['residue_harm']]
        if v:
            m, rr = np.median(v), np.median(r)
            th.append(m)
            ch.append(m - rr < 6)
        else:
            th.append(np.nan)
            ch.append(False)
    for lo, hi in BANDS:
        k = f'{lo}-{hi}'
        v = [n['bands'][k] for n in notes if k in n['bands']]
        r = [n['residue_bands'][k] for n in notes if k in n['residue_bands']]
        m, rr = np.median(v), np.median(r)
        tb.append(m)
        cb.append(m - rr < 6)
    return dict(f0=f0, n=len(notes), th=np.array(th), ch=np.array(ch), tb=np.array(tb), cb=np.array(cb))


def group_loss(H, B, grp):
    eh, mh = err(H, grp['th'][None], grp['ch'][None])
    eb, mb = err(B, grp['tb'][None], grp['cb'][None])
    cnt = mh.sum() + mb.sum()
    tot = np.sqrt(((eh ** 2).sum(1) + (eb ** 2).sum(1)) / cnt)
    return tot, np.sqrt((eh ** 2).sum(1) / mh.sum()), np.sqrt((eb ** 2).sum(1) / mb.sum())


def doc_loss(H, grp):
    idx = {2: 0, 3: 1, 4: 2, 5: 3}
    e = []
    for i, t in enumerate(grp[1]):
        if t is not None:
            e.append(H[:, i] - t)
    return np.sqrt((np.array(e) ** 2).mean(0))


def main():
    e1, out = sys.argv[1], sys.argv[2]
    GG, BB = np.meshgrid(GRID_G, GRID_B, indexing='ij')
    gs, bs = GG.ravel(), BB.ravel()
    stems = {'Babylon C2': (f'{e1}/babylon.json', 36), 'Nomadix E1': (f'{e1}/nomadix.json', 28)}
    G = {k: dict(norm=load_group(p, m, False), acc=load_group(p, m, True)) for k, (p, m) in stems.items()}
    for k, v in G.items():
        print(f'{k}: normal n={v["norm"]["n"]} f0={v["norm"]["f0"]:.1f}  accent n={v["acc"]["n"]}')
    res = {}

    def fit_stem(opt, **kw):
        tot, per = 0.0, {}
        for name, v in G.items():
            Hn, Bn = batch(opt, gs, bs, v['norm']['f0'], **kw)
            L, Lh, Lb = group_loss(Hn, Bn, v['norm'])
            i = int(np.argmin(L))
            per[name] = dict(g=float(gs[i]), b=float(bs[i]), err=float(L[i]), err_harm=float(Lh[i]), err_band=float(Lb[i]))
            tot += L[i] ** 2
        return np.sqrt(tot / len(G)), per

    for opt in ('A', 'B'):
        t, per = fit_stem(opt)
        res[opt] = dict(total=float(t), stems=per)
    best = None
    for k1 in (2, 4, 8, 16, 32):
        for dmin in (0.03, 0.06, 0.12, 0.25):
            t, per = fit_stem('C', k1=k1, dmin=dmin)
            if best is None or t < best[0]:
                best = (t, per, k1, dmin)
    res['C'] = dict(total=float(best[0]), stems=best[1], k1=best[2], dmin=best[3])
    # C*: free (k, d, b): coarse grid over d
    cs_best = {}
    for name, v in G.items():
        top = None
        for d in np.linspace(0.04, 0.5, 12):
            Hn, Bn = batch('C*', gs, bs, v['norm']['f0'], free=np.full(len(gs), d))
            L, Lh, Lb = group_loss(Hn, Bn, v['norm'])
            i = int(np.argmin(L))
            if top is None or L[i] < top['err']:
                top = dict(g=float(gs[i]), b=float(bs[i]), d=float(d), err=float(L[i]))
        cs_best[name] = top
    res['C*'] = dict(total=float(np.sqrt(np.mean([c['err'] ** 2 for c in cs_best.values()]))), stems=cs_best)

    # accent: one shared push dg on top of each group's resting g (same b), per option
    for opt in ('A', 'B', 'C'):
        kw = dict(k1=res['C']['k1'], dmin=res['C']['dmin']) if opt == 'C' else {}
        best = None
        for dg in np.linspace(0, 0.6, 61):
            tot, per = 0.0, {}
            for name, v in G.items():
                p = res[opt]['stems'][name]
                gg = np.array([min(1.0, p['g'] + dg)])
                H, B = batch(opt, gg, np.array([p['b']]), v['acc']['f0'], **kw)
                L, Lh, Lb = group_loss(H, B, v['acc'])
                per[name] = dict(err=float(L[0]), err_harm=float(Lh[0]), err_band=float(Lb[0]))
                tot += L[0] ** 2
            if best is None or tot < best[0]:
                best = (tot, float(dg), per)
        res[opt]['accent'] = dict(dg=best[1], total=float(np.sqrt(best[0] / len(G))), stems=best[2])

    # doc column: H2..H5 only, same options (C with the k1/dmin chosen above)
    for opt in ('A', 'B', 'C'):
        kw = dict(k1=res['C']['k1'], dmin=res['C']['dmin']) if opt == 'C' else {}
        H, _ = batch(opt, gs, bs, 65.4, **kw)
        # HARMS[0..3] = H2..H5
        out_doc = {}
        for name, (f0, t) in DOC.items():
            L = doc_loss(H[:, :4], (f0, t))
            i = int(np.argmin(L))
            out_doc[name] = dict(g=float(gs[i]), b=float(bs[i]), err=float(L[i]))
        res[opt]['doc'] = out_doc
        res[opt]['doc_mean'] = float(np.mean([v['err'] for v in out_doc.values()]))
    json.dump(res, open(f'{out}/e2_fit.json', 'w'), indent=1)

    print('\nRESTING FIT, rms dB over H2..H40 + bands <= 3 kHz (ceilings count only above)')
    print(f'{"":12}' + ''.join(f'{o:>10}' for o in ('A', 'B', 'C', 'C*')))
    for name in G:
        print(f'{name:12}' + ''.join(f'{res[o]["stems"][name]["err"]:10.2f}' for o in ('A', 'B', 'C', 'C*')))
    print(f'{"stem total":12}' + ''.join(f'{res[o]["total"]:10.2f}' for o in ('A', 'B', 'C', 'C*')))
    print('  harm / band split  ' + '   '.join(
        f'{o}: ' + ' '.join(f'{res[o]["stems"][n]["err_harm"]:.1f}/{res[o]["stems"][n]["err_band"]:.1f}' for n in G)
        for o in ('A', 'B', 'C')))
    print(f'C path: k1={res["C"]["k1"]}, dmin={res["C"]["dmin"]}')
    for o in ('A', 'B', 'C', 'C*'):
        print(f'  {o} params: ' + '; '.join(f'{n}: g={p["g"]:.2f} b={p["b"]:.2f}' + (f' d={p["d"]:.2f}' if 'd' in p else '')
                                           for n, p in res[o]['stems'].items()))
    print('\nACCENT, one shared push dg')
    for o in ('A', 'B', 'C'):
        a = res[o]['accent']
        print(f'  {o}: dg={a["dg"]:.2f} total={a["total"]:.2f}  ' + ' '.join(f'{n}={v["err"]:.1f}' for n, v in a['stems'].items()))
    print('\nDOC TARGETS (H2..H5 only), rms dB')
    print(f'{"":12}' + ''.join(f'{o:>10}' for o in ('A', 'B', 'C')))
    for name in DOC:
        print(f'{name:12}' + ''.join(f'{res[o]["doc"][name]["err"]:10.2f}' for o in ('A', 'B', 'C')))
    print(f'{"mean":12}' + ''.join(f'{res[o]["doc_mean"]:10.2f}' for o in ('A', 'B', 'C')))


if __name__ == '__main__':
    main()
