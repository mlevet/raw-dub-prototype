#!/usr/bin/env python3
"""E8: independence and resolution of the controls, accent intensity/duration, targeted oversampling comparison. Offline, Source/ untouched.
  e8_run.py E1DIR E2DIR E8DIR [suite ...]     suites: desc resolve accent os      (default: all)
Architecture: Grit A (M5), full-range VPS, Fold, Metal (PM) and Instability, Sub Lock 'corr', 20 Hz HP compensation, ControlGrid lanes, shaper 4x unless stated.
Descriptors (all measured on the locked, high-passed output over 1 s of a held note, C2 unless stated; definitions are mine = tested, not Sheet values):
  cent   log2 octaves of the power centroid of harmonics n>=2 above f0         (brightness weighted by where the energy is)
  bright dB, 1-5 kHz power re total power above 20 Hz                           (audible bite)
  o/e    dB, power of odd n>=3 over power of even n>=2                           (odd/even character)
  inh    dB, power in 20 Hz-5 kHz more than 1.5 Hz from any harmonic re harmonic power  (inharmonicity / roughness; noise counts here)
  pk     overtone number n>=2 with most power, and its level re H1 (dB)
  rms    dB re A
PSY-GROUP-001: descriptors are not complete perceptual coordinates, so everything below is a hypothesis to be confirmed by ear.
"""
import os, sys
import numpy as np
import soundfile as sf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import e6_lib as L  # noqa: E402

SR = L.SR
A = None


def go(P, focus, os_=4):
    return L.render(P, A, lock='corr', comp=True, focus=focus, os_=os_, nquad=512)['y']


