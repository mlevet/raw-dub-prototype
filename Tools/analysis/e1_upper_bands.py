#!/usr/bin/env python3
"""E1 (BASS_ARCHITECTURE_ASSESSMENT section 8): upper-band targets from reference bass stems.

Per note in a bass stem, measured two ways:
  * by harmonic number H2..H40 (dB re H1),
  * by frequency band up to --ceiling Hz (band power, dB re H1 power), whatever the pitch.
The same windows are measured on the `other` stem (residue floor: leakage, other instruments).
A harmonic or band is "floor-limited" when the bass stem is less than 6 dB above the residue.
Notes are split into normal and accent by the 0.6-2.6 kHz level (--accent-db above the median).

  e1_upper_bands.py STEMDIR OUT.json [--name babylon] [--ceiling 4000]

Offline only. Nothing here touches Source/.
"""
import argparse
import json

import librosa
import numpy as np
import soundfile as sf

BANDS = [(150, 300), (300, 600), (600, 1200), (1200, 2400), (2400, 3000), (3000, 4000)]
HARM = list(range(2, 41))
ACCENT_BAND = (600, 2600)


def mono(path):
    y, sr = sf.read(path)
    return (y.mean(1) if y.ndim > 1 else y).astype(np.float64), sr


def segment(bass, sr):
    """Return [(start_s, end_s, f0_hz)] of steady note windows."""
    y = librosa.resample(bass, orig_sr=sr, target_sr=11025)
    hop = 256
    f0, voiced, _ = librosa.pyin(y, fmin=30, fmax=220, sr=11025, frame_length=4096, hop_length=hop)
    t = np.arange(len(f0)) * hop / 11025
    midi = np.where(voiced, librosa.hz_to_midi(np.nan_to_num(f0, nan=40.0)), np.nan)
    rms = librosa.feature.rms(y=y, frame_length=1024, hop_length=hop)[0][:len(f0)]
    rms_db = 20 * np.log10(rms + 1e-9)
    gate = rms_db > rms_db.max() - 40
    ok = voiced & gate
    notes, i, n = [], 0, len(f0)
    while i < n:
        if not ok[i]:
            i += 1
            continue
        j = i
        while j + 1 < n and ok[j + 1] and abs(midi[j + 1] - np.nanmedian(midi[i:j + 1][-8:])) < 0.7 \
                and not (rms_db[j + 1] - rms_db[j] > 6):          # a 6 dB jump = new onset
            j += 1
        notes.append((i, j))
        i = j + 1
    out = []
    for a, b in notes:
        t0, t1 = t[a], t[b]
        f = float(np.nanmedian(f0[a:b + 1]))
        s, e = t0 + 0.08, min(t1 - 0.02, t0 + 0.45)
        if e - s >= max(0.1, 6.0 / f):
            out.append((s, e, f))
    return out


def spectrum(x, sr):
    n = 1 << 18
    X = np.abs(np.fft.rfft(x * np.hanning(len(x)), n))
    return X, np.fft.rfftfreq(n, 1 / sr)


def refine_f0(X, fr, f0):
    """pYIN is only good to a few tens of cents; harmonic n drifts n times as far. Maximise the summed
    magnitude of H1..H4 over f0 +-4 %."""
    best, bs = f0, -1.0
    for c in np.linspace(f0 * 0.96, f0 * 1.04, 161):
        sc = sum(np.interp(h * c, fr, X) for h in (1, 2, 3, 4))
        if sc > bs:
            best, bs = c, sc
    return best


