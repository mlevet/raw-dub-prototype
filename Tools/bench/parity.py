#!/usr/bin/env python3
"""P1 parity: C++ benchmark voice (bassv2_bench dump) vs the offline prototype (Tools/analysis/e6_lib.py, os_=8, corr lock, vps_full).
  parity.py E2DIR DUMPDIR [fs=44100]
Compared per case (1 s after 0.3 s): H1 line (dB re A), harmonic amplitudes H2..H10 (dB re H1), relative phases (H_n - n H_1, degrees; delay-invariant, so the decimator latency does not matter),
band shares (20-1k, 1-5k, 5-16 kHz, dB re power above 20 Hz), and for the Metal-free cases the inharmonic (non-harmonic, i.e. alias) share in 1-16 kHz against the 8x and 16x Python renders.
Noise cases (Instability > 0) use a different realisation: only band shares are compared (statistical).  Tolerances (proposals): H1 0.1 dB, harmonics 0.5 dB (levels above -80 dB), phase 5 deg, bands 1 dB."""
import os, sys
import numpy as np
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'analysis'))
import e6_lib as L

e2, dump = sys.argv[1], sys.argv[2]
fs = float(sys.argv[3]) if len(sys.argv) > 3 else 44100.0
assert fs == 44100.0, 'the offline model is 44.1 kHz only'
L.load_m5(e2); A, _ = L.A_ref(); SR = L.SR
CASES = {  # name: (g, w, f, I, R, sig)
    'core': (0.4, 0, 0, 0, 1.41, 0), 'G6': (0.4, 0.04, 0.06, 0.2, 1.41, 0.05), 'G3peak': (0.4, 0.12, 0, 0.45, 1.41, 0), 'G4peak': (0.4, 0, 0.25, 0, 1.41, 0),
    'VPS6F2': (0.4, 0.2, 0.6, 0, 1.41, 0), 'C5': (0.4, 0.198, 0, 1.0, 1.41, 0), 'C7': (0.4, 0.466, 0, 2.0, 2.76, 1.0), 'everything': (1.0, 1.0, 1.0, 3.0, 2.76, 1.0)}


def lines(x, f0, nmax=10):
    w = np.hanning(len(x)); t = np.arange(len(x)) / SR
    return np.array([np.sum(x * w * np.exp(-2j * np.pi * n * f0 * t)) * 2 / w.sum() for n in range(1, nmax + 1)])


def bands(x):
    w = np.hanning(len(x)); X = np.abs(np.fft.rfft(x * w, 1 << 17)) ** 2; fr = np.fft.rfftfreq(1 << 17, 1 / SR); tot = X[fr > 20].sum()
    return [10 * np.log10(X[(fr >= a) & (fr < b)].sum() / tot + 1e-20) for a, b in ((20, 1000), (1000, 5000), (5000, 16000))]


def inharm(x, f0):
    w = np.kaiser(len(x), 14.0)          # low-sidelobe window: Hann leakage (-41 dB) would otherwise mask the alias floor
    X = np.abs(np.fft.rfft(x * w, 1 << 17)) ** 2; fr = np.fft.rfftfreq(1 << 17, 1 / SR)
    m = (fr > 1000) & (fr < 16000); near = np.zeros_like(fr, bool)
    for n in range(1, int(16500 / f0) + 1):
        near |= np.abs(fr - n * f0) < 4.0
    return 10 * np.log10(X[m & ~near].sum() / X[(fr > 20)].sum() + 1e-20)


def pyrender(f0, p, os_):
    g, w, f, I, R, sig = p
    n = int(1.3 * SR)
    P = L.const(n, f0=f0, b=0.07, g=g, w=w, f=f, I=I, R=R, sig=sig)
    return L.render(P, A, lock='corr', comp=True, focus='vps_full', os_=os_, nquad=512)['y'][int(0.3 * SR):]


