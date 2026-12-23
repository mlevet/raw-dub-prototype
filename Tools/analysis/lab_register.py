"""Register-dependent timbre: phrase-level fits of simple mechanisms against the reference stem ladders (H2..H5 re H1 per note), one parameter set per phrase.
   lab_register.py KEY [KEY ...] -> analysis/KEY/register_fit.json"""
import os, sys, json, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from lab_study import *
from scipy.optimize import minimize

NH = 5


def ladders(y, notes_win, sr=SR):
    """per-note H2..H5 re H1 (dB, floored at -60) for notes (t, dur, f0) on audio y (t in s from the start of y)."""
    out = []
    for n in notes_win:
        a = int((n['t'] + .3 * n['dur']) * sr); b = int((n['t'] + .85 * n['dur']) * sr)
        if b - a < int(.05 * sr) or b > len(y): out.append(None); continue
        h = harmonics(bp(y[a:b], sr, 25, 700) if False else y[a:b], sr, n['f0'], NH)
        out.append(np.maximum(h[1:], -60))
    return out


def mech_G(key, mech, p, base):
    """global lab parameters for a mechanism and its parameter vector p (all in natural units)."""
    G = dict(base)
    if mech == 'A': G.update(Weight=p[0], Grit=p[1])
    elif mech == 'B_post': G.update(Weight=p[0], Grit=p[1], lp_post_hz=p[2], lp_k=0.0)
    elif mech == 'B_pre': G.update(Weight=p[0], Grit=p[1], lp_pre_hz=p[2], lp_k=0.0)
    elif mech == 'C_post': G.update(Weight=p[0], Grit=p[1], lp_post_hz=p[2], lp_k=p[3], lp_ref=60.0)
    elif mech == 'C_pre': G.update(Weight=p[0], Grit=p[1], lp_pre_hz=p[2], lp_k=p[3], lp_ref=60.0)
    elif mech == 'D': G.update(Weight=p[0], Grit=p[1], pdW=p[2], pdG=p[3], pd_ref=60.0)
    elif mech == 'E_D+LP': G.update(Weight=p[0], Grit=p[1], pdW=p[2], pdG=p[3], pd_ref=60.0, lp_post_hz=p[4], lp_k=0.0)
    return G


SPEC = {   # mechanism: (start vector, lower, upper)
 'A':      ([.4, .4], [0, 0], [1, 1]),
 'B_post': ([.4, .4, 200.], [0, 0, 60], [1, 1, 1500]),
 'B_pre':  ([.4, .4, 200.], [0, 0, 60], [1, 1, 1500]),
 'C_post': ([.4, .4, 200., .5], [0, 0, 60, 0], [1, 1, 1500, 1.5]),
 'C_pre':  ([.4, .4, 200., .5], [0, 0, 60, 0], [1, 1, 1500, 1.5]),
 'D':      ([.4, .4, .3, .3], [0, 0, -.8, -.8], [1, 1, .8, .8]),
 'E_D+LP': ([.4, .4, .3, .3, 250.], [0, 0, -.8, -.8, 60], [1, 1, .8, .8, 1500]),
}
STARTS = {'D': [[.3, .4, .3, .3], [.3, .4, -.3, .3], [.3, .4, .3, -.3], [.3, .4, -.3, -.3]],
          'E_D+LP': [[.3, .4, .3, .3, 250.], [.3, .4, -.3, .3, 250.], [.3, .4, .3, -.3, 250.], [.3, .4, -.3, -.3, 250.]],
          'C_post': [[.4, .4, 200., .3], [.4, .4, 120., 1.0]], 'C_pre': [[.4, .4, 200., .3], [.4, .4, 120., 1.0]]}


