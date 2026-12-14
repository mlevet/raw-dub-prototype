#!/usr/bin/env python3
"""Fit RawDub kick params to a reference kick - how the factory presets in
Source/InstrumentPreset.h were found (see SOUND_PLAN.txt, Phase 1).

Renders one hit with RawDubRender per candidate, measures it with the same
kick_features() used on the references, and minimises a weighted distance
with differential evolution. Prints the best params, a feature-by-feature
comparison and the RawDubRender command to listen to it.

  fit_kick.py REF.npy --render build/RawDubRender_artefacts/RawDubRender [--fix tune=57 ...]

REF.npy is an averaged reference hit saved by `rawdub_analysis.py kick FILE
--save-hit REF.npy`. Features past ~90 ms on references still carry bass
residue, so the distance ignores late pitch points and the -30 dB fall.
"""
import argparse
import math
import os
import subprocess
import tempfile

import sys

import numpy as np
import soundfile as sf
from scipy.optimize import differential_evolution

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # sibling module, also under python -I
import rawdub_analysis as ra  # noqa: E402

PRE = int(0.03 * ra.SR)

# (name, low, high) - same names as RawDubRender's kick params
SEARCH_SPACE = [
    ('tune', 40, 80), ('sweep', 0, 36), ('punch', 5, 120), ('attack', 0, 50), ('hold', 0, 300),
    ('decay', 10, 300), ('knockLevel', 0, 1), ('knockTune', 100, 800), ('knockDecay', 5, 100),
    ('click', 0, 1), ('drive', 0, 1), ('asym', 0, 1),
]
# the Phase 3 Machine stage, added with --machine
MACHINE_SPACE = [('bits', 4, 16), ('crush', 2000, 48000)]


def render_hit(render, params):
    with tempfile.TemporaryDirectory() as tmp:
        path = os.path.join(tmp, 'hit.wav')
        args = [render, 'kick', path, '--pattern', 'x', '--loops', '1', '--tail', '0.6']
        args += [f'{k}={v:.6g}' for k, v in params.items()]
        subprocess.run(args, check=True, capture_output=True)
        y, _ = sf.read(path)
    return np.concatenate([np.zeros(PRE), y])


def distance(f, ref):
    d = 0.0
    for lo, hi in ra.KICK_BANDS:
        d += abs(f[f'band{lo}_{hi}_pct'] - ref[f'band{lo}_{hi}_pct']) / 10
    for ms in (3, 15, 25, 40, 60):
        key = f'pitch{ms}_hz'
        if key in f and key in ref:
            d += abs(12 * math.log2(f[key] / ref[key])) / 3
        else:
            d += 5
    for level in (6, 12, 20):
        a, b = f[f'fall{level}_ms'], ref[f'fall{level}_ms']
        d += 5 if math.isnan(a) or math.isnan(b) else abs(math.log(max(a, 1) / max(b, 1))) / math.log(1.3)
    clamp = lambda v, floor: max(v, floor)
    d += abs(clamp(f['knock_db'], -40) - clamp(ref['knock_db'], -40)) / 6
    d += abs(clamp(f['click_db'], -40) - clamp(ref['click_db'], -40)) / 6
    for n in (2, 3):
        d += abs(clamp(f[f'h{n}_db'], -45) - clamp(ref[f'h{n}_db'], -45)) / 6
    d += abs(f['sub_peak_ms'] - ref['sub_peak_ms']) / 10
    return d


class Objective:
    # a class, not a closure, so multiprocessing workers can pickle it
    def __init__(self, render, ref, names, fixed):
        self.render, self.ref, self.names, self.fixed = render, ref, names, fixed

    def params(self, x):
        p = dict(self.fixed)
        p.update(zip(self.names, x))
        return p

    def __call__(self, x):
        try:
            return distance(ra.kick_features(render_hit(self.render, self.params(x)), PRE), self.ref)
        except Exception:
            return 1e6


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('ref')
    ap.add_argument('--render', required=True)
    ap.add_argument('--fix', nargs='*', default=[], help='name=value params held fixed')
    ap.add_argument('--maxiter', type=int, default=40)
    ap.add_argument('--workers', type=int, default=4)
    ap.add_argument('--machine', action='store_true', help='also search Bits / Crush')
    a = ap.parse_args()

    ref = ra.kick_features(np.load(a.ref), PRE)
    fixed = {k: float(v) for k, v in (item.split('=') for item in a.fix)}
    space = [s for s in SEARCH_SPACE + (MACHINE_SPACE if a.machine else []) if s[0] not in fixed]
    obj = Objective(os.path.abspath(a.render), ref, [s[0] for s in space], fixed)
    result = differential_evolution(obj, [(lo, hi) for _, lo, hi in space], maxiter=a.maxiter, popsize=12,
                                    seed=1, tol=1e-6, workers=a.workers, updating='deferred', polish=False)
    best = obj.params(result.x)
    f = ra.kick_features(render_hit(obj.render, best), PRE)
    print(f"distance {result.fun:.2f}")
    print("params:", " ".join(f"{k}={v:.3g}" for k, v in best.items()))
    print(f"{'feature':22s} {'reference':>10s} {'fit':>10s}")
    for key in ref:
        print(f"{key:22s} {ref[key]:10.1f} {f.get(key, float('nan')):10.1f}")


if __name__ == '__main__':
    main()
