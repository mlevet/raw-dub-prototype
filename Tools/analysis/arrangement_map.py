#!/usr/bin/env python3
"""Arrangement map of a reference track from its separated stems: for each
window, the level of bass / drums / other / vocals, to see when each part
enters, drops out or comes back (how a dub track is "composed by the mix").

  arrangement_map.py STEM_DIR [--window 4]

STEM_DIR holds bass.wav, drums.wav, other.wav, vocals.wav as written by
Demucs:  python -m demucs -d cpu -o OUT track.wav
(-d cpu matters: on Apple MPS demucs 4.1 wrote stems ~24 dB too quiet that
did not sum back to the track.)  Symbols: '#' within 9 dB of the loudest
stem, '+' 15, ':' 22, '.' 30, ' ' below.
"""
import argparse
import os

import numpy as np
import soundfile as sf

STEMS = ['bass', 'drums', 'other', 'vocals']


def symbol(db):
    return ' ' if db < -30 else '.' if db < -22 else ':' if db < -15 else '+' if db < -9 else '#'


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('stem_dir')
    ap.add_argument('--window', type=float, default=4.0, help='seconds per row')
    a = ap.parse_args()

    stems, sr = {}, None
    for k in STEMS:
        y, sr = sf.read(os.path.join(a.stem_dir, k + '.wav'))
        stems[k] = y.mean(1) if y.ndim > 1 else y
    w = int(a.window * sr)
    ref = max(np.sqrt(np.mean(v ** 2)) for v in stems.values())
    print('time   ' + '  '.join(f'{k:6s}' for k in STEMS) + '   dB re loudest stem')
    for start in range(0, len(stems['bass']) - w, w):
        db = [20 * np.log10(np.sqrt(np.mean(stems[k][start:start + w] ** 2)) / ref + 1e-9) for k in STEMS]
        t = start // sr
        print(f'{t // 60}:{t % 60:02d}   ' + '  '.join(f'{symbol(v):6s}' for v in db) + '   ' + ' '.join(f'{v:4.0f}' for v in db))


if __name__ == '__main__':
    main()
