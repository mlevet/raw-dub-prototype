#!/usr/bin/env python3
"""E6 assessment (after the first listening round): genuine failures vs measurement limits, a split-layer comparison, gain staging.
No new lock is developed here. Offline only.

  e6_assess.py E2DIR E6DIR [part ...]     parts: metal split stage

metal  Re-measures the E6 Metal grid with a long-window fundamental (1 s Hann line at f0, which separates sidebands >= ~3 Hz away) and an
       8-cycle demodulation (collapse detector), and classifies every case:
         ok            |H1 line| <= 1 dB re A and 1-cycle excursion <= 3 dB
         moves         H1 line within 1 dB but the 1-cycle value moves > 3 dB   (sideband beating: musically acceptable, a measurement artefact)
         level error   1 dB < |H1 line| <= 6 dB
         failure       |H1 line| > 6 dB, or the 8-cycle fundamental falls more than 6 dB below A at any time (collapse)
       and reports infrasonic energy (2 Hz .. 0.6 f0, after the 20 Hz high-pass) in dB re the fundamental.
split  Can a high-pass on the harmonic layer remove the fundamental instead of a lock?  Butterworth H1/H2/H3 gain and phase.
stage  Gain staging: the master stage is tanh(0.9 x) per channel (AudioEngine.cpp); effect on a kick riding on a loud bass.
"""
import os
import sys

import numpy as np
from scipy.signal import butter, freqs

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import e6_lib as L  # noqa: E402

SR = L.SR
PITCH = {'B0': 30.87, 'E1': 41.20, 'C2': 65.41}


def line_db(y, f0, A):
    x = y[int(0.3 * SR):int(1.3 * SR)]
    w = np.hanning(len(x))
    n = 1 << 18
    X = np.abs(np.fft.rfft(x * w, n)) * 2 / w.sum()
    fr = np.fft.rfftfreq(n, 1 / SR)
    m = (fr > f0 * 0.97) & (fr < f0 * 1.03)
    return 20 * np.log10(X[m].max() / A + 1e-12), X, fr


def demod_db(y, theta, f0, A, cycles):
    z = 2 * y * (np.sin(theta) + 1j * np.cos(theta))
    c = np.concatenate([[0], np.cumsum(z)])
    Lw = int(round(cycles * SR / f0))
    i = np.arange(len(y))
    lo, hi = i - Lw // 2, i - Lw // 2 + Lw
    ok = (lo >= 0) & (hi <= len(y))
    D = np.zeros(len(y), complex)
    D[ok] = (c[hi[ok]] - c[lo[ok]]) / Lw
    return 20 * np.log10(np.abs(D) / A + 1e-12), ok


def part_metal(A):
    Rs = (1.2, 1.41, 1.7, 2.3, 2.76, 3.5, 4.7, 6.3)
    Is = (0.5, 1.0, 1.5, 2.4, 3.5, 5.0)
    print('METAL grid re-measured. 48 settings x fold {0, 0.4} per pitch and lock = 96 cases. Categories: ok / moves (beating only) / level error / failure')
    for pn, f0 in PITCH.items():
        for lock in ('quad', 'corr'):
            cats = {'ok': 0, 'moves': 0, 'level error': 0, 'failure': 0}
            fails, subs, lines, exc = [], [], [], []
            for R in Rs:
                for I in Is:
                    for w in (0.0, 0.4):
                        n = int(1.4 * SR)
                        P = L.const(n, f0=f0, g=0.4, R=R, I=I, w=w)
                        o = L.render(P, A, lock=lock, comp=True, focus='none', nquad=1024)
                        ln, X, fr = line_db(o['y'], f0, A)
                        d1, ok1 = demod_db(o['y'], o['theta'], f0, A, 1)
                        d8, ok8 = demod_db(o['y'], o['theta'], f0, A, 8)
                        s = slice(int(.3 * SR), int(1.3 * SR))
                        m1 = ok1.copy(); m1[:s.start] = False; m1[s.stop:] = False
                        m8 = ok8.copy(); m8[:s.start] = False; m8[s.stop:] = False
                        e1 = d1[m1].max() - d1[m1].min()
                        coll = d8[m8].min() < -6
                        if abs(ln) > 6 or coll:
                            c = 'failure'
                            fails.append((R, I, w, ln, d8[m8].min()))
                        elif abs(ln) > 1:
                            c = 'level error'
                        elif e1 > 3:
                            c = 'moves'
                        else:
                            c = 'ok'
                        cats[c] += 1
                        lines.append(ln)
                        exc.append(e1)
                        pw = X ** 2
                        pf = pw[(fr > f0 * .97) & (fr < f0 * 1.03)].max() * 6   # bin power -> band power (coarse, constant factor cancels in comparisons)
                        sub = pw[(fr > 2) & (fr < 0.6 * f0)].sum()
                        subs.append(10 * np.log10(sub / pw[(fr > f0 * .97) & (fr < f0 * 1.03)].sum() + 1e-20))
            subs = np.array(subs)
            print(f'  {pn} {lock:5}: ok {cats["ok"]:2d}  moves {cats["moves"]:2d}  level error {cats["level error"]:2d}  failure {cats["failure"]:2d}   '
                  f'| H1 line dB re A: median {np.median(lines):+.2f}, range {min(lines):+.1f}..{max(lines):+.1f}; 1-cycle excursion median {np.median(exc):.1f} dB'
                  f' | infrasonic re fundamental: median {np.median(subs):+.0f}, worst {subs.max():+.0f} dB ({(subs > -10).sum()} cases above -10 dB)')
            if fails:
                shown = sorted(fails, key=lambda f: -abs(f[3]))[:5]
                print('         worst failures (R, I, fold: line dB, 8-cycle min dB): ' + '; '.join(f'R{R} I{I} w{w}: {ln:+.1f}, {mn:+.1f}' for R, I, w, ln, mn in shown))
    print()


