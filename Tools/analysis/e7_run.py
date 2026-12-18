#!/usr/bin/env python3
"""E7: continuous DRAW automation, zipper, aliasing and rapid parameter changes on the selected architecture. Offline only.

  e7_run.py E2DIR E7DIR [suite ...]      suites: zipper alias rapid onset      (default: all)

Architecture under test (e6_lib): Grit A (mapping M5), full-range VPS (v 0.5..5.5), Fold, Metal (PM), Instability (noise on the modulator),
Sub Lock 'corr' (one-cycle causal correlation), 20 Hz high-pass with phase compensation, parameters delivered through ControlGrid-style lanes
(32-sample grid, linear per-sample ramps, one period late).
Evidence labels follow DSP_SOURCE_RULE.md.  Sheet claims used: PARAM-DESIGN-001 (measure alias energy, discontinuities, headroom before a remedy),
NL-ALIAS-001 (the oversampling factor is a measured design result for the actual input and drive), FILT-TIMEVAR-001 (test automation rates and extremes),
RT-EVENT-001 (block-size invariance: the model is block-free by construction; the C++ integration test is [pending]).
Definitions made here ([tested], not from the Sheet): zipper = line at SR/grid or its multiples in (lane output - ideally delayed output) that stands more than
10 dB above the neighbouring floor; alias = energy in (render at OS x - render at 16x), same decimation filter family, same noise; infrasonic = below 20 Hz after the
high-pass; 'sub-fundamental' = 20 Hz .. 0.6 f0.
"""
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import e6_lib as L  # noqa: E402

SR = L.SR


def run(P, A, focus='none', lock='corr', os_=4, grid=None, seed=1):
    return L.render(P, A, lock=lock, comp=True, focus=focus, os_=os_, nquad=512, seed=seed, grid=grid)


def delayed(P, d):
    """the ideal parameter stream delayed by d samples (a lane is exactly this plus its interpolation error)."""
    out = {}
    n = len(P['f0'])
    idx = np.maximum(np.arange(n) - d, 0)
    for k, v in P.items():
        out[k] = v if k in ('f0', 'R') else v[idx]
    return out


def sub_split(y, f0, A):
    x = y[int(0.3 * SR):]
    n = 1 << 17
    X = np.abs(np.fft.rfft(x[:n] * np.hanning(min(len(x), n)), n)) ** 2
    fr = np.fft.rfftfreq(n, 1 / SR)
    line = X[(fr > f0 * .97) & (fr < f0 * 1.03)].sum()
    lo = X[(fr > 2) & (fr < 20)].sum()
    mid = X[(fr >= 20) & (fr < 0.6 * f0)].sum()
    return 10 * np.log10(lo / line + 1e-20), (10 * np.log10(mid / line + 1e-20) if f0 > 33.4 else -np.inf)


def line_dB(y, f0, A, a=0.3, b=None):
    x = y[int(a * SR):int((b or len(y) / SR) * SR)]
    w = np.hanning(len(x))
    n = 1 << 18
    X = np.abs(np.fft.rfft(x * w, n)) * 2 / w.sum()
    fr = np.fft.rfftfreq(n, 1 / SR)
    return 20 * np.log10(X[(fr > f0 * .97) & (fr < f0 * 1.03)].max() / A + 1e-12)


def hf_peak(x, A):
    from scipy.signal import butter, sosfilt
    z = sosfilt(butter(4, 1000 / (SR / 2), 'high', output='sos'), x)
    return 20 * np.log10(np.abs(z).max() / A + 1e-12)


# ------------------------------------------------------------------ zipper
AUTO = [('Weight  b 0..0.9', 'b', 0.0, 0.9, dict(g=0.4), 'none'),
        ('Grit    g .05..1', 'g', 0.05, 1.0, {}, 'none'),
        ('Fold    w 0..1', 'w', 0.0, 1.0, dict(g=0.4), 'none'),
        ('VPS     f 0..1', 'f', 0.0, 1.0, dict(g=0.4), 'vps_full'),
        ('Metal   I 0..2', 'I', 0.0, 2.0, dict(R=1.41, w=0.198), 'none'),
        ('Instab. sigma 0..1', 'sig', 0.0, 1.0, dict(R=1.41, I=1.0, w=0.198), 'none')]