def desc(y, f0, a=0.6, b=1.6):
    x = y[int(a * SR):int(b * SR)]
    w = np.hanning(len(x)); n = 1 << 17
    X = np.abs(np.fft.rfft(x * w, n)) ** 2
    fr = np.fft.rfftfreq(n, 1 / SR)
    tot = X[fr > 20].sum()
    nmax = int(5000 // f0)
    hp = np.zeros(nmax + 1)
    lines = np.zeros_like(fr, bool)
    for k in range(1, nmax + 1):
        m = np.abs(fr - k * f0) < 1.5
        hp[k] = X[m].sum(); lines |= m
    ov = hp[2:]
    ns = np.arange(2, nmax + 1)
    cent = np.log2((ns * ov).sum() / ov.sum() / 1.0) if ov.sum() > 0 else 0.0
    odd = hp[3::2].sum(); even = hp[2::2].sum()
    inh = X[(fr > 20) & (fr < 5000) & ~lines].sum()
    pkn = ns[np.argmax(ov)]
    return dict(cent=cent, bright=10 * np.log10(X[(fr > 1000) & (fr < 5000)].sum() / tot + 1e-20),
                oe=10 * np.log10(odd / (even + 1e-20) + 1e-20), inh=10 * np.log10(inh / (hp.sum() + 1e-20) + 1e-20),
                pk=int(pkn), pkdb=10 * np.log10(hp[pkn] / (hp[1] + 1e-20) + 1e-20), rms=20 * np.log10(np.sqrt(np.mean(x ** 2)) / A + 1e-12))


KEYS = ['cent', 'bright', 'oe', 'inh', 'pkdb', 'rms']
S0 = dict(g=0.4)                                                    # G1: clean core
S1 = dict(g=0.4, R=1.41, I=0.2, w=0.04, sig=0.05, f=0.06)           # G6 hint
RANGES = dict(b=(0.0, 1.5), g=(0.0, 1.0), w=(0.0, 1.0), f=(0.0, 1.0), I=(0.0, 3.0), sig=(0.0, 1.0))


def state(base, f0, **ov):
    kw = dict(base); kw.update(ov)
    if 'R' not in kw:
        kw['R'] = 1.41
    return L.const(int(1.8 * SR), f0=f0, **kw)


def measure(base, f0, **ov):
    kw = dict(base); kw.update(ov)
    return desc(go(state(base, f0, **ov), 'vps_full'), f0)


# ---------------------------------------------------------------- 1: descriptor response, Jacobian, similarity
def suite_desc():
    print('=== E8-1 control -> descriptor response. Finite difference over +5% of each control range (and -5% where at the top), per unit of 10% range. C2.')
    names = list(RANGES)
    for sn, base in (('G1 clean', S0), ('G6 hint', S1)):
        f0 = 65.41
        d0 = measure(base, f0)
        print(f'--- base {sn}: ' + ' '.join(f'{k} {d0[k]:+.2f}' for k in KEYS) + f' (peak overtone n={d0["pk"]})')
        J = {}
        for c in names:
            lo, hi = RANGES[c]
            cur = base.get(c, 0.07 if c == 'b' else 0.0)
            step = 0.05 * (hi - lo)
            if c == 'b':
                cur = 0.07
            up = min(hi, cur + step)
            d1 = measure(base, f0, **{c: up})
            J[c] = np.array([(d1[k] - d0[k]) / (up - cur) * 0.1 * (hi - lo) for k in KEYS])
            print(f'  {c:4} per +10%: ' + ' '.join(f'{k} {v:+6.2f}' for k, v in zip(KEYS, J[c])))
        scale = np.array([max(np.abs(J[c][i]) for c in names) + 1e-9 for i in range(len(KEYS))])
        print('  cosine similarity of control vectors (descriptors normalised by their largest response); |cos| > 0.9 = same effect:')
        print('       ' + ' '.join(f'{c:>6}' for c in names))
        for a in names:
            va = J[a] / scale
            print(f'  {a:4} ' + ' '.join(f'{(va @ (J[b] / scale)) / (np.linalg.norm(va) * np.linalg.norm(J[b] / scale) + 1e-12):6.2f}' for b in names))
    print()


# ---------------------------------------------------------------- 2: resolution between G1 and G6
def suite_resolve():
    print('=== E8-2 RESOLUTION. How much of each control travels the audible gap between G1 (clean) and G6 (hint)? Metric: bright (dB re total, 1-5 kHz);')
    print('    taking 1 dB of bright as one step (an assumption, not a measured JND). Each control moved alone from the clean core, C2.')
    f0 = 65.41
    base = measure(S0, f0)['bright']; tgt = measure(S1, f0)['bright']
    print(f'  G1 bright {base:+.1f} dB, G6 bright {tgt:+.1f} dB: gap {tgt - base:.1f} dB')
    for c, vals in (('g', [0.4, 0.45, 0.5, 0.55, 0.6, 0.7, 0.85, 1.0]), ('b', [0.07, 0.15, 0.3, 0.5, 0.75, 1.0, 1.5]),
                    ('w', [0.0, 0.01, 0.02, 0.04, 0.08, 0.15, 0.3, 0.6, 1.0]), ('f', [0.0, 0.01, 0.02, 0.04, 0.06, 0.1, 0.2, 0.4, 1.0]),
                    ('I', [0.0, 0.05, 0.1, 0.2, 0.4, 0.8, 1.5, 3.0]), ('sig', [0.0, 0.05, 0.1, 0.2, 0.4, 0.7, 1.0])):
        kw = {}
        row = []
        for v in vals:
            ov = {c: v}
            if c in ('sig', 'I'):
                ov['R'] = 1.41
                if c == 'sig':
                    ov['I'] = 1.0
            d = measure(S0, f0, **ov)
            row.append((v, d['bright'], d['inh'], d['rms']))
        s = ' '.join(f'{v:g}:{b:+.0f}' for v, b, _, _ in row)
        crossing = next((v for v, b, _, _ in row if b >= tgt), None)
        print(f'  {c:3} bright vs value  {s}   | first value reaching the G6 level: {crossing}')
    print('  (sig is shown at Metal I=1 R1.41 because Instability only acts through the modulator; inh/rms in the sweeps are in the script output if needed.)\n')


# ---------------------------------------------------------------- 3: accent intensity / duration
def band_track(y, f0, hop=0.025, win=0.08):
    out = []
    n = int(win * SR); h = int(hop * SR); w = np.hanning(n)
    for a in range(0, len(y) - n, h):
        X = np.abs(np.fft.rfft(y[a:a + n] * w, 1 << 14)) ** 2
        fr = np.fft.rfftfreq(1 << 14, 1 / SR)
        out.append(10 * np.log10(X[(fr > 1000) & (fr < 5000)].sum() / X[fr > 20].sum() + 1e-20))
    return np.arange(len(out)) * hop + win / 2, np.array(out)


def suite_accent():
    print('=== E8-3 ACCENTS: one event at t=0.4 s on the G6 hint, parameter p jumps by `amp` and decays exponentially with tau; a held C2 note, 4 s.')
    print('    per cell: peak = bright dB above the pre-accent level / t50 = time (ms) after the event for bright to fall halfway back, tau-matched ratio t50/(0.69 tau).')
    print('    Accent parameters: I (Metal, R1.41), w (Fold), f (VPS), g (Grit), sig (Instability at I>=0.2).')
    f0 = 65.41
    n = int(4.0 * SR); t = np.arange(n) / SR
    amps = dict(I=(0.3, 0.6, 1.2), w=(0.05, 0.1, 0.2), f=(0.1, 0.2, 0.4), g=(0.1, 0.25, 0.5), sig=(0.1, 0.2, 0.4))
    for p, av in amps.items():
        print(f'  {p}: amp ' + '/'.join(f'{a:g}' for a in av))
        for tau in (0.08, 0.25, 0.7, 1.5):
            cells = []
            for a in av:
                e = np.where(t >= 0.4, a * np.exp(-(t - 0.4) / tau), 0.0)
                kw = dict(S1)
                kw[p] = np.minimum(RANGES[p][1], kw.get(p, 0.0) + e) if p != 'g' else kw['g'] + e
                if p == 'sig':
                    kw['I'] = max(kw['I'], 0.2)
                P = L.const(n, f0=f0, **kw)
                y = go(P, 'vps_full')
                tt, tr = band_track(y, f0)
                pre = tr[(tt > 0.15) & (tt < 0.36)].mean()
                seg = tr[tt >= 0.4]
                pk = seg.max() - pre
                k0 = np.argmax(seg)
                half = pre + 0.5 * pk
                idx = np.where(seg[k0:] <= half)[0]
                t50 = (idx[0] * 0.025 * 1000) if len(idx) else float('nan')
                cells.append(f'{pk:5.1f}/{t50:5.0f}')
            print(f'    tau {tau * 1000:5.0f} ms | ' + ' | '.join(cells))
    print()


# ---------------------------------------------------------------- 4: oversampling comparison (alias numbers + wavs)
def suite_os(out):
    from e6_listen import pick_phrase, phrase_params
    import e7_listen as E7
    print('=== E8-4 OVERSAMPLING 1x / 4x / 8x on G3, G4, G6 and VPS .6 + Fold .2: alias error vs a 16x reference (20-1k / 1-5k / 5-16 kHz, dB re reference) and level-matched wavs.')
    n = int(1.2 * SR)
    sets = [('G3 accent peak (I .45, w .12)', dict(R=1.41, I=0.45, w=0.12), 'none'), ('G4 accent peak (f .25)', dict(f=0.25), 'vps_full'),
            ('G6 steady hint', dict(R=1.41, I=0.2, w=0.04, sig=0.05, f=0.06), 'vps_full'), ('VPS .6 + fold .2', dict(f=0.6, w=0.2), 'vps_full')]
    from e7_run import band_err
    for pn, f0 in (('C2', 65.41), ('G2', 98.0), ('C3', 130.8)):
        for name, kw, foc in sets:
            P = L.const(n, f0=f0, g=0.4, **kw)
            ref = L.render(P, A, lock='corr', comp=True, focus=foc, os_=16, nquad=512)['y'][int(.3 * SR):]
            cells = []
            for o in (1, 4, 8):
                y = L.render(P, A, lock='corr', comp=True, focus=foc, os_=o, nquad=512)['y'][int(.3 * SR):]
                e = band_err(y, ref)
                cells.append(f'{o}x {e[0]:4.0f}/{e[1]:4.0f}/{e[2]:4.0f}')
            print(f'  {pn} {name:30} ' + ' | '.join(cells))
    os.makedirs(f'{out}/wav', exist_ok=True)
    notes = pick_phrase(E1DIR)
    idx = []
    for nm, ex, foc in (('O1_G3', dict(R=1.41, I=0.45, w=0.12), 'none'), ('O2_G4', dict(f=0.25), 'vps_full'),
                        ('O3_G6', dict(R=1.41, I=0.2, w=0.04, sig=0.05, f=0.06), 'vps_full'), ('O4_VPS.6_fold.2', dict(f=0.6, w=0.2), 'vps_full')):
        P, env = phrase_params(notes, extra=ex)
        segs = [L.render(P, A, lock='corr', comp=True, focus=foc, os_=o, nquad=512)['y'] * env for o in (1, 4, 8)]
        rms = [np.sqrt(np.mean(s[env > .05] ** 2)) for s in segs]
        gap = np.zeros(int(0.5 * SR)); g0 = 10 ** (-20 / 20) / rms[0]
        x = np.concatenate([np.concatenate([s * (rms[0] / r) * g0, gap]) for s, r in zip(segs, rms)])
        sf.write(f'{out}/wav/{nm}_1x_4x_8x.wav', x.astype(np.float32), SR, subtype='FLOAT')
        idx.append(f'{nm}_1x_4x_8x.wav  [1x | 4x | 8x] corr lock, whole Babylon phrase at constant settings (the settings of the accent peaks / hint), RMS-matched')
    open(f'{out}/wav/INDEX_os.txt', 'w').write('\n'.join(idx))
    print('  wavs:', *idx, sep='\n    ')
    print()


def main():
    global A, E1DIR
    E1DIR, e2, e8 = sys.argv[1:4]
    want = sys.argv[4:] or ['desc', 'resolve', 'accent', 'os']
    L.load_m5(e2)
    A, _ = L.A_ref()
    os.makedirs(e8, exist_ok=True)
    for s in want:
        {'desc': suite_desc, 'resolve': suite_resolve, 'accent': suite_accent, 'os': lambda: suite_os(e8)}[s]()


if __name__ == '__main__':
    main()