def run(key):
    L, tune, notes, cerr = notes_from(key); ex, dur = ref_excerpt(key, L); ref = ex['bass'][:int(dur * SR)]
    nw = [dict(t=n['t'] - PRE, dur=ln['dur'], f0=n['freq']) for n, ln in zip(notes, L['notes'])]
    keep = [i for i, n in enumerate(nw) if n['dur'] >= .15 and n['t'] >= 0 and n['t'] + n['dur'] < dur - .02]
    nw = [nw[i] for i in keep]
    tref = ladders(ref, nw)
    ok = [i for i, t in enumerate(tref) if t is not None]
    base = base_G(key)
    # timbre not fitted: keep whatever the base has for Fold/Focus/Metal/ratio
    res = {}
    def err_of(y):
        tl = ladders(y, nw); e = []
        for i in ok:
            if tl[i] is None: continue
            e.append(tl[i] - tref[i])
        e = np.array(e); return float(np.sqrt(np.mean(e ** 2))) if len(e) else 99., e
    # production baseline = the TIMBRE of the earlier steady-state fit
    y0 = render(key, notes, dur, base, f'reg_{key}_prod'); e0, E0 = err_of(y0)
    res['production_fit'] = dict(err=e0, params=None)
    print(f'{key}: {len(ok)} notes with ladders; production steady-state timbre: phrase ladder error {e0:.2f} dB')
    for mech, (x0, lo, hi) in SPEC.items():
        best = None; t0 = time.time()
        for start in (STARTS.get(mech) or ([x0, [(l + h) / 2 for l, h in zip(lo, hi)]] if mech != 'A' else [x0])):
            def f(p):
                pp = np.clip(p, lo, hi)
                y = render(key, notes, dur, mech_G(key, mech, pp, base), f'reg_{key}_{mech}')
                return err_of(y)[0] + 1e-3 * np.sum(((np.array(p) - pp) / (np.array(hi) - np.array(lo))) ** 2) * 100
            r = minimize(f, start, method='Nelder-Mead', options=dict(maxiter=90, xatol=1e-3, fatol=1e-3, initial_simplex=None))
            if best is None or r.fun < best.fun: best = r
        pp = np.clip(best.x, lo, hi); y = render(key, notes, dur, mech_G(key, mech, pp, base), f'reg_{key}_{mech}'); e, E = err_of(y)
        # per-harmonic error
        res[mech] = dict(err=e, params=[float(v) for v in pp], per_harmonic=[float(np.sqrt(np.mean(E[:, k] ** 2))) for k in range(NH - 1)], bias=[float(np.mean(E[:, k])) for k in range(NH - 1)])
        print(f'  {mech:7s} err {e:5.2f} dB  params {np.round(pp, 3)}  per-harmonic rms H2..H5 {np.round(res[mech]["per_harmonic"], 1)}  ({time.time() - t0:.0f} s)')
    # oracle: each pitch class its own Weight/Grit (upper bound; not realisable with one parameter set)
    semis = sorted(set(n['semi'] for n in notes))
    tot = []; 
    for s in semis:
        idx = [i for i, n in enumerate(notes) if n['semi'] == s]
        ids_ok = [k for k, i in enumerate(keep) if i in idx and tref[k] is not None]
        if not ids_ok: continue
        def f(p):
            pp = np.clip(p, [0, 0], [1, 1]); G = dict(base, Weight=pp[0], Grit=pp[1])
            y = render(key, notes, dur, G, f'reg_{key}_or'); tl = ladders(y, nw)
            return float(np.mean([np.mean((tl[k] - tref[k]) ** 2) for k in ids_ok if tl[k] is not None]))
        r = minimize(f, [.4, .4], method='Nelder-Mead', options=dict(maxiter=40, xatol=1e-3, fatol=1e-3))
        tot.append((r.fun, len(ids_ok)))
    res['oracle_per_pitch'] = dict(err=float(np.sqrt(sum(a * n for a, n in tot) / sum(n for a, n in tot))))
    print(f'  oracle (own Weight/Grit per pitch class) err {res["oracle_per_pitch"]["err"]:.2f} dB')
    json.dump(res, open(f'{W}/analysis/{key}/register_fit.json', 'w'), indent=1)


if __name__ == '__main__':
    for k in sys.argv[1:]: run(k)
