#!/usr/bin/env python3
"""E2 companion: Grit steepness table and level-matched listening WAVs for options A, B, C.

  e2_render.py E1DIR E2DIR [STEMDIR_babylon STEMDIR_nomadix]

Reads E2DIR/e2_fit.json (from e2_grit_fit.py). Writes into E2DIR/wav:
  <group>_phrase_{ref,A,B,C}.wav   3 normal notes + 1 accent, reference stem excerpt vs each option
  <group>_sweep_{A,B,C}.wav        held note, Grit 0 -> 1 over 8 s at the group's Weight
  salvation_rest_{A,B,C}.wav       Salvation-style held notes, every non-core control at zero
Every file in a set is scaled to the same RMS (the reference excerpt's; sweeps and Salvation: -20 dBFS).
Static timbre, 3 ms attack, 100 ms release, 4x oversampled then decimated. Offline model, not the app.
"""
import json
import os
import sys

import numpy as np
import soundfile as sf
from scipy.signal import resample_poly

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import e2_grit_fit as fit  # noqa: E402

SR, OS = 44100, 4


def kd(opt, g, p):
    """k and d arrays for a Grit coordinate array g."""
    g = np.clip(g, 0, 1)
    if opt == 'A':
        return fit.K0 * (fit.KMAX / fit.K0) ** g, np.full_like(g, 0.5)
    if opt == 'B':
        return np.ones_like(g), 0.5 - (0.5 - fit.DMIN_B) * g
    g1 = 0.5
    gl, gu = np.minimum(g, g1) / g1, np.maximum(g - g1, 0) / (1 - g1)
    return fit.K0 * (p['k1'] / fit.K0) ** gl, 0.5 - (0.5 - p['dmin']) * gu


def dc_table(opt, b, p):
    gs = np.linspace(0, 1, 201)
    k, d = kd(opt, gs, p)
    phi = (np.arange(4096) / 4096)[None, :]
    y = np.tanh(k[:, None] * (np.sin(2 * np.pi * fit.warp(phi, d[:, None])) + b))
    return gs, y.mean(1)


def synth(opt, f0, g_env, b, p, dur_s):
    """g_env: per-output-sample Grit coordinate (len = dur_s*SR). Returns mono at SR."""
    n = len(g_env)
    g = np.repeat(g_env, OS)
    phi = (np.cumsum(np.full(n * OS, f0 / (SR * OS))) % 1.0)
    k, d = kd(opt, g, p)
    y = np.tanh(k * (np.sin(2 * np.pi * fit.warp(phi, d)) + b))
    gs, dc = dc_table(opt, b, p)
    y = y - np.interp(g, gs, dc)
    y = resample_poly(y, 1, OS)
    return y  # raw level; matched later


def env(n, a=0.003, r=0.1):
    e = np.ones(n)
    na, nr = int(a * SR), int(r * SR)
    e[:na] = 0.5 - 0.5 * np.cos(np.pi * np.arange(na) / na)
    e[-nr:] *= 0.5 + 0.5 * np.cos(np.pi * np.arange(nr) / nr)
    return e


def rms(x):
    m = np.abs(x) > 1e-4
    return np.sqrt(np.mean(x[m] ** 2)) if m.any() else 1e-9


def match(sig, target_rms):
    return sig * (target_rms / rms(sig))


def write(path, x):
    x = np.asarray(x)
    pk = np.abs(x).max()
    if pk > 0.99:
        print(f'  WARNING {os.path.basename(path)}: peak {pk:.2f} after level match; scaled to 0.99 (set not exactly matched)')
        x = x * 0.99 / pk
    sf.write(path, x.astype(np.float32), SR, subtype='FLOAT')


