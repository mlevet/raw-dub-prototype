#!/usr/bin/env python3
"""E5 (assessment section 8): the industrial corner. Metal x fold x fast Instability. Offline only.

  e5_industrial.py E5DIR

Model (assessment 6.2, carrier phase clean):
  x   = sin(2 pi phi + I sin(2 pi R phi + sigma n(t)))      Metal: PM at ratio R, index I; Instability: noise n (rms 1, lowpass 1.5 kHz)
                                                             on the modulator only, so the carrier stays clean
  s   = tanh(k (x + b)), k = 2.03, b = .07                  the A core (Babylon C2 fit)
  y   = sin(G s)  if fold, else s                           sine-type fold
  out = y, RAW (no DC removal), then a fixed 2nd-order Butterworth high-pass is evaluated as a candidate
Rendered 4x oversampled and decimated; the alias floor is estimated against an 8x render.
Questions: (1) what sub-audio and DC does each corner create at B0 and what does the high-pass cost the fundamental;
(2) is "industrial" reached without a Machine stage (8 bits, 6 kHz sample-and-hold, as comparator C8).
"""
import os
import sys

import numpy as np
import soundfile as sf
from scipy.signal import butter, find_peaks, resample_poly, sosfilt, sosfreqz

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import e2_render as R  # noqa: E402

SR = 44100
K, B = 2.03, 0.07
PITCH = {'B0': 30.87, 'C2': 65.41}
CORNERS = [
    # name,            R,    I,   G (fold, 0=off), sigma, machine
    ('C0 core',         0.0, 0.0, 0.0, 0.0, False),
    ('C1 fold 6',       0.0, 0.0, 6.0, 0.0, False),
    ('C2 metal R2 I1',  2.0, 1.0, 0.0, 0.0, False),
    ('C3 metal R1.41',  1.41, 1.0, 0.0, 0.0, False),
    ('C4 metal R3.5',   3.5, 1.0, 0.0, 0.0, False),
    ('C5 R1.41 + fold', 1.41, 1.0, 6.0, 0.0, False),
    ('C6 + instability', 1.41, 1.0, 6.0, 0.4, False),
    ('C7 extreme',      2.76, 2.0, 12.0, 1.0, False),
    ('C8 core+Machine', 0.0, 0.0, 0.0, 0.0, True),
]


def noise(n, rs, os_):
    w = rs.standard_normal(n)
    sos = butter(2, 1500 / (SR * os_ / 2), output='sos')
    y = sosfilt(sos, w)
    return y / y.std()


def render(f0, R_, I, G, sigma, machine, secs=2.0, os_=4, seed=3):
    n = int(secs * SR * os_)
    rs = np.random.default_rng(seed)
    phi = np.cumsum(np.full(n, f0 / (SR * os_)))      # UNWRAPPED: a non-integer R needs the running phase
    nz = noise(n, rs, os_) if sigma > 0 else 0.0
    mod = I * np.sin(2 * np.pi * R_ * phi + sigma * nz)
    x = np.sin(2 * np.pi * phi + mod)
    s = np.tanh(K * (x + B))
    y = np.sin(G * s) if G > 0 else s
    y = resample_poly(y, 1, os_)
    if machine:
        hold = int(round(SR / 6000))
        y = np.repeat(y[::hold], hold)[:len(y)]
        q = 2 ** 7
        y = np.round(y / max(1e-9, np.abs(y).max()) * q) / q * np.abs(y).max()
    return y


def active(y, a=0.3):
    return y[int(a * SR):]


def metrics(y, f0):
    x = active(y)
    n = 1 << 18
    X = np.abs(np.fft.rfft(x[:n] * np.hanning(min(len(x), n)), n))
    fr = np.fft.rfftfreq(n, 1 / SR)
    P = X ** 2
    tot = P[fr > 0.5].sum()
    sub = P[(fr > 0.5) & (fr < 0.6 * f0)].sum()
    dbx = 20 * np.log10(X / X.max() + 1e-12)
    band = (fr > 0.6 * f0) & (fr < 2000)
    pk, _ = find_peaks(dbx * band, height=-60, prominence=12)
    pk = pk[fr[pk] > 0.6 * f0]
    ratio = fr[pk] / f0
    off = np.abs(ratio - np.round(ratio)) > 0.08
    # floor between harmonics, 100-2000 Hz
    r = fr / f0
    gap = (np.abs(r - np.round(r)) > 0.25) & (fr > 100) & (fr < 2000)
    floor = np.median(dbx[gap])
    h1 = P[(fr > f0 * 0.97) & (fr < f0 * 1.03)].sum()
    return dict(partials=len(pk), offgrid=int(off.sum()), floor=floor, sub=10 * np.log10(sub / tot + 1e-20),
                dc=20 * np.log10(abs(x.mean()) / (np.sqrt(np.mean(x ** 2)) + 1e-12) + 1e-12),
                crest=20 * np.log10(np.abs(x).max() / np.sqrt(np.mean(x ** 2))), h1=10 * np.log10(h1 / tot + 1e-20),
                hf=10 * np.log10(P[(fr > 2000) & (fr < 10000)].sum() / tot + 1e-20),
                cent=float((fr[band] * P[band]).sum() / P[band].sum()))


def hp(fc, order=2):
    return butter(order, fc / (SR / 2), 'high', output='sos')