def measure(x, sr, f0, ceiling):
    X, fr = spectrum(x, sr)
    f0 = refine_f0(X, fr, f0)
    P = X ** 2

    def peak(f):
        m = (fr > f * 0.992) & (fr < f * 1.008)
        return X[m].max() if m.any() else 0.0
    h1 = peak(f0)
    harm = {}
    for h in HARM:
        if h * f0 < min(ceiling, sr / 2 - 100):
            harm[h] = 20 * np.log10((peak(h * f0) + 1e-12) / h1)
    h1p = P[(fr > f0 * 0.992) & (fr < f0 * 1.008)].sum()
    bands = {}
    for lo, hi in BANDS:
        if hi <= ceiling:
            bands[f'{lo}-{hi}'] = 10 * np.log10(P[(fr >= lo) & (fr < hi)].sum() / h1p + 1e-20)
    lo, hi = ACCENT_BAND
    acc = 10 * np.log10(P[(fr >= lo) & (fr < hi)].sum() / h1p + 1e-20)
    return harm, bands, acc, 20 * np.log10(h1 + 1e-12)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('stemdir')
    ap.add_argument('out')
    ap.add_argument('--name', default='')
    ap.add_argument('--ceiling', type=float, default=4000)
    ap.add_argument('--accent-db', type=float, default=8.0)
    a = ap.parse_args()
    bass, sr = mono(f'{a.stemdir}/bass.wav')
    other, _ = mono(f'{a.stemdir}/other.wav')
    notes = []
    for s, e, f0 in segment(bass, sr):
        xb, xo = bass[int(s * sr):int(e * sr)], other[int(s * sr):int(e * sr)]
        hb, bb, ab, h1b = measure(xb, sr, f0, a.ceiling)
        ho, bo, ao, _ = measure(xo, sr, f0, a.ceiling)
        # residue floor in the same bins, in dB re the BASS H1 (so directly comparable)
        _, _, _, h1o = measure(xo, sr, f0, a.ceiling)
        notes.append(dict(start=s, dur=e - s, f0=f0, h1_db=h1b, acc_band=ab,
                          harm=hb, bands=bb,
                          residue_harm={h: v + h1o - h1b for h, v in ho.items()},
                          residue_bands={k: v + (h1o - h1b) * 0 + (h1o - h1b) for k, v in bo.items()},
                          residue_acc=ao + h1o - h1b))
    notes = [n for n in notes if n['h1_db'] > max(m['h1_db'] for m in notes) - 30]
    med = float(np.median([n['acc_band'] for n in notes]))
    for n in notes:
        n['accent'] = bool(n['acc_band'] > med + a.accent_db)
    json.dump(dict(name=a.name, sr=sr, ceiling=a.ceiling, accent_median_db=med, notes=notes),
              open(a.out, 'w'), indent=1)

    def stat(group, getter):
        v = [getter(n) for n in group if getter(n) is not None]
        return (float(np.median(v)), len(v)) if v else (None, 0)
    for label, grp in (('normal', [n for n in notes if not n['accent']]), ('accent', [n for n in notes if n['accent']])):
        print(f'\n{a.name} {label}: {len(grp)} notes, f0 median {np.median([n["f0"] for n in grp]):.1f} Hz' if grp else f'\n{a.name} {label}: 0')
        if not grp:
            continue
        print('  harmonic number  (median dB re H1 | residue | bass-residue)')
        for h in (2, 3, 4, 5, 6, 8, 10, 15, 20, 30, 40):
            m, c = stat(grp, lambda n: n['harm'].get(str(h), n['harm'].get(h)))
            r, _ = stat(grp, lambda n: n['residue_harm'].get(h))
            if m is not None:
                flag = ' FLOOR' if r is not None and m - r < 6 else ''
                print(f'   H{h:<3} {m:7.1f} | {r if r is None else round(r, 1)!s:>7} |{flag}  (n={c})')
        print('  frequency band  (power dB re H1 power | residue)')
        for k in grp[0]['bands']:
            m, c = stat(grp, lambda n: n['bands'].get(k))
            r, _ = stat(grp, lambda n: n['residue_bands'].get(k))
            flag = ' FLOOR' if m - r < 6 else ''
            print(f'   {k:<10} {m:7.1f} | {r:7.1f} |{flag}  (n={c})')


if __name__ == '__main__':
    main()
