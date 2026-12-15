#!/usr/bin/env python3
"""Fit RawDub bass (or, with --instrument lead, lead) engine params to a reference line's harmonics - how
the bass presets in Source/InstrumentPreset.h were found (SOUND_PLAN.txt,
Phase 4).

Renders one sustained note with RawDubRender per candidate, measures H2..H5
(dB vs the fundamental, steady part of the note) and minimises the RMS
difference to the target with differential evolution, for each engine.

  fit_bass.py --render build/RawDubRender_artefacts/RawDubRender \
              --f0 65.4 --target -23 -26 -35 -44 [--engines analog pd fm]

Targets come from `rawdub_analysis.py bass` (REFERENCE_MEASUREMENTS.txt).
Only the static spectrum is matched: attack, legato, glide and drift are
set by ear / from the transcriptions, not fitted.
"""
import argparse
import os
import subprocess
import tempfile

import numpy as np
import soundfile as sf
from scipy.optimize import differential_evolution

ENGINES = {
    # name: (engine index, search space [(param, lo, hi)])
    # cutoff = the knob (cutoff for a C3, key-tracked - BassSynth); resonance
    # capped at 0.5: a high-Q peak sitting on the fundamental matches one
    # note perfectly and falls apart as soon as anything moves
    'analog': (1, [('color', 0, 1), ('sub', 0, 1), ('cutoff', 100, 1500), ('resonance', 0, 0.5), ('warmth', 0, 1), ('drive', 0, 0.6)]),
    'pd':     (2, [('color', 0, 1), ('cutoff', 100, 4000), ('warmth', 0, 1), ('drive', 0, 0.6)]),
    'fm':     (3, [('color', 0, 1), ('ratio', 0.5, 4), ('feedback', 0, 1), ('cutoff', 100, 4000), ('warmth', 0, 1)]),
}
FIXED = ['length=1500', 'pitchEnvAmount=0', 'filterEnvAmount=0', 'driveTransient=0', 'colorEnv=0', 'drift=0', 'glide=0']

# --instrument lead (Phase 7): the Lead's Analog / FM engines, same harmonic fit
LEAD_ENGINES = {
    'analog': (0, [('color', 0, 1), ('cutoff', 200, 8000), ('resonance', 0, 0.6), ('drive', 0, 0.8)]),
    'fm':     (1, [('color', 0, 1), ('ratio', 0.5, 4), ('cutoff', 500, 20000), ('resonance', 0, 0.6), ('drive', 0, 0.8)]),
}
LEAD_FIXED = ['length=1500', 'attack=5', 'filterEnv=0', 'colorEnv=0', 'vibratoDepth=0', 'glide=0']


INSTRUMENT = 'bass'


def harmonics(render, f0, engine, params, count, offset=0):
    with tempfile.TemporaryDirectory() as tmp:
        path = os.path.join(tmp, 'note.wav')
        fixed = LEAD_FIXED if INSTRUMENT == 'lead' else FIXED
        args = [render, INSTRUMENT, path, '--pattern', 'x', '--notes', str(offset), '--loops', '1', '--tail', '1.5',
                f'tune={f0}', f'engine={engine}', *fixed]
        args += [f'{k}={v:.6g}' for k, v in params.items()]
        subprocess.run(args, check=True, capture_output=True)
        y, sr = sf.read(path)
    seg = y[int(0.3 * sr):int(1.3 * sr)]
    X = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), 1 << 18))
    f = np.fft.rfftfreq(1 << 18, 1 / sr)
    f1 = f0 * 2 ** (offset / 12)
    amp = [X[(f > k * f1 * 0.97) & (f < k * f1 * 1.03)].max() for k in range(1, count + 2)]
    return 20 * np.log10(np.maximum(np.array(amp[1:]) / amp[0], 1e-6))


class Objective:
    def __init__(self, render, f0, engine, names, target, instrument='bass', offsets=(0,)):
        self.render, self.f0, self.engine, self.names, self.target = render, f0, engine, names, np.array(target)
        self.instrument, self.offsets = instrument, offsets

    def __call__(self, x):
        global INSTRUMENT
        INSTRUMENT = self.instrument  # worker processes start with the module default
        try:
            errors = []
            for offset in self.offsets:  # several notes: a fit that only works on one is fragile
                h = harmonics(self.render, self.f0, self.engine, dict(zip(self.names, x)), len(self.target), offset)
                errors.append(np.sqrt(np.mean((np.maximum(h, -60) - np.maximum(self.target, -60)) ** 2)))
            return float(np.max(errors))
        except Exception:
            return 1e6


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--render', required=True)
    ap.add_argument('--f0', type=float, required=True)
    ap.add_argument('--target', type=float, nargs='+', required=True, help='H2.. in dB vs the fundamental')
    ap.add_argument('--engines', nargs='+', default=None)
    ap.add_argument('--instrument', default='bass', choices=['bass', 'lead'])
    ap.add_argument('--offsets', type=int, nargs='+', default=[0], help='semitone offsets to fit across (worst one counts)')
    ap.add_argument('--maxiter', type=int, default=60)
    ap.add_argument('--workers', type=int, default=4)
    a = ap.parse_args()

    global INSTRUMENT
    INSTRUMENT = a.instrument
    table = LEAD_ENGINES if a.instrument == 'lead' else ENGINES
    for name in a.engines or list(table):
        index, space = table[name]
        obj = Objective(os.path.abspath(a.render), a.f0, index, [s[0] for s in space], a.target, a.instrument, tuple(a.offsets))
        r = differential_evolution(obj, [(lo, hi) for _, lo, hi in space], maxiter=a.maxiter, popsize=12, seed=1,
                                   tol=1e-6, workers=a.workers, updating='deferred', polish=False)
        best = dict(zip(obj.names, r.x))
        h = harmonics(obj.render, a.f0, index, best, len(a.target))
        print(f"{name:6s} rms {r.fun:4.1f} dB | " + " ".join(f"{k}={v:.3g}" for k, v in best.items())
              + f" | H2.. {np.round(h, 1).tolist()} (target {a.target})")


if __name__ == '__main__':
    main()