def suite_zipper(A):
    print('=== ZIPPER: sinusoidal automation across the whole range, lane (grid g) vs the ideal stream delayed by g samples. corr lock, C2.')
    print('    cell = rms of the difference re output rms (dB) / grid line SR/g re output rms (dB) / line above its +-300 Hz floor (dB). "Z" marks a zipper (> 10 dB above the floor).')
    n = int(1.6 * SR)
    t = np.arange(n) / SR
    f0 = 65.41
    for name, key, lo, hi, base, foc in AUTO:
        for rate in (0.5, 5.0, 50.0):
            val = lo + (hi - lo) * (0.5 + 0.5 * np.sin(2 * np.pi * rate * t))
            kw = dict(base)
            kw[key] = val
            P = L.const(n, f0=f0, **kw)
            cells = []
            for g in (32, 128, 512):
                y = run(P, A, foc, grid=g)['y']
                r = run(delayed(P, g), A, foc, grid=0)['y']
                d = (y - r)[int(0.4 * SR):]
                rmsy = np.sqrt(np.mean(y[int(0.4 * SR):] ** 2))
                X = np.abs(np.fft.rfft(d * np.hanning(len(d)), 1 << 17)) * 2 / (np.hanning(len(d)).sum())
                fr = np.fft.rfftfreq(1 << 17, 1 / SR)
                fg = SR / g
                m = (fr > fg * 0.99) & (fr < fg * 1.01)
                fl = np.median(X[((fr > fg - 300) & (fr < fg - 50)) | ((fr > fg + 50) & (fr < fg + 300))])
                line = 20 * np.log10(X[m].max() / rmsy + 1e-12)
                pf = 20 * np.log10(X[m].max() / (fl + 1e-12))
                cells.append(f'{20 * np.log10(np.sqrt(np.mean(d ** 2)) / rmsy + 1e-12):6.1f}/{line:6.1f}/{pf:4.0f}{"Z" if pf > 10 and line > -80 else " "}')
            print(f'  {name:19} {rate:5.1f} Hz | g=32 {cells[0]} | g=128 {cells[1]} | g=512 {cells[2]}')
    print('  ("ideal" is per-sample parameters; the lane contributes one grid period of delay (0.73 ms at 32) plus the interpolation error measured here.)\n')


# ------------------------------------------------------------------ alias
ALIAS_SETS = [
    ('core  g.4', dict(g=0.4), 'none'),
    ('core + accent g.65', dict(g=0.65), 'none'),
    ('fold .2 (G 6)', dict(g=0.4, w=0.2), 'none'),
    ('fold .5', dict(g=0.4, w=0.5), 'none'),
    ('fold 1 g1', dict(g=1.0, w=1.0), 'none'),
    ('VPS f.3 (v 2)', dict(g=0.4, f=0.3), 'vps_full'),
    ('VPS f.6 (v 3.5)', dict(g=0.4, f=0.6), 'vps_full'),
    ('VPS f1 (v 5.5)', dict(g=0.4, f=1.0), 'vps_full'),
    ('VPS f.6 + fold .2', dict(g=0.4, f=0.6, w=0.2), 'vps_full'),
    ('Metal I.5 R1.41', dict(g=0.4, R=1.41, I=0.5), 'none'),
    ('C5', dict(g=0.4, R=1.41, I=1.0, w=0.198), 'none'),
    ('C6 (sigma .4)', dict(g=0.4, R=1.41, I=1.0, w=0.198, sig=0.4), 'none'),
    ('C7', dict(g=0.4, R=2.76, I=2.0, w=0.466, sig=1.0), 'none'),
    ('everything high', dict(g=1.0, w=1.0, f=1.0, R=2.76, I=3.0, sig=1.0), 'vps_full'),
]


