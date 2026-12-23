"""Fit all seven architectures to one reference (both protocols) and store results in references/architecture/fits/<key>.json.   arch_run.py KEY [quick]"""
import os, sys, json, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from arch_fit import *
OUTD = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison/measurements/fits'); os.makedirs(OUTD, exist_ok=True)


def fit_E(T, protocol, env_fixed, quick):
    best = []
    for r in E_RATIOS:   # coarse pass over ratios
        p, tot, P = fit('E', T, protocol, env_fixed, n_rand=18 if quick else 30, nm_iters=0 if False else 25, ratio=r, tag=f'r{r:.2f}', n_starts=1)
        best.append((tot, r))
    best.sort(); out = None
    for tot, r in best[:2]:
        p, tot2, P = fit('E', T, protocol, env_fixed, n_rand=30, nm_iters=45 if quick else 70, ratio=r, tag=f'r{r:.2f}b', n_starts=2)
        if out is None or tot2 < out[1]: out = (p, tot2, P)
    return out


def main(key, quick=False):
    T = Target(key); res = {}; t0 = time.time(); k = dict(n_rand=40 if quick else 70, nm_iters=60 if quick else 90)
    def rec(proto, arch, p, tot, P): res[f'P{proto}_{arch}'] = dict(params={a: float(b) for a, b in p.items()}, score=tot, parts=P); print(f'{key} P{proto} {arch}: {tot:.2f} up_rel {P["up_rel_dB"]:+.1f} ladder {P["ladder"]:.1f} ltas {P["ltas"]:.1f} env {P["env"]:.1f} ({time.time()-t0:.0f}s)', flush=True); json.dump(res, open(f'{OUTD}/{key}.json', 'w'), indent=1)
    # Protocol 2: each architecture optimises its own envelope; B adds the register mechanism on top of V2
    pA, tA, PA = fit('A', T, 2, None, **k); rec(2, 'A', pA, tA, PA)
    startB = dict(pA, pdW=0.0, pdG=0.0, lp_post_hz=3000.0, dec_db_s=6.0, rel_ms=100.0)
    pB, tB, PB = fit('B', T, 2, None, start=startB, **k); rec(2, 'B', pB, tB, PB)
    env2 = {a: pB[a] for a in ENV_KEYS}
    for arch in 'CDG':
        p, tot, P = fit(arch, T, 2, None, **k); rec(2, arch, p, tot, P)
    p, tot, P = fit_E(T, 2, None, quick); rec(2, 'E', p, tot, P)
    p, tot, P = fit('F', T, 2, None, **k); rec(2, 'F', p, tot, P)
    # stage 2 for F: free individual partial weights around the tilt solution
    # Protocol 1: identical envelope (B's) for all; timbre-only fits
    envf = {a: pB[a] for a in ENV_KEYS}
    p, tot, P = fit('A', T, 1, envf, **k); rec(1, 'A', p, tot, P)
    pB1, tB1, PB1 = fit('B', T, 1, envf, start=dict(p, pdW=0, pdG=0, lp_post_hz=3000.0), **k); rec(1, 'B', pB1, tB1, PB1)
    for arch in 'CDG':
        p, tot, P = fit(arch, T, 1, envf, **k); rec(1, arch, p, tot, P)
    p, tot, P = fit_E(T, 1, envf, quick); rec(1, 'E', p, tot, P)
    p, tot, P = fit('F', T, 1, envf, **k); rec(1, 'F', p, tot, P)
    print(key, 'done in %.0f s' % (time.time() - t0))


if __name__ == '__main__': main(sys.argv[1], len(sys.argv) > 2)
