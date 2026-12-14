#!/usr/bin/env python3
"""Fit the Snare's Modal engine to an isolated reference snare - how the
snare presets in Source/InstrumentPreset.h were found (SOUND_PLAN.txt,
Phase 6).

Renders one hit with RawDubRender (engine=1, a fixed mode set), measures it
with rawdub_analysis.snare_features() - the numbers the `snare` subcommand
prints - and minimises a weighted distance with differential evolution.

  rawdub_analysis.py snare TRACK --save-hit ref.npy
  fit_snare.py ref.npy --render build/RawDubRender_artefacts/RawDubRender --mode-set 1

Mode sets are Resonator.h's modeSets (0 Wood, 1 Ring, 2 Skin, 3 Block,
4 Bell). Energy below 250 Hz is ignored: on a mix it is mostly bass.
"""
import argparse
import math
import os
import subprocess
import sys
import tempfile

import numpy as np
import soundfile as sf
from scipy.optimize import differential_evolution

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # sibling module, also under python -I
import rawdub_analysis as ra  # noqa: E402

PRE = int(0.02 * ra.SR)
SPACE = [('tune', 100, 2000), ('ring', 5, 1500), ('crack', 0, 1), ('noiseMix', 0, 1), ('decay', 10, 500),
         ('cutoff', 500, 8000), ('resonance', 0, 0.9), ('drive', 0, 1)]
BANDS = [(250, 600), (600, 1500), (1500, 4000), (4000, 10000)]


def render_hit(render, params):
    with tempfile.TemporaryDirectory() as tmp:
        path = os.path.join(tmp, 'hit.wav')
        args = [render, 'snare', path, '--pattern', 'x', '--loops', '1', '--tail', '0.6', *[f'{k}={v:.6g}' for k, v in params.items()]]
        subprocess.run(args, check=True, capture_output=True)
        y, _ = sf.read(path)
    return np.concatenate([np.zeros(PRE), y])


def upper_shares(f):
    total = sum(f[f'band{lo}_{hi}_pct'] for lo, hi in BANDS) + 1e-9
    return np.array([100 * f[f'band{lo}_{hi}_pct'] / total for lo, hi in BANDS])


def distance(f, ref):
    d = np.abs(upper_shares(f) - upper_shares(ref)).sum() / 5
    d += abs(f['flatness'] - ref['flatness']) * 30
    for name in ('body', 'ring', 'crack'):
        a, b = f[f'{name}_fall20_ms'], ref[f'{name}_fall20_ms']
        d += 3 if math.isnan(a) or math.isnan(b) else abs(math.log(max(a, 1) / max(b, 1))) / math.log(1.3)
        d += abs(f[f'{name}_level_db'] - ref[f'{name}_level_db']) / 6
    a, b = f['ring_fall40_ms'], ref['ring_fall40_ms']
    if not math.isnan(b):
        d += 3 if math.isnan(a) else abs(math.log(max(a, 1) / max(b, 1))) / math.log(1.3)
    mine = [hz for hz, _ in f['resonances']] or [1.0]
    for hz, rel in ref['resonances']:
        if rel > -10:
            d += min(abs(12 * math.log2(hz / m)) for m in mine)
    return d


class Objective:
    def __init__(self, render, ref, names, fixed):
        self.render, self.ref, self.names, self.fixed = render, ref, names, fixed

    def params(self, x):
        p = dict(self.fixed)
        p.update(zip(self.names, x))
        return p

    def __call__(self, x):
        try:
            return distance(ra.snare_features(render_hit(self.render, self.params(x)), PRE), self.ref)
        except Exception:
            return 1e6


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('ref')
    ap.add_argument('--render', required=True)
    ap.add_argument('--mode-set', type=int, required=True)
    ap.add_argument('--maxiter', type=int, default=60)
    ap.add_argument('--workers', type=int, default=4)
    a = ap.parse_args()

    ref = ra.snare_features(np.load(a.ref), PRE)
    fixed = {'engine': 1, 'modeSet': a.mode_set}
    obj = Objective(os.path.abspath(a.render), ref, [s[0] for s in SPACE], fixed)
    r = differential_evolution(obj, [(lo, hi) for _, lo, hi in SPACE], maxiter=a.maxiter, popsize=12, seed=1,
                               tol=1e-6, workers=a.workers, updating='deferred', polish=False)
    best = obj.params(r.x)
    f = ra.snare_features(render_hit(obj.render, best), PRE)
    print(f"distance {r.fun:.2f} | " + " ".join(f"{k}={v:.3g}" for k, v in best.items()))
    print("  resonances ref", ref['resonances'], "\n  resonances fit", f['resonances'])
    print("  upper bands ref", np.round(upper_shares(ref)).tolist(), "fit", np.round(upper_shares(f)).tolist(),
          f"| flatness ref {ref['flatness']:.3f} fit {f['flatness']:.3f}")
    for name in ('body', 'ring', 'crack'):
        print(f"  {name}: -20 dB ref {ref[name + '_fall20_ms']:.0f} fit {f[name + '_fall20_ms']:.0f} ms | level ref {ref[name + '_level_db']:.0f} fit {f[name + '_level_db']:.0f} dB")
    print(f"  ring -40 dB ref {ref['ring_fall40_ms']:.0f} fit {f['ring_fall40_ms']:.0f} ms")


if __name__ == '__main__':
    main()
