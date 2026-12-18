#!/usr/bin/env python3
"""E6 listening comparisons: every file holds the same material three times, in this order, 0.5 s apart:
      [1] no Sub Lock   [2] lock 'quad' (exact quadrature at the control grid)   [3] lock 'corr' (one-cycle correlation)
Level: the three segments are RMS-matched (sounding part). The lock changes loudness by design, so INDEX.txt lists the real offsets;
files named *_raw.wav keep one common gain instead (voice gain 0.5/A: a plain sine of amplitude A peaks at -6 dBFS) so the loudness
consequence is audible; if they would exceed -1 dBFS they are scaled down together and the index says by how much.

  e6_listen.py E1DIR E2DIR E6DIR
"""
import json
import os
import sys

import numpy as np
import soundfile as sf

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import e6_lib as L  # noqa: E402

SR = L.SR
NQ = 1024
index = []


def pick_phrase(e1):
    d = json.load(open(f'{e1}/babylon.json'))
    N = sorted([n for n in d['notes'] if 30 < n['f0'] < 140 and n['dur'] > 0.15], key=lambda n: n['start'])
    best = None
    for i in range(len(N) - 12):
        seg = N[i:i + 12]
        ioi = np.diff([s['start'] for s in seg])
        if ioi.max() > 2.5 or ioi.min() < 0.12:
            continue
        sc = -abs(sum(s['accent'] for s in seg) - 3) - 0.001 * ioi.std()        # about a quarter accents, steady spacing
        if best is None or sc > best[0]:
            best = (sc, seg)
    return best[1]


def phrase_params(notes, extra=None):
    t0 = notes[0]['start'] - 0.09
    on = [n['start'] - 0.09 - t0 + 0.15 for n in notes]
    total = on[-1] + 0.9
    n = int(total * SR)
    t = np.arange(n) / SR
    f0 = np.full(n, notes[0]['f0'])
    g = np.full(n, 0.4)
    env = np.zeros(n)
    for i, nt in enumerate(notes):
        a = int(on[i] * SR)
        end = on[i + 1] - 0.02 if i + 1 < len(notes) else on[i] + 0.7
        end = min(end, on[i] + 0.7)
        b = int(end * SR)
        f0[a:] = nt['f0']
        if nt['accent']:
            g[a:b] = 0.4 + 0.25 * np.exp(-(t[a:b] - on[i]) / 0.1)
        e = np.ones(b - a)
        na, nr = int(0.003 * SR), min(int(0.1 * SR), b - a - 1)
        e[:na] = 0.5 - 0.5 * np.cos(np.pi * np.arange(na) / na)
        e[-nr:] *= 0.5 + 0.5 * np.cos(np.pi * np.arange(nr) / nr)
        env[a:b] = e
    P = L.const(n, f0=f0, g=g)
    if extra:
        for k, v in extra.items():
            P[k] = np.full(n, v, float) if np.isscalar(v) else v
    return P, env


def sustained(f0, secs, env_t=0.02, **kw):
    n = int(secs * SR)
    P = L.const(n, f0=f0)
    for k, v in kw.items():
        P[k] = v(n) if callable(v) else np.full(n, v, float)
    env = np.ones(n)
    na, nr = int(env_t * SR), int(0.2 * SR)
    env[:na] = 0.5 - 0.5 * np.cos(np.pi * np.arange(na) / na)
    env[-nr:] *= 0.5 + 0.5 * np.cos(np.pi * np.arange(nr) / nr)
    return P, env


def make(name, P, env, A, focus='none', raw_too=False, qtpt=None, mmin=None):
    if qtpt:
        L.Q_TPT = qtpt
    if mmin:
        L.M_MIN = mmin
    segs = []
    for lock in ('none', 'quad', 'corr'):
        o = L.render(P, A, lock=lock, comp=True, focus=focus, nquad=NQ)
        segs.append(o['y'] * env)
    L.Q_TPT, L.M_MIN = 8.0, 1.0
    snd = env > 0.05
    rms = [np.sqrt(np.mean(s[snd] ** 2)) for s in segs]
    gap = np.zeros(int(0.5 * SR))
    matched = [s * (rms[0] / r) for s, r in zip(segs, rms)]
    peak = max(np.abs(m).max() for m in matched)
    tgt = 10 ** (-20 / 20) / rms[0]
    x = np.concatenate([np.concatenate([m * tgt, gap]) for m in matched])
    if np.abs(x).max() > 0.95:
        x *= 0.95 / np.abs(x).max()
    sf.write(f'{OUT}/{name}.wav', x.astype(np.float32), SR, subtype='FLOAT')
    pk = [20 * np.log10(np.abs(s).max() / A) for s in segs]
    off = [20 * np.log10(r / rms[0]) for r in rms]
    line = f'{name}.wav  [none | quad | corr]  rms offsets re none: {off[1]:+.1f} / {off[2]:+.1f} dB;  peak re A: {pk[0]:+.1f} / {pk[1]:+.1f} / {pk[2]:+.1f} dB'
    if raw_too:
        g = 0.5 / A
        xr = np.concatenate([np.concatenate([s * g, gap]) for s in segs])
        sc = 1.0
        if np.abs(xr).max() > 0.89:
            sc = 0.89 / np.abs(xr).max()
            xr *= sc
        sf.write(f'{OUT}/{name}_raw.wav', xr.astype(np.float32), SR, subtype='FLOAT')
        line += f';  {name}_raw.wav common gain 0.5/A' + (f' scaled by {20 * np.log10(sc):+.1f} dB to stay under -1 dBFS' if sc < 1 else '')
    index.append(line)
    print(line)