def band_err(a, b):
    d = a - b
    n = 1 << 17
    D = np.abs(np.fft.rfft(d[:n] * np.hanning(min(len(d), n)), n)) ** 2
    B = np.abs(np.fft.rfft(b[:n] * np.hanning(min(len(b), n)), n)) ** 2
    fr = np.fft.rfftfreq(n, 1 / SR)
    tot = B[fr > 20].sum()
    return [10 * np.log10(D[(fr >= lo) & (fr < hi)].sum() / tot + 1e-20) for lo, hi in ((20, 1000), (1000, 5000), (5000, 16000))]


def suite_alias(A):
    print('=== ALIASING: shaper oversampling 1, 2, 4, 8 vs a 16x reference (same noise, same lock, same decimation family). cells: error in 20-1k / 1-5k / 5-16 kHz, dB re the reference power.')
    n = int(1.2 * SR)
    for pn, f0 in (('C2', 65.41), ('G2', 98.0)):
        print(f'  --- {pn} (f0 {f0} Hz)   [floor check: 8x vs 16x on a benign setting is the comparison floor]')
        for name, kw, foc in ALIAS_SETS:
            kw = dict(kw)
            P = L.const(n, f0=f0, **kw)
            ref = run(P, A, foc, os_=16)['y'][int(0.3 * SR):]
            cells = []
            for o in (1, 2, 4, 8):
                y = run(P, A, foc, os_=o)['y'][int(0.3 * SR):]
                e = band_err(y, ref)
                cells.append(f'{o}x: {e[0]:5.0f}/{e[1]:5.0f}/{e[2]:5.0f}')
            print(f'    {name:20}' + ' | '.join(cells))
    print('  (a proposal, not a Sheet value: moderate settings should keep 1-16 kHz alias <= -60 dB re the signal at the chosen factor; extreme settings may exceed it as roughness.)\n')


# ------------------------------------------------------------------ rapid changes
STEPS = [('Weight .07 -> .9', 'b', 0.07, 0.9, dict(g=0.4), 'none'),
         ('Grit .3 -> 1', 'g', 0.3, 1.0, {}, 'none'),
         ('Grit .05 -> .3', 'g', 0.05, 0.3, {}, 'none'),
         ('Fold 0 -> .5', 'w', 0.0, 0.5, dict(g=0.4), 'none'),
         ('Fold 0 -> .1', 'w', 0.0, 0.1, dict(g=0.4), 'none'),
         ('VPS f .2 -> .8', 'f', 0.2, 0.8, dict(g=0.4), 'vps_full'),
         ('VPS f 0 -> .3', 'f', 0.0, 0.3, dict(g=0.4), 'vps_full'),
         ('Metal I 0 -> 1', 'I', 0.0, 1.0, dict(R=1.41, w=0.198), 'none'),
         ('Metal I 0 -> .3', 'I', 0.0, 0.3, dict(R=1.41), 'none'),
         ('Instab. sigma 0 -> .4', 'sig', 0.0, 0.4, dict(R=1.41, I=1.0, w=0.198), 'none')]


