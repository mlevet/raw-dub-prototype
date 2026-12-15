#!/usr/bin/env python3
"""Fold a stem onto a step grid: onset strength per frequency band, at each
16th step of an N-step cycle, as the median over every cycle in a window.
A first sketch of where kick (30-90 Hz), snare body/crack and hats fall -
to check by ear, not to trust: a wrong downbeat or phase shifts everything.

  step_fold.py STEM.wav --bpm 148.9 --start 20.5 --end 58 [--steps 32]
               [--shift 0] [--phase 0.035]

--shift rotates the printed cycle (to try other downbeats); --phase is the
time (s) of step 0 after --start.
"""
import argparse

import numpy as np
import soundfile as sf
import librosa

BANDS = [(30, 90), (90, 200), (200, 800), (800, 3000), (3000, 8000), (8000, 18000)]
HOP = 128


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('stem')
    ap.add_argument('--bpm', type=float, required=True)
    ap.add_argument('--start', type=float, required=True)
    ap.add_argument('--end', type=float, required=True)
    ap.add_argument('--steps', type=int, default=32)
    ap.add_argument('--shift', type=int, default=0)
    ap.add_argument('--phase', type=float, default=0.035)
    a = ap.parse_args()

    y, sr = sf.read(a.stem)
    y = y.mean(1) if y.ndim > 1 else y
    step = 60 / a.bpm / 4
    S = np.abs(librosa.stft(y[int(a.start * sr):int(a.end * sr)], n_fft=2048, hop_length=HOP))
    f = librosa.fft_frequencies(sr=sr, n_fft=2048)
    B = np.array([S[(f >= lo) & (f < hi)].sum(0) for lo, hi in BANDS])
    flux = np.maximum(0, np.diff(np.log1p(B * 20), axis=1))
    flux = np.concatenate([np.zeros((len(BANDS), 1)), flux], 1)
    flux /= np.percentile(flux, 99.5, axis=1, keepdims=True)
    cycles = int((a.end - a.start - a.phase) / (step * a.steps))

    def at(b, t):
        i = int(t * sr / HOP)
        return flux[b, max(0, i - 2):i + 5].max()

    V = np.array([[np.median([at(b, a.phase + ((s + a.shift) % a.steps + c * a.steps) * step) for c in range(cycles)])
                   for b in range(len(BANDS))] for s in range(a.steps)])
    V /= V.max(0, keepdims=True) + 1e-9
    print(f'{cycles} cycles   bands (Hz): ' + ' | '.join(f'{lo}-{hi}' for lo, hi in BANDS))
    for s in range(a.steps):
        print(f'{s:2d}  ' + '  '.join(('#' * int(round(v * 8))).ljust(8) for v in V[s]))


if __name__ == '__main__':
    main()
