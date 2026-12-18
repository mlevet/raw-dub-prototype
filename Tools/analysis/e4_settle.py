#!/usr/bin/env python3
"""E4 (assessment section 8): Settle and Speed. Offline only.

  e4_settle.py E1DIR E2DIR E4DIR STEMS_ROOT

Part 1  How do reference notes move inside the note? For every note >= 0.3 s with a clear onset (>= 8 dB rise in the
        5 ms envelope near the detected start), track in 10 ms steps (60 ms windows):
          brightness  = power 300-2600 Hz re H1 power (dB), pitch = cents re the note's own late value (250-450 ms).
        Fit  x(t) = x_inf + D exp(-t / tau)  (accepted when |D| >= 4 dB, or >= 10 cents). Report tau and D per group.
Part 2  Model Settle on option A (Grit via mapping M5, pitch): signed, several times. Level-matched listening files, and a
        numeric check of whether depth alone can imitate a different time (it cannot for exponentials; reported anyway).
        Settle:  g(t) = g_rest + S * 0.3 * exp(-t / tau),  pitch = S * 0.5 semitone * exp(-t / tau) (+ = starts sharper and brighter).
"""
import json
import os
import sys

import numpy as np
import soundfile as sf
from scipy.optimize import curve_fit

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import e2_render as R  # noqa: E402

WIN, HOP, TMAX = 0.06, 0.01, 0.45


def frames(y, sr, o, f0):
    out = []
    n = 1 << 16
    fr = np.fft.rfftfreq(n, 1 / sr)
    for t in np.arange(0, TMAX, HOP):
        a = o + int(t * sr)
        seg = y[a:a + int(WIN * sr)]
        if len(seg) < int(WIN * sr):
            break
        X = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), n))
        cand = np.linspace(f0 * 0.94, f0 * 1.06, 61)
        sc = [sum(np.interp(h * c, fr, X) for h in (1, 2, 3)) for c in cand]
        f = cand[int(np.argmax(sc))]
        m = (fr > f * 0.97) & (fr < f * 1.03)
        h1 = (X[m] ** 2).sum()
        bm = (fr >= 300) & (fr < 2600)
        out.append((t + WIN / 2, f, 10 * np.log10((X[bm] ** 2).sum() / h1 + 1e-20)))
    return np.array(out)


def expfit(t, x):
    f = lambda t, xi, d, tau: xi + d * np.exp(-t / tau)
    try:
        p, _ = curve_fit(f, t, x, p0=[x[-1], x[0] - x[-1], 0.08], bounds=([-np.inf, -np.inf, 0.01], [np.inf, np.inf, 1.0]), maxfev=2000)
        return p
    except Exception:
        return None


def ens_fit(T, rng, boots=200):
    """T: (notes, frames) trajectories. Median over notes, fit exp; bootstrap over notes for a 90 % interval of tau."""
    t = np.arange(T.shape[1]) * HOP + WIN / 2
    sel = t > 0.02

    def one(M):
        x = np.nanmedian(M, axis=0)
        p = expfit(t[sel], x[sel])
        return p
    p0 = one(T)
    if p0 is None:
        return None
    taus = []
    for _ in range(boots):
        q = one(T[rng.integers(0, len(T), len(T))])
        if q is not None:
            taus.append(q[2])
    return p0, np.percentile(taus, [5, 95]) if taus else (np.nan, np.nan)


def part1(e1, root):
    print('PART 1: reference notes (bass stems). Ensemble median trajectory per group, exp fit, 90 % bootstrap interval over notes')
    rng = np.random.default_rng(1)
    for name in ('babylon', 'nomadix'):
        d = json.load(open(f'{e1}/{name}.json'))
        y, sr = sf.read(f'{root}/stems/{name}/bass.wav')
        y = y.mean(1)
        ms = int(0.005 * sr)
        env = 20 * np.log10(np.sqrt(np.convolve(y ** 2, np.ones(ms) / ms, 'same')) + 1e-9)
        tr = {'normal': dict(b=[], p=[]), 'accent': dict(b=[], p=[])}
        n_all = 0
        for n in d['notes']:
            if n['dur'] < 0.3:
                continue
            n_all += 1
            a0 = int((n['start'] - 0.09) * sr)
            lo, hi = a0 - int(0.06 * sr), a0 + int(0.06 * sr)
            seg = env[lo:hi]
            if seg.max() - seg.min() < 8:
                continue
            o = lo + int(np.argmax(seg > seg.min() + 0.5 * (seg.max() - seg.min())))
            F = frames(y, sr, o, n['f0'])
            if len(F) < 44:
                continue
            F = F[:44]
            t = F[:, 0]
            late = t > 0.25
            cents = 1200 * np.log2(F[:, 1] / np.median(F[late, 1]))
            cents[np.abs(cents) > 150] = np.nan                       # tracking errors, not bends
            br = F[:, 2] - np.median(F[late, 2])
            key = 'accent' if n['accent'] else 'normal'
            tr[key]['b'].append(br)
            tr[key]['p'].append(cents)
        print(f'  {name}: {n_all} notes >= 0.3 s')
        for key in ('normal', 'accent'):
            for what, unit, label in (('b', 'dB', 'brightness'), ('p', 'cents', 'pitch')):
                T = np.array(tr[key][what])
                if len(T) < 8:
                    print(f'    {key:6} {label:10}: {len(T)} notes (too few)')
                    continue
                r = ens_fit(T, rng)
                if r is None:
                    print(f'    {key:6} {label:10}: {len(T)} notes, no fit')
                    continue
                (xi, dd, tau), (lo_, hi_) = r
                print(f'    {key:6} {label:10}: {len(T):3d} notes  start offset {dd:6.1f} {unit} (+ = higher than the settled value)  tau {tau * 1000:4.0f} ms  [90 %: {lo_ * 1000:.0f}..{hi_ * 1000:.0f}]')
    print()