def suite_rapid(A):
    print('=== RAPID CHANGES. (1) hard step in one parameter at t=0.6 s. Click = peak of the 1 kHz high-passed output in the 60 ms around the step, dB re A, for:')
    print('    instant (grid 0, a true vertical edge) | lane (grid 32: the architecture) | 20 ms raised-cosine transition (what a gentle drawn curve gives). corr lock, C2 | B0.')
    n = int(1.4 * SR)
    t = np.arange(n) / SR
    cos20 = lambda a, b: a + (b - a) * np.clip(0.5 - 0.5 * np.cos(np.pi * np.clip((t - 0.6) / 0.02, 0, 1)), 0, 1)
    for name, key, a, b, base, foc in STEPS:
        row = f'  {name:22}'
        for pn, f0 in (('C2', 65.41), ('B0', 30.87)):
            cl = []
            for mode in ('instant', 'lane', 'smooth'):
                val = np.where(t < 0.6, a, b) if mode != 'smooth' else cos20(a, b)
                kw = dict(base)
                kw[key] = val
                P = L.const(n, f0=f0, **kw)
                y = run(P, A, foc, grid=(0 if mode == 'instant' else 32))['y']
                cl.append(hf_peak(y[int(.58 * SR):int(.66 * SR)], A))
            row += f' | {pn}: {cl[0]:6.1f} {cl[1]:6.1f} {cl[2]:6.1f}'
        print(row)
    print('\n    (2) adversarial automation: every parameter gets a new random target in its full range at every control tick (1378 Hz), 3 s.')
    for pn, f0 in (('B0', 30.87), ('C2', 65.41)):
        rs = np.random.default_rng(7)
        n = int(3.0 * SR)
        nt = n // 32 + 2
        def rnd(lo, hi):
            return np.repeat(rs.uniform(lo, hi, nt), 32)[:n]
        P = L.const(n, f0=f0, b=rnd(0, 1.5), g=rnd(0, 1), w=rnd(0, 1), f=rnd(0, 1), I=rnd(0, 3), sig=rnd(0, 1), R=2.76)
        y1 = run(P, A, 'vps_full')
        y2 = run(P, A, 'vps_full')
        fin = np.isfinite(y1['y']).all()
        det = np.array_equal(y1['y'], y2['y'])
        lo, mid = sub_split(y1['y'], f0, A)
        print(f'    {pn}: finite {fin}, repeat render identical {det}, peak {20 * np.log10(np.abs(y1["y"]).max() / A):+.1f} dB re A, fundamental line {line_dB(y1["y"], f0, A):+.2f} dB re A,'
              f' infrasonic (<20 Hz) {lo:+.0f} dB, 20 Hz..0.6 f0 {mid:+.0f} dB re the fundamental')
    print()


# ------------------------------------------------------------------ Metal onset continuity
def suite_onset(A):
    print('=== METAL ONSET: I ramps 0 -> 0.3 over 0.5 s (and 0 -> 0.05): is there any discontinuity as Metal leaves zero? corr lock only, so no lock-method crossing exists.')
    n = int(1.6 * SR)
    t = np.arange(n) / SR
    for pn, f0 in (('B0', 30.87), ('C2', 65.41)):
        for top in (0.05, 0.3):
            P = L.const(n, f0=f0, I=np.clip((t - 0.4) / 0.5, 0, 1) * top, R=1.41, g=0.4)
            o = run(P, A)
            lk = o['lock']
            # lock signal power per cycle
            Lw = int(SR / f0)
            c = np.convolve(lk ** 2, np.ones(Lw) / Lw, 'valid')
            pw = 10 * np.log10(c + 1e-20)
            seg = pw[int(.3 * SR):int(1.2 * SR)]
            step = np.abs(np.diff(seg[::Lw // 2])).max()
            lines = [line_dB(o['y'], f0, A, a, a + 0.25) for a in (0.1, 0.35, 0.6, 0.85, 1.1)]
            print(f'  {pn} I->{top}: lock power per cycle moves at most {step:.2f} dB between half-cycle steps; fundamental line in 0.25 s windows (dB re A): ' + ' '.join(f'{x:+.2f}' for x in lines))
    print()


SUITES = dict(zipper=suite_zipper, alias=suite_alias, rapid=suite_rapid, onset=suite_onset)


def main():
    e2, e7 = sys.argv[1], sys.argv[2]
    want = sys.argv[3:] or list(SUITES)
    L.load_m5(e2)
    A, _ = L.A_ref()
    print(f'A = {A:.4f}; SR {SR}; lanes grid {L.GRID}; shaper oversampling 4 unless stated\n')
    for s in want:
        SUITES[s](A)


if __name__ == '__main__':
    main()
