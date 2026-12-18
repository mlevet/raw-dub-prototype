#!/usr/bin/env python3
"""E3 (assessment section 8): Focus, VPS phase map vs TPT resonant lowpass, for "elastic". Offline only.

  e3_focus.py E2DIR E3DIR

VPS (before the shaper), d = 1/2:  phi' = 2 v phi (phi < .5), v + 2 (1 - v)(phi - .5) otherwise; x = -cos(2 pi phi'); v = 1/2 is a plain sine.
TPT   (after the shaper): 2nd-order lowpass H(s) = 1/(s^2 + s/Q + 1), fc = m * f0 (key-tracked). Steady state is exact: every
harmonic is multiplied by H(j n f0 / fc). The sample-by-sample TPT form is used only for sweeps and the step test.
Shaper: y = tanh(k (x + b)), DC removed; cores "Babylon" (k 2.03, b .07) and "Salvation" (k .47, b .02).
The fundamental (H1 level and phase) is reported apart from the harmonic changes; no sub lock here (that is E6).
"""
import os
import sys

import numpy as np
import soundfile as sf
from scipy.signal import lfilter

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import e2_render as R  # noqa: E402

N = 16384
F0 = 65.4
CORES = {'Babylon': (2.03, 0.07), 'Salvation': (0.47, 0.02)}


def vps(phi, v):
    return np.where(phi < 0.5, 2 * v * phi, v + 2 * (1 - v) * (phi - 0.5))


def cycle(v, k, b):
    phi = np.arange(N) / N
    x = -np.cos(2 * np.pi * vps(phi, v))
    y = np.tanh(k * (x + b))
    return y - y.mean()