worst = dict(H1=0, harm=0, phase=0, band=0)
print('case             f0     H1 line dB (C++ / py)   max|dH2..10| dB   max|dphase| deg   max|dband| dB   inharm 1-16k dB: C++ / py8x / py16x')
for f0 in (30.87, 41.20, 65.41):
    for nm, p in CASES.items():
        c = np.fromfile(f'{dump}/{nm}_{f0:.2f}.f32', dtype=np.float32).astype(float)
        y = pyrender(f0, p, 8)
        lc, lp = lines(c, f0), lines(y, f0)
        h1c, h1p = 20 * np.log10(abs(lc[0]) / A), 20 * np.log10(abs(lp[0]) / A)
        det = p[5] == 0
        ac = 20 * np.log10(np.abs(lc[1:]) / abs(lc[0]) + 1e-12); ap = 20 * np.log10(np.abs(lp[1:]) / abs(lp[0]) + 1e-12)
        sel = (ap > -80) | (ac > -80)
        dh = np.abs(ac - ap)[sel].max() if det and sel.any() else float('nan')
        phc = np.degrees(np.angle(lc[1:] * np.exp(-1j * np.arange(2, 11) * np.angle(lc[0])))); php = np.degrees(np.angle(lp[1:] * np.exp(-1j * np.arange(2, 11) * np.angle(lp[0]))))
        dph = np.abs((phc - php + 180) % 360 - 180)[(ap > -60)].max() if det and (ap > -60).any() else float('nan')
        bc, bp = bands(c), bands(y)
        dbd = max(abs(a - b) for a, b in zip(bc, bp) if max(a, b) > -90) if any(max(a, b) > -90 for a, b in zip(bc, bp)) else 0.0
        extra = ''
        if p[3] == 0 and det:
            extra = f'{inharm(c, f0):7.1f} / {inharm(y, f0):7.1f} / {inharm(pyrender(f0, p, 16), f0):7.1f}'
        print(f'{nm:11} {f0:6.2f}   {h1c:+7.3f} / {h1p:+7.3f}       {dh:8.2f}         {dph:8.2f}       {dbd:8.2f}      {extra}')
        if det:
            worst['H1'] = max(worst['H1'], abs(h1c - h1p))
            if not np.isnan(dh): worst['harm'] = max(worst['harm'], dh)
            if not np.isnan(dph): worst['phase'] = max(worst['phase'], dph)
        worst['band'] = max(worst['band'], dbd)

# ---- waveform null: Python render delayed by the decimator latency (fractional, FFT) vs the C++ output, deterministic cases
def fdelay(x, d):
    n = len(x); X = np.fft.rfft(x); k = np.arange(len(X)); return np.fft.irfft(X * np.exp(-2j * np.pi * k * d / n), n)
import subprocess, re
tau = float(re.search(r'= ([0-9.]+) base samples', subprocess.run([os.path.join(dump, '..', 'bassv2_bench'), 'design', '44100'], capture_output=True, text=True).stdout).group(1))
print(f'waveform null (python render delayed by the decimator latency {tau:.3f} samples vs C++), dB re signal rms, deterministic cases:')
for f0 in (30.87, 65.41):
    for nm in ('core', 'G3peak', 'G4peak', 'VPS6F2', 'C5'):
        n = int(1.3 * SR); p = CASES[nm]
        P = L.const(n, f0=f0, b=0.07, g=p[0], w=p[1], f=p[2], I=p[3], R=p[4], sig=p[5])
        y = L.render(P, A, lock='corr', comp=True, focus='vps_full', os_=8, nquad=512)['y']
        c = np.fromfile(f'{dump}/{nm}_{f0:.2f}.f32', dtype=np.float32).astype(float)
        yd = fdelay(y, tau)[int(0.3 * SR):int(0.3 * SR) + len(c)]
        print(f'  {nm:8} {f0:5.2f} Hz  {10 * np.log10(np.mean((c - yd) ** 2) / np.mean(yd ** 2) + 1e-30):7.1f} dB')
# ---- glide E1 -> C2 on G6 (f0 lane lag emulated: ramp between consecutive tick targets), fundamental level along the glide
n = int(3.0 * SR); i = np.arange(n); tt = (i // 32 * 32) / SR
T = lambda t: 41.20 * (65.41 / 41.20) ** np.clip(t - 1.0, 0, 1)
tk = np.arange(0, n, 32) / SR; Tv = T(tk)
f0s = np.array([np.interp(x, np.arange(len(Tv)) * 32, np.concatenate([[Tv[0]], Tv[:-1]])) if False else 0 for x in []]) if False else None
k = i // 32; fr = (i % 32) / 32; prev = np.concatenate([[Tv[0]], Tv[:-1]])
f0s = prev[k] + (Tv[k] - prev[k]) * fr
P = L.const(n, f0=f0s, b=0.07, g=0.4, w=0.04, f=0.06, I=0.2, R=1.41, sig=0.0)
o = L.render(P, A, lock='corr', comp=True, focus='vps_full', os_=8, nquad=512)
cg = np.fromfile(f'{dump}/glide_E1_C2.f32', dtype=np.float32).astype(float)
yd = fdelay(o['y'], tau)
sel = slice(int(0.3 * SR), int(2.7 * SR))
print(f'glide E1->C2 (G6 without noise): null {10 * np.log10(np.mean((cg[sel] - yd[sel]) ** 2) / np.mean(yd[sel] ** 2)):.1f} dB re rms (python reference has the same lane-lagged f0)')
print('worst:', {k: round(v, 3) for k, v in worst.items()})