def main():
    e1, e2 = sys.argv[1], sys.argv[2]
    stems = {'Babylon C2': (f'{e1}/babylon.json', 36, sys.argv[3] if len(sys.argv) > 3 else None),
             'Nomadix E1': (f'{e1}/nomadix.json', 28, sys.argv[4] if len(sys.argv) > 4 else None)}
    res = json.load(open(f'{e2}/e2_fit.json'))
    P = dict(k1=res['C']['k1'], dmin=res['C']['dmin'])
    os.makedirs(f'{e2}/wav', exist_ok=True)

    # ---- steepness of the Grit response (Babylon C2 resting Weight per option)
    print('GRIT RESPONSE at each option\'s Babylon-C2 Weight: 0.6-2.6 kHz band (dB re H1 power) and H1 level (dB re g=0)')
    gl = np.linspace(0, 1, 11)
    print(f'{"g":>6}' + ''.join(f'{x:7.1f}' for x in gl))
    for o in 'ABC':
        b = res[o]['stems']['Babylon C2']['b']
        kk, dd = kd(o, gl, P)
        phi = (np.arange(fit.N) / fit.N)[None, :]
        y = np.tanh(kk[:, None] * (np.sin(2 * np.pi * fit.warp(phi, dd[:, None])) + b))
        y -= y.mean(1, keepdims=True)
        C = np.fft.rfft(y, axis=1)[:, 1:fit.N // 2] / (fit.N / 2)
        n = np.arange(1, C.shape[1] + 1)
        m = (n * 65.4 >= 600) & (n * 65.4 < 2600)
        band = 10 * np.log10((np.abs(C[:, m]) ** 2).sum(1) / np.abs(C[:, 0]) ** 2 + 1e-20)
        h1 = 20 * np.log10(np.abs(C[:, 0]) / np.abs(C[0, 0]))
        print(f'{o + " band":>6}' + ''.join(f'{v:7.1f}' for v in band))
        print(f'{o + " H1":>6}' + ''.join(f'{v:7.1f}' for v in h1) + f'   max band slope {np.max(np.abs(np.diff(band))) / 0.1:.0f} dB per unit g (= {np.max(np.abs(np.diff(band))):.1f} dB per 0.1)')

    # ---- phrases
    for name, (jp, midi, sd) in stems.items():
        d = json.load(open(jp))
        N = [n for n in d['notes'] if abs(69 + 12 * np.log2(n['f0'] / 440) - midi) < 0.5]
        norm = sorted([n for n in N if not n['accent']], key=lambda n: abs(n['acc_band'] - np.median([m['acc_band'] for m in N if not m['accent']])))
        acc = sorted([n for n in N if n['accent']], key=lambda n: abs(n['acc_band'] - np.median([m['acc_band'] for m in N if m['accent']])))
        pick = [norm[0], norm[1], norm[2], acc[0]]
        f0 = float(np.median([n['f0'] for n in N]))
        slot = int(0.55 * SR)
        L = slot * len(pick)
        # reference excerpts from the bass stem
        ref = np.zeros(L)
        if sd:
            y, sr = sf.read(f'{sd}/bass.wav')
            y = y.mean(1)
            for i, n in enumerate(pick):
                a = int((n['start'] - 0.08 - 0.01) * sr)
                seg = y[a:a + int(0.45 * sr)] * env(int(0.45 * sr), 0.005, 0.05)
                ref[i * slot:i * slot + len(seg)] += seg
        target = rms(ref) if sd else 0.1
        if sd:
            write(f'{e2}/wav/{name.replace(" ", "_")}_phrase_ref.wav', ref)
        for o in 'ABC':
            p = res[o]['stems'][name]
            dg = res[o]['accent']['dg']
            out = np.zeros(L)
            for i in range(4):
                nl = int(0.45 * SR)
                g = np.full(nl, p['g'] + (dg if i == 3 else 0))
                out[i * slot:i * slot + nl] += synth(o, f0, g, p['b'], P, 0.45) * env(nl)
            write(f'{e2}/wav/{name.replace(" ", "_")}_phrase_{o}.wav', match(out, target))
        # sweeps
        for o in 'ABC':
            p = res[o]['stems'][name]
            g = np.linspace(0, 1, 8 * SR)
            x = synth(o, f0, g, p['b'], P, 8) * env(len(g), 0.01, 0.3)
            write(f'{e2}/wav/{name.replace(" ", "_")}_sweep_{o}.wav', match(x, 10 ** (-20 / 20)))

    # ---- Salvation at rest: held quarter notes at 135.6 bpm, B1 C2 C#2 C2
    q = int(60 / 135.6 * SR)
    for o in 'ABC':
        p = res[o]['doc']['Salvation']
        out = []
        for f0 in (61.7, 65.4, 69.3, 65.4):
            nl = int(q * 0.92)
            x = synth(o, f0, np.full(nl, p['g']), p['b'], P, 0) * env(nl, 0.003, 0.05)
            out.append(np.concatenate([x, np.zeros(q - nl)]))
        write(f'{e2}/wav/salvation_rest_{o}.wav', match(np.concatenate(out * 2), 10 ** (-20 / 20)))
    print('\nWAVs in', f'{e2}/wav')


if __name__ == '__main__':
    main()