def harmonics(y):
    return np.fft.rfft(y)[1:N // 2] / (N / 2)


def tpt(C, m, Q):
    n = np.arange(1, len(C) + 1)
    s = 1j * n / m
    return C / (s ** 2 + s / Q + 1)


def feats(C, ref=None):
    """levels are dB re `ref` (the NEUTRAL fundamental amplitude) so a vanishing H1 cannot inflate them."""
    a = np.abs(C)
    r = a[0] if ref is None else ref
    db = 20 * np.log10(a / r + 1e-14)
    n = np.arange(1, len(C) + 1)
    h = db[1:40]                                        # H2..H40
    i = int(np.argmax(h))
    lo, hi = max(0, i - 3), min(len(h), i + 4)
    nb = [j for j in range(lo, hi) if abs(j - i) > 1]
    prom = h[i] - np.mean(h[nb]) if nb else np.nan
    bm = (n * F0 >= 600) & (n * F0 < 2600)
    band = 10 * np.log10((a[bm] ** 2).sum() / r ** 2 + 1e-20)
    return dict(peakH=i + 2, peak=h[i], prom=prom, band=band, tot=10 * np.log10((a[1:] ** 2).sum() / r ** 2 + 1e-20))


def h1_ref(C0, C):
    r = C[0] / C0[0]
    return 20 * np.log10(abs(r)), np.degrees(np.angle(r))


def sweep_audio(kind, k, b, secs=8.0, f0=F0):
    n = int(secs * R.SR)
    t = np.arange(n) / n
    ph = np.cumsum(np.full(n, f0 / R.SR)) % 1.0
    if kind == 'vps':
        v = 0.5 + 5.0 * t
        x = -np.cos(2 * np.pi * vps(ph, v))
        # DC table over v
        vv = np.linspace(0.5, 5.5, 101)
        dc = np.array([np.tanh(k * (-np.cos(2 * np.pi * vps(np.arange(4096) / 4096, vi)) + b)).mean() for vi in vv])
        y = np.tanh(k * (x + b)) - np.interp(v, vv, dc)
    else:
        x = np.sin(2 * np.pi * ph)
        dc = np.tanh(k * (np.sin(2 * np.pi * np.arange(4096) / 4096) + b)).mean()
        s = np.tanh(k * (x + b)) - dc
        m = 1 + 9 * t                                    # fc = m * f0, key-tracked
        Q = 8.0
        g = np.tan(np.pi * np.minimum(m * f0, 0.45 * R.SR) / R.SR)
        kk = 1 / Q
        y = np.zeros(n)
        s1 = s2 = 0.0
        for i in range(n):                                # TPT SVF lowpass (Zavalishin), per-sample cutoff
            gi = g[i]
            a1 = 1 / (1 + gi * (gi + kk))
            hp = (s[i] - (gi + kk) * s1 - s2) * a1
            bp = gi * hp + s1
            lp = gi * bp + s2
            s1 = gi * hp + bp
            s2 = gi * bp + lp
            y[i] = lp
    return y * R.env(n, 0.01, 0.3)


def step_test(m1, m2, Q):
    """fc steps m1 -> m2 at t=0 on a steady shaped note: time for the H1 amplitude to settle within 1 dB (ms)."""
    k, b = CORES['Babylon']
    sr = R.SR
    n = int(0.4 * sr)
    ph = np.arange(2 * n) / sr * F0
    s = np.tanh(k * (np.sin(2 * np.pi * ph) + b))
    s -= s.mean()

    def coef(m):
        g = np.tan(np.pi * m * F0 / sr)
        kk = 1 / Q
        # TPT SVF lowpass == bilinear biquad; derive direct-form coefficients
        d = 1 + g * (g + kk)
        bb = np.array([g * g, 2 * g * g, g * g]) / d
        aa = np.array([1, (2 * g * g - 2) / d, (1 - g * kk + g * g) / d])
        return bb, aa
    b1, a1 = coef(m1)
    y1, zf = lfilter(b1, a1, s[:n], zi=np.zeros(2))
    b2, a2 = coef(m2)
    y2, _ = lfilter(b2, a2, s[n:], zi=zf)
    y = np.concatenate([y1, y2])
    # complex demodulation at f0, one-cycle moving average
    cyc = int(sr / F0)
    z = y * np.exp(-2j * np.pi * F0 * np.arange(2 * n) / sr)
    amp = np.abs(np.convolve(z, np.ones(cyc) / cyc, 'same'))
    ref_end = amp[2 * n - cyc * 6:2 * n - cyc * 4].mean()
    dbv = 20 * np.log10(amp[n:2 * n - 3 * cyc] / ref_end + 1e-12)           # drop the convolution edge
    bad = np.where(np.abs(dbv) > 1.0)[0]
    return bad.max() / sr * 1000 if len(bad) else 0.0


def main():
    e2, e3 = sys.argv[1], sys.argv[2]
    os.makedirs(f'{e3}/wav', exist_ok=True)
    for core, (k, b) in CORES.items():
        print(f'=== core {core}: k={k}, b={b}, f0={F0} Hz ===')
        C0 = harmonics(cycle(0.5, k, b))
        ref = abs(C0[0])
        f0 = feats(C0, ref)
        print(f'neutral: band 0.6-2.6k {f0["band"]:.1f} dB re H1 power, strongest overtone H{f0["peakH"]} {f0["peak"]:.1f} dB')
        print('VPS  (Focus v)       strongest  peak dB  prominence | H1 level  H1 phase | band 0.6-2.6k | total H2+   (levels re NEUTRAL H1)')
        for v in (0.5, 0.75, 1.0, 1.5, 2.5, 3.5, 5.5):
            C = harmonics(cycle(v, k, b))
            f = feats(C, ref)
            dl, dp = h1_ref(C0, C)
            print(f'  v={v:<4}             H{f["peakH"]:<7}{f["peak"]:8.1f}{f["prom"]:10.1f}   | {dl:8.1f}{dp:9.1f}  | {f["band"]:12.1f}  | {f["tot"]:8.1f}')
        print('  fine steps near neutral (H2 and band, dB re neutral H1):  ' + '  '.join(
            f'v={v}: H2 {20 * np.log10(abs(harmonics(cycle(v, k, b))[1]) / ref + 1e-14):.0f}' for v in (0.5, 0.51, 0.55, 0.6, 0.7, 0.8)))
        for Q in (3, 8):
            print(f'TPT  (Q={Q}, fc = m f0)   strongest  peak dB  prominence | H1 level  H1 phase | band 0.6-2.6k | total H2+   (levels re NEUTRAL H1)')
            for m in (1, 2, 3, 4, 6, 10, 20):
                C = tpt(C0, m, Q)
                f = feats(C, ref)
                dl, dp = h1_ref(C0, C)
                print(f'  m={m:<4}             H{f["peakH"]:<7}{f["peak"]:8.1f}{f["prom"]:10.1f}   | {dl:8.1f}{dp:9.1f}  | {f["band"]:12.1f}  | {f["tot"]:8.1f}')
        print()

    k, b = CORES['Babylon']
    ks = np.geomspace(0.1, 64, 300)
    C0 = harmonics(cycle(0.5, k, b))
    ref = abs(C0[0])
    bk = np.maximum.accumulate(np.array([feats(harmonics(cycle(0.5, kk, b)), ref)['band'] for kk in ks]))
    print('INDEPENDENCE (Babylon core): 0.6-2.6 kHz band (dB re neutral H1) and the Grit drive k that would give the same band at Focus neutral')
    print('  VPS v:   ' + '  '.join(f'{v}: {feats(harmonics(cycle(v, k, b)), ref)["band"]:.0f} (k {np.interp(feats(harmonics(cycle(v, k, b)), ref)["band"], bk, ks):.1f})' for v in (0.5, 0.6, 0.75, 1.0, 1.5, 2.5, 5.5)))
    print('  TPT m:   ' + '  '.join(f'{m}: {feats(tpt(C0, m, 5), ref)["band"]:.0f} (k {np.interp(feats(tpt(C0, m, 5), ref)["band"], bk, ks):.1f})' for m in (1, 2, 3, 6, 10, 20)) + '   [Q=5]')
    print(f'  (resting Grit drive k = {k}; neutral band {bk[np.searchsorted(ks, k)]:.0f} dB)\n')

    print('STATEFUL COST (TPT): H1 settling after an fc step (within 1 dB), ms:')
    for (m1, m2, Q) in ((6, 2, 8), (2, 6, 8), (10, 1.5, 8), (6, 2, 3), (3, 2, 3)):
        print(f'  fc {m1}->{m2} f0, Q={Q}: {step_test(m1, m2, Q):6.1f} ms     (VPS: 0, no state)')
    print()

    # listening: Focus sweeps, level-matched
    for core, (k, b) in CORES.items():
        outs = {kind: sweep_audio(kind, k, b) for kind in ('vps', 'tpt')}
        tgt = 10 ** (-20 / 20)
        for kind, y in outs.items():
            pk = np.abs(match := R.match(y, tgt)).max()
            sf.write(f'{e3}/wav/focus_{core}_{kind}_sweep.wav', (match * min(1, 0.99 / pk)).astype(np.float32), R.SR, subtype='FLOAT')
            if pk > 0.99:
                print(f'  WARNING {core} {kind}: peak {pk:.2f} at matched level, scaled down (not exactly matched)')
    print('WAVs in', f'{e3}/wav')


if __name__ == '__main__':
    main()
