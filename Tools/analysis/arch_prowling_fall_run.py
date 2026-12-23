"""Prowling Lion: F and D with an onset pitch fall (stem: median 1.2 semitones from note start to end). Each note of >= 0.12 s is split into a 50 ms sub-note 1.2 semitones higher and a legato continuation at the base pitch, with a 45 ms glide (lab 'glide' parameter, C-G). Fits F and D (protocol 2) -> fits/prowling_fall.json. Local only."""
import os, sys, json, time, copy
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); argv = sys.argv; sys.argv = argv[:1]
import numpy as np
import arch_prowling_run as M
from arch_fit import *
FALL = 1.2; HI = 2 ** (FALL / 12); SUB = .05
def add_fall(T):
    out = []
    for q in T.notes:
        if q['gate'] >= .12:
            a = dict(q, gate=SUB, freq=q['freq'] * HI); b = dict(q, t=q['t'] + SUB, gate=q['gate'] - SUB, legato=True); out += [a, b]
        else: out.append(q)
    T.notes = out; return T
def main():
    T = add_fall(Target('prowling')); print('notes', len(T.notes), flush=True); res = {}; t0 = time.time(); k = dict(n_rand=40, nm_iters=60)
    for arch in 'FD':
        p, tot, P = fit(arch, T, 2, None, extra={'glide': 45}, **k); res[f'P2_{arch}'] = dict(params={a: float(b) for a, b in p.items()}, score=tot, parts=P)
        print(f'prowling fall P2 {arch}: {tot:.2f} up_rel {P["up_rel_dB"]:+.1f} ladder {P["ladder"]:.1f} ltas {P["ltas"]:.1f} env {P["env"]:.1f} ({time.time()-t0:.0f}s)', flush=True); json.dump(res, open(f'{M.OUTD}/prowling_fall.json', 'w'), indent=1)
    print('done')
if __name__ == '__main__': main()
