#!/usr/bin/env python3
"""Fit a skank engine's tone to a reference skank's brightness - how the
skank presets in Source/InstrumentPreset.h were found (SOUND_PLAN.txt,
Phase 5).

Renders one chord (open or close voicing) with RawDubRender, measures the
same numbers `rawdub_analysis.py skank` prints - spectral centroid and the
350 Hz-1 kHz / 1-3 kHz / 3-8 kHz energy split - and fits the engine's tone
params with differential evolution.

  fit_skank.py --render build/RawDubRender_artefacts/RawDubRender --tune 261.6 --minor --open \
               --centroid 1375 --split 48 47 5 [--engine 0]
"""
import argparse
import os
import subprocess
import tempfile

import numpy as np
import soundfile as sf
from scipy.optimize import differential_evolution

SPACES = {
    0: [('sawMix', 0, 1), ('cutoff', 500, 12000), ('resonance', 0, 0.7), ('drive', 0, 1)],   # Classic
    2: [('color', 0, 1), ('cutoff', 500, 12000), ('resonance', 0, 0.7), ('drive', 0, 1)],    # FM
    3: [('color', 0, 1), ('cutoff', 500, 12000), ('resonance', 0, 0.7), ('drive', 0, 1)],    # Organ
}


def measure(render, base, params):
    with tempfile.TemporaryDirectory() as tmp:
        path = os.path.join(tmp, 'chord.wav')
        args = [render, 'skank', path, '--pattern', 'x', '--loops', '1', '--tail', '0.5', *base]
        args += [f'{k}={v:.6g}' for k, v in params.items()]
        subprocess.run(args, check=True, capture_output=True)
        y, sr = sf.read(path)
    seg = y[int(0.005 * sr):int(0.1 * sr)]
    X = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), 1 << 15)) ** 2
    f = np.fft.rfftfreq(1 << 15, 1 / sr)
    m = (f >= 350) & (f < 8000)
    centroid = (f[m] * X[m]).sum() / X[m].sum()
    parts = np.array([X[(f >= lo) & (f < hi)].sum() for lo, hi in [(350, 1000), (1000, 3000), (3000, 8000)]])
    return centroid, 100 * parts / parts.sum()


class Objective:
    def __init__(self, render, base, names, centroid, split):
        self.render, self.base, self.names, self.centroid, self.split = render, base, names, centroid, np.array(split)

    def __call__(self, x):
        try:
            c, s = measure(self.render, self.base, dict(zip(self.names, x)))
            return abs(np.log2(c / self.centroid)) * 12 + np.abs(s - self.split).sum() / 5
        except Exception:
            return 1e6


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--render', required=True)
    ap.add_argument('--tune', type=float, required=True)
    ap.add_argument('--minor', action='store_true')
    ap.add_argument('--open', action='store_true')
    ap.add_argument('--engine', type=int, default=0, choices=sorted(SPACES))
    ap.add_argument('--centroid', type=float, required=True)
    ap.add_argument('--split', type=float, nargs=3, required=True, help='percent of energy in 350-1k, 1-3k, 3-8k')
    ap.add_argument('--maxiter', type=int, default=60)
    ap.add_argument('--workers', type=int, default=4)
    a = ap.parse_args()

    base = [f'tune={a.tune}', f'minor={int(a.minor)}', f'open={int(a.open)}', f'engine={a.engine}', 'decay=150']
    space = SPACES[a.engine]
    obj = Objective(os.path.abspath(a.render), base, [s[0] for s in space], a.centroid, a.split)
    r = differential_evolution(obj, [(lo, hi) for _, lo, hi in space], maxiter=a.maxiter, popsize=12, seed=1,
                               tol=1e-6, workers=a.workers, updating='deferred', polish=False)
    best = dict(zip(obj.names, r.x))
    c, s = measure(obj.render, base, best)
    print(f"engine {a.engine} score {r.fun:.2f} | " + " ".join(f"{k}={v:.3g}" for k, v in best.items())
          + f" | centroid {c:.0f} Hz (target {a.centroid:.0f}), split {np.round(s).tolist()} (target {a.split})")


if __name__ == '__main__':
    main()