def model_note(S, tau, g_rest, b, k_of_g, f0=65.4, dur=0.8, depth_g=0.3, semis=0.5):
    n = int(dur * R.SR)
    t = np.arange(n) / R.SR
    e = np.exp(-t / tau)
    g = np.clip(g_rest + S * depth_g * e, 0, 1)
    f = f0 * 2 ** (S * semis * e / 12)
    nos = n * R.OS
    tt = np.arange(nos) / (R.SR * R.OS)
    ee = np.exp(-tt / tau)
    gg = np.clip(g_rest + S * depth_g * ee, 0, 1)
    ff = f0 * 2 ** (S * semis * ee / 12)
    ph = np.cumsum(ff / (R.SR * R.OS)) % 1.0
    k = np.interp(gg, *k_of_g)
    x = np.sin(2 * np.pi * ph)
    y = np.tanh(k * (x + b))
    dcg = np.linspace(0, 1, 201)
    kk = np.interp(dcg, *k_of_g)
    dc = np.array([np.tanh(ki * (np.sin(2 * np.pi * np.arange(2048) / 2048) + b)).mean() for ki in kk])
    y = y - np.interp(gg, dcg, dc)
    from scipy.signal import resample_poly
    y = resample_poly(y, 1, R.OS)
    return y * R.env(len(y), 0.003, 0.1), g


def band_traj(S, tau, g_rest, b, k_of_g, depth_g=0.3):
    """model brightness trajectory: 0.6-2.6 kHz band (dB re H1 power), quasi-static from the Grit path."""
    t = np.arange(0, 0.6, 0.01)
    g = np.clip(g_rest + S * depth_g * np.exp(-t / tau), 0, 1)
    k = np.interp(g, *k_of_g)
    N = 8192
    phi = np.arange(N) / N
    out = []
    for ki in k:
        y = np.tanh(ki * (np.sin(2 * np.pi * phi) + b))
        y -= y.mean()
        C = np.abs(np.fft.rfft(y)[1:N // 2])
        n = np.arange(1, len(C) + 1)
        m = (n * 65.4 >= 600) & (n * 65.4 < 2600)
        out.append(10 * np.log10((C[m] ** 2).sum() / C[0] ** 2 + 1e-20))
    return t, np.array(out)


def part2(e2, e4):
    print('PART 2: modelled Settle (option A, Grit mapping M5, Babylon-C2 Weight)')
    m5 = np.load(f'{e2}/mapM5.npy')
    k_of_g = (m5[0], m5[1])
    res = json.load(open(f'{e2}/e2_fit.json'))
    b = res['A']['stems']['Babylon C2']['b']
    g_rest = 0.35
    os.makedirs(f'{e4}/wav', exist_ok=True)
    gap = np.zeros(int(0.35 * R.SR))

    def render(cases, fname):
        notes = []
        for S, tau in cases:
            y, _ = model_note(S, tau, g_rest, b, k_of_g)
            tail = y[int(0.45 * R.SR):int(0.7 * R.SR)]                    # settled part
            notes.append(y * (0.1 / R.rms(tail)))                         # equal settled loudness: only the onset differs
        x = np.concatenate([np.concatenate([n, gap]) for n in notes])
        R.write(f'{e4}/wav/{fname}', x)
    render([(1, 0.1), (0.5, 0.1), (0, 0.1), (-0.5, 0.1), (-1, 0.1)], 'settle_signs_tau100.wav')
    render([(1, 0.03), (1, 0.1), (1, 0.3), (-1, 0.03), (-1, 0.1), (-1, 0.3)], 'settle_taus_pos_then_neg.wav')
    print('  wrote settle_signs_tau100.wav (S = +1, +.5, 0, -.5, -1 at tau 100 ms) and settle_taus_pos_then_neg.wav (S=+1 then -1 at tau 30/100/300 ms)')
    print('  note: Settle is applied to Grit and pitch with one tau; the settled part of every note is level-matched.')

    # can depth imitate another time? (target tau vs fixed 100 ms with depth scale c)
    print('  Can one fixed tau (100 ms) with a free depth imitate another tau? best scale c, rms error of the 0.6-2.6 kHz band trajectory (0..600 ms)')
    for tau in (0.03, 0.3):
        t, tgt = band_traj(1, tau, g_rest, b, k_of_g)
        best = None
        for c in np.linspace(0.05, 3, 120):
            _, y = band_traj(1, 0.1, g_rest, b, k_of_g, depth_g=0.3 * c)
            e = np.sqrt(np.mean((y - tgt) ** 2))
            if best is None or e < best[0]:
                best = (e, c)
        print(f'    target tau {tau * 1000:.0f} ms: best depth scale {best[1]:.2f}, rms error {best[0]:.1f} dB (band moves {tgt.max() - tgt.min():.0f} dB in the target)')


def main():
    e1, e2, e4, root = sys.argv[1:5]
    os.makedirs(e4, exist_ok=True)
    part1(e1, root)
    part2(e2, e4)


if __name__ == '__main__':
    main()
