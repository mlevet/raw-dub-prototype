#!/usr/bin/env python3
"""Rank a folder of one-shots (e.g. drum-machine sample sets) against the
reference kicks / snares measured from the tracks - which machine sound is
closest to Babylon's kick, Jungle Dub's snare... (SOUND_PLAN.txt, Phase 3
sample layer: the user's own sample content, matched, never copied).

  match_samples.py FOLDER --kick NAME=ref_kick.npy ... --snare NAME=ref_snare.npy ... [--top 5]

Reference .npy files come from `rawdub_analysis.py kick ... --save-hit` and
`rawdub_analysis.py snare ... --save-hit`. Each file is classified by its own
spectrum (kick: mostly below 150 Hz and pitched low; snare: crack band and
mid energy, not mostly low), then scored with the same distances
fit_kick.py / fit_snare.py minimise. Lower = closer.
"""
import argparse
import os
import sys

import numpy as np
import librosa

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # sibling modules, also under python -I
import rawdub_analysis as ra  # noqa: E402
import fit_kick as fk  # noqa: E402
import fit_snare as fs  # noqa: E402


def load_hit(path):
    y, _ = librosa.load(path, sr=ra.SR, mono=True, duration=1.0)
    if len(y) < int(0.05 * ra.SR) or np.abs(y).max() < 1e-4:
        return None
    y = y / np.abs(y).max()
    onset = int(np.argmax(np.abs(y) > 0.05))  # trim leading silence
    return y[onset:]


def role(y):
    X = np.abs(np.fft.rfft(y[:int(0.3 * ra.SR)] * np.hanning(min(len(y), int(0.3 * ra.SR))), 1 << 15)) ** 2
    f = np.fft.rfftfreq(1 << 15, 1 / ra.SR)
    low = X[f < 150].sum() / X.sum()
    mid = X[(f >= 150) & (f < 6000)].sum() / X.sum()
    if low > 0.5:
        return 'kick'
    if mid > 0.6 and len(y) > int(0.04 * ra.SR):
        return 'snare'
    return None


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('folder')
    ap.add_argument('--kick', nargs='*', default=[], help='NAME=ref_kick.npy')
    ap.add_argument('--snare', nargs='*', default=[], help='NAME=ref_snare.npy')
    ap.add_argument('--top', type=int, default=5)
    a = ap.parse_args()

    kick_refs = {k: ra.kick_features(np.load(v), fk.PRE) for k, v in (s.split('=', 1) for s in a.kick)}
    snare_refs = {k: ra.snare_features(np.load(v), fs.PRE) for k, v in (s.split('=', 1) for s in a.snare)}
    scores = {('kick', k): [] for k in kick_refs} | {('snare', k): [] for k in snare_refs}

    files = sorted(os.path.join(d, n) for d, _, names in os.walk(a.folder) for n in names
                   if n.lower().endswith(('.wav', '.aif', '.aiff', '.flac')))
    counted = {'kick': 0, 'snare': 0}
    for path in files:
        try:
            y = load_hit(path)
        except Exception:
            continue
        if y is None:
            continue
        r = role(y)
        if r is None:
            continue
        counted[r] += 1
        rel = os.path.relpath(path, a.folder)
        try:
            if r == 'kick' and kick_refs:
                f = ra.kick_features(np.concatenate([np.zeros(fk.PRE), y[:int(0.6 * ra.SR)]]), fk.PRE)
                for name, ref in kick_refs.items():
                    scores[('kick', name)].append((fk.distance(f, ref), rel))
            elif r == 'snare' and snare_refs:
                f = ra.snare_features(np.concatenate([np.zeros(fs.PRE), y[:int(0.5 * ra.SR)]]), fs.PRE)
                for name, ref in snare_refs.items():
                    scores[('snare', name)].append((fs.distance(f, ref), rel))
        except Exception:
            continue

    print(f"{len(files)} files, {counted['kick']} classified as kicks, {counted['snare']} as snares")
    for (r, name), lst in scores.items():
        print(f"\n{r} closest to {name}:")
        for d, rel in sorted(lst)[:a.top]:
            print(f"  {d:6.1f}  {rel}")


if __name__ == '__main__':
    main()