def main():
    e5 = sys.argv[1]
    os.makedirs(f'{e5}/wav', exist_ok=True)
    print('E5 corners (held notes, raw output). partials = peaks > -60 dB re max in 0.6 f0..2 kHz; off-grid = more than 0.08 f0 from a harmonic.')
    print('floor = median level between harmonics (100-2000 Hz, dB re max); sub = energy < 0.6 f0 (dB re total); dc = |mean| re rms (dB);')
    print('crest = peak/rms (dB); H1 = fundamental share of total power (dB); centroid in Hz (0.6 f0..2 kHz); 2-10k = power share 2-10 kHz (dB re total)\n')
    rendered = {}
    for pn, f0 in PITCH.items():
        print(f'--- {pn} (f0 {f0} Hz)')
        print(f'{"corner":18}{"partials":>9}{"off-grid":>9}{"floor":>8}{"sub":>8}{"dc":>8}{"crest":>7}{"H1":>7}{"centroid":>9}{"2-10k":>7}')
        for name, R_, I, G, sg, mc in CORNERS:
            y = render(f0, R_, I, G, sg, mc)
            rendered[(pn, name)] = y
            m = metrics(y, f0)
            print(f'{name:18}{m["partials"]:9d}{m["offgrid"]:9d}{m["floor"]:8.1f}{m["sub"]:8.1f}{m["dc"]:8.1f}{m["crest"]:7.1f}{m["h1"]:7.1f}{m["cent"]:9.0f}{m["hf"]:7.1f}')
        print()

    # alias floor: 4x vs 8x render at C2
    print('ALIAS (C2; C6 and C7 are NOT measurable this way: their noise differs between the two renders): rms of (4x render - 8x render) re rms, dB (both decimated; seed fixed)')
    for name, R_, I, G, sg, mc in CORNERS:
        if mc:
            continue
        a = active(rendered[('C2', name)])
        b = active(render(PITCH['C2'], R_, I, G, sg, mc, os_=8))
        m = min(len(a), len(b))
        print(f'  {name:18}{20 * np.log10(np.sqrt(np.mean((a[:m] - b[:m]) ** 2)) / np.sqrt(np.mean(a[:m] ** 2)) + 1e-12):8.1f} dB')
    print()

    # high-pass cost and benefit at B0
    print('HIGH-PASS at B0 (2nd-order Butterworth): cost on the fundamental and what is left below 0.6 f0 (18.5 Hz) and of the DC')
    print(f'  {"fc Hz":>6}{"H1 gain dB":>12}{"H1 phase deg":>14}')
    for fc in (10, 15, 20, 25):
        w, h = sosfreqz(hp(fc), worN=[PITCH['B0']], fs=SR)
        print(f'  {fc:6d}{20 * np.log10(abs(h[0])):12.2f}{np.degrees(np.angle(h[0])):14.1f}')
    print(f'\n  sub / dc after the high-pass (dB re total / re rms), B0. Rows: corner. Columns: fc 10 | 15 | 20 | 25 Hz; "raw" first')
    for name, *_ in CORNERS:
        y = rendered[('B0', name)]
        cells = [f'{metrics(y, PITCH["B0"])["sub"]:6.1f}/{metrics(y, PITCH["B0"])["dc"]:6.1f}']
        for fc in (10, 15, 20, 25):
            m = metrics(sosfilt(hp(fc), y), PITCH['B0'])
            cells.append(f'{m["sub"]:6.1f}/{m["dc"]:6.1f}')
        print(f'  {name:18}' + ' | '.join(cells))
    print('\n  onset DC step at B0: largest |slow component (< 5 Hz)| in the first 100 ms re the signal rms, 3 ms attack, dB; raw vs 20 Hz high-pass')
    sosl = butter(2, 5 / (SR / 2), 'low', output='sos')
    for name, R_, I, G, sg, mc in CORNERS:
        y = render(PITCH['B0'], R_, I, G, sg, mc, secs=1.0) * R.env(SR, 0.003, 0.1)
        rms = np.sqrt(np.mean(y[int(0.3 * SR):] ** 2))
        raw = np.abs(sosfilt(sosl, y)[:int(0.1 * SR)]).max() / rms
        hpd = np.abs(sosfilt(sosl, sosfilt(hp(20), y))[:int(0.1 * SR)]).max() / rms
        print(f'  {name:18}{20 * np.log10(raw + 1e-12):8.1f}  ->{20 * np.log10(hpd + 1e-12):8.1f}')

    # listening: one file per pitch, corners in order, equal sustained rms, 20 Hz high-pass applied
    print('\nLISTENING files (20 Hz high-pass applied, equal sustained rms -20 dBFS, order C0..C8, 1.4 s each, 0.3 s gaps):')
    for pn in PITCH:
        parts = []
        for name, *_ in CORNERS:
            y = sosfilt(hp(20), rendered[(pn, name)])[:int(1.4 * SR)] * R.env(int(1.4 * SR), 0.003, 0.1)
            y = y * (10 ** (-20 / 20) / np.sqrt(np.mean(y[int(0.3 * SR):int(1.2 * SR)] ** 2)))
            parts += [y, np.zeros(int(0.3 * SR))]
        x = np.concatenate(parts)
        pk = np.abs(x).max()
        if pk > 0.99:
            print(f'  WARNING {pn}: peak {pk:.2f} after matching; scaled down (not exactly matched)')
            x = x * 0.99 / pk
        sf.write(f'{e5}/wav/industrial_{pn}.wav', x.astype(np.float32), SR, subtype='FLOAT')
        print(f'  {e5}/wav/industrial_{pn}.wav')
    open(f'{e5}/wav/ORDER.txt', 'w').write('\n'.join(f'{i}: {c[0]}  (R={c[1]}, I={c[2]}, fold G={c[3]}, sigma={c[4]}, Machine={c[5]})' for i, c in enumerate(CORNERS)))


if __name__ == '__main__':
    main()