def main():
    global OUT
    e1, e2, e6 = sys.argv[1:4]
    OUT = f'{e6}/wav'
    os.makedirs(OUT, exist_ok=True)
    L.load_m5(e2)
    A, _ = L.A_ref()
    notes = pick_phrase(e1)
    print(f'Babylon phrase: {len(notes)} notes from {notes[0]["start"]:.1f} s, {sum(n["accent"] for n in notes)} accents, f0 {min(n["f0"] for n in notes):.0f}..{max(n["f0"] for n in notes):.0f} Hz')
    index.append(f'phrase = {len(notes)} Babylon notes starting at {notes[0]["start"]:.1f} s (pitches and onsets from E1, accents get +0.25 Grit decaying with tau 100 ms)')

    P, env = phrase_params(notes)
    make('L1_phrase_core', P, env, A, raw_too=True)
    # sustained, accented
    P, env = sustained(30.87, 4.0, g=lambda n: 0.4 + 0.25 * np.exp(-np.arange(n) / SR / 0.1))
    make('L2_B0_sustained_accent', P, env, A)
    P, env = sustained(30.87, 6.0, g=lambda n: L.ramp(n, 0.05, 1.0, 0.0, 6.0))
    make('L3_B0_grit_sweep', P, env, A, raw_too=True)
    P, env = sustained(65.41, 6.0, w=lambda n: L.ramp(n, 0.0, 1.0, 0.0, 6.0), g=0.5)
    make('L3b_C2_fold_sweep', P, env, A)
    # Focus sweeps at B0
    for nm, foc, q, mm in (('L4a_B0_focus_VPS_full', 'vps_full', None, None), ('L4b_B0_focus_VPS_reduced', 'vps_red', None, None),
                           ('L4c_B0_focus_TPT_Q8_full', 'tpt', 8.0, 1.0), ('L4d_B0_focus_TPT_Q3_m3', 'tpt', 3.0, 3.0)):
        P, env = sustained(30.87, 6.0, f=lambda n: L.ramp(n, 0.0, 1.0, 0.0, 6.0), g=0.4)
        make(nm, P, env, A, focus=foc, raw_too=(foc == 'vps_full'), qtpt=q, mmin=mm)
    # Focus on the phrase (reduced VPS and TPT)
    for nm, foc, q, mm in (('L4e_phrase_VPS_full_f0.5', 'vps_full', None, None), ('L4f_phrase_TPT_Q3_m3_f0.5', 'tpt', 3.0, 3.0)):
        P, env = phrase_params(notes, extra=dict(f=0.5))
        make(nm, P, env, A, focus=foc, qtpt=q, mmin=mm)
    # Metal sweep
    P, env = sustained(65.41, 6.0, I=lambda n: L.ramp(n, 0.0, 3.0, 0.0, 6.0), R=1.41, w=0.198)
    make('L5_C2_metal_sweep_R1.41', P, env, A)
    # industrial settings: phrase + sustained B0
    for nm, kw in (('C5', dict(R=1.41, I=1.0, w=0.198)), ('C6', dict(R=1.41, I=1.0, w=0.198, sig=0.4)),
                   ('C7', dict(R=2.76, I=2.0, w=0.466, sig=1.0)), ('C5s2', dict(R=1.41, I=1.0, w=0.198, sig=0.2))):
        P, env = phrase_params(notes, extra=kw)
        make(f'L6_{nm}_phrase', P, env, A, raw_too=(nm == 'C5'))
        P, env = sustained(30.87, 3.0, **kw)
        make(f'L6_{nm}_B0_sustained', P, env, A)
    open(f'{OUT}/INDEX.txt', 'w').write('\n'.join(index))
    print('wrote', OUT)


if __name__ == '__main__':
    main()