def part_split():
    print('SPLIT-LAYER via high-pass on the harmonic layer: Butterworth high-pass at fc = c f0; gain (dB) and phase (deg) at H1, H2, H3. '
          'To replace the lock it must remove H1 by >= 30 dB.')
    print('  order  c     H1 dB   H2 dB  H2 deg   H3 dB  H3 deg')
    for n in (2, 4, 6):
        for c in (1.2, 1.6, 2.0, 2.4, 3.0):
            b, a = butter(n, 1.0, 'high', analog=True)
            w, h = freqs(b, a, worN=[1 / c, 2 / c, 3 / c])
            print(f'  {n}      {c:3.1f}  {20 * np.log10(abs(h[0])):7.1f} {20 * np.log10(abs(h[1])):7.1f} {np.degrees(np.angle(h[1])):7.0f} {20 * np.log10(abs(h[2])):7.1f} {np.degrees(np.angle(h[2])):7.0f}')
    print('  (analytic prototype response: derived; no stability or time-varying claim is made here, see FILT-TIMEVAR-001)\n')


def part_stage():
    print('GAIN STAGING: master stage tanh(0.9 x) per channel (AudioEngine.cpp:1050). A kick tone (61 Hz, 0.47 = -6.6 dBFS, the demos\' kick peak) on top of')
    print('a bass sine at 45 Hz of amplitude a. Output lines at 61 Hz (kick) and 45 Hz (bass); change re no-bass / re linear, and the peak after the stage.')
    t = np.arange(SR * 2) / SR
    kick = 0.47 * np.sin(2 * np.pi * 61 * t)
    s61, c61 = np.sin(2 * np.pi * 61 * t), np.cos(2 * np.pi * 61 * t)
    s45, c45 = np.sin(2 * np.pi * 45 * t), np.cos(2 * np.pi * 45 * t)
    amp = lambda y, s, c: 2 * np.hypot((y * s).mean(), (y * c).mean())
    base = amp(np.tanh(0.9 * kick), s61, c61)
    print('  bass peak dBFS   kick line change dB   bass line vs linear dB   3rd harmonic of the bass dB re its fundamental   sum peak after stage')
    for a_db in (-20, -14, -9.8, -7.4, -3, 0, 3, 6, 9):
        a = 10 ** (a_db / 20)
        x = a * np.sin(2 * np.pi * 45 * t) + kick
        y = np.tanh(0.9 * x)
        kl = 20 * np.log10(amp(y, s61, c61) / base)
        bl = 20 * np.log10(amp(y, s45, c45) / a)
        h3 = 20 * np.log10(amp(y, np.sin(2 * np.pi * 135 * t), np.cos(2 * np.pi * 135 * t)) / (amp(y, s45, c45) + 1e-12) + 1e-12)
        print(f'  {a_db:+6.1f}            {kl:+7.1f}               {bl:+7.1f}                 {h3:7.1f}                                     {20 * np.log10(np.abs(y).max()):+6.1f} dBFS')
    print()


def main():
    e2, e6 = sys.argv[1], sys.argv[2]
    want = sys.argv[3:] or ['metal', 'split', 'stage']
    L.load_m5(e2)
    A, _ = L.A_ref()
    if 'split' in want:
        part_split()
    if 'stage' in want:
        part_stage()
    if 'metal' in want:
        part_metal(A)


if __name__ == '__main__':
    main()
