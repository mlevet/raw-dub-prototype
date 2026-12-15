#!/usr/bin/env python3
"""Mix report: the standard reference-track comparison an engineer does by
ear and meter, as numbers - for each file:

  LUFS   integrated loudness (ITU-R BS.1770 / EBU R128, via pyloudnorm)
  peak   sample peak, dBFS
  PLR    peak-to-loudness ratio (dB) - how much punch survived; heavily
         limited masters sit around 8-10, dynamic mixes 13+
  bands  share of spectral energy (%) in sub <60, low 60-150, low-mid
         150-500 ("mud"), mid 500-2k, high-mid 2k-6k, air >6k
  side   side / mid energy (dB) - stereo width; mono = -inf

  mix_report.py file1 [file2 ...] [--refs ref1 ref2 ...]

With --refs, prints the references' range per column and flags each file's
values that fall outside it.
"""
import argparse
import os

import numpy as np
import librosa
import pyloudnorm as pyln
from scipy.signal import welch

SR = 44100
BANDS = [(0, 60, 'sub'), (60, 150, 'low'), (150, 500, 'lowmid'), (500, 2000, 'mid'), (2000, 6000, 'himid'), (6000, 22050, 'air')]


def measure(path):
    y, _ = librosa.load(path, sr=SR, mono=False)
    if y.ndim == 1:
        y = np.stack([y, y])
    mono = y.mean(0)
    lufs = pyln.Meter(SR).integrated_loudness(y.T)
    peak = 20 * np.log10(np.abs(y).max() + 1e-12)
    f, p = welch(mono, SR, nperseg=1 << 14)
    total = p.sum()
    shares = [100 * p[(f >= lo) & (f < hi)].sum() / total for lo, hi, _ in BANDS]
    mid, side = (y[0] + y[1]) / 2, (y[0] - y[1]) / 2
    side_db = 10 * np.log10((np.mean(side ** 2) + 1e-20) / (np.mean(mid ** 2) + 1e-20))
    return dict(LUFS=lufs, peak=peak, PLR=peak - lufs, **{n: s for (_, _, n), s in zip(BANDS, shares)}, side=side_db)


COLS = ['LUFS', 'peak', 'PLR'] + [n for _, _, n in BANDS] + ['side']


def row(name, m, lo=None, hi=None):
    cells = []
    for c in COLS:
        v = m[c]
        flag = ' '
        if lo is not None and (v < lo[c] - 1e-9 or v > hi[c] + 1e-9):
            flag = '!'
        cells.append(f"{v:6.1f}{flag}" if v > -90 else "  mono ")
    print(f"{name[:34]:34s} " + ' '.join(cells))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('files', nargs='*')
    ap.add_argument('--refs', nargs='*', default=[])
    a = ap.parse_args()

    print(f"{'':34s} " + ' '.join(f"{c:>7s}" for c in COLS))
    lo = hi = None
    if a.refs:
        refs = [measure(r) for r in a.refs]
        for r, m in zip(a.refs, refs):
            row(os.path.basename(r), m)
        lo = {c: min(m[c] for m in refs) for c in COLS}
        hi = {c: max(m[c] for m in refs) for c in COLS}
        print(f"{'-- reference range':34s} " + ' '.join(f"{lo[c]:3.0f}..{hi[c]:<3.0f}" if lo[c] > -90 else '   ..  ' for c in COLS))
    for path in a.files:
        row(os.path.basename(path), measure(path), lo, hi)
    if a.refs:
        print("! = outside the references' range")


if __name__ == '__main__':
    main()
