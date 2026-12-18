#!/usr/bin/env python3
"""E9 listening map, part 1: G6 as a permanent timbre with G3-style / G4-style accents (short and long decays), alone and in a minimal context
(demo kick, rimshot, mechanical hi-hat one-shots). Fixed 8x shaper oversampling, corr lock, full-range VPS. Offline; Source/ untouched.
  e9_gallery.py E2DIR E9DIR DEMOSCRATCH
G6 base: R1.41 I.2 w.04 sig.05 f.06 g.4 (E7). G3 accent = Metal+Fold push (I +.25, w +.08), G4 accent = VPS push (f +.20), each as exp(-t/tau) from the onset.
Gain staging: the bass voice has ONE fixed gain for every file (the one that puts the plain G6 line at -15.3 dBFS whole-file RMS, the current demo bass level);
accents are never compensated. The sum goes through the master stage tanh(0.9 x) per AudioEngine.cpp:1050; INDEX.txt lists pre/post peaks.
Drum one-shots are cut from the demo's own dry solo renders (kick: steppers-machines; hi-hat: steppers-machines; rimshot = perc voice of 'steppers').
"""
import os, sys
import numpy as np
import soundfile as sf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import e6_lib as L  # noqa: E402

SR = L.SR
BPM = 74.0
STEP = 60 / BPM / 4
BASE = dict(g=0.4, R=1.41, I=0.2, w=0.04, sig=0.05, f=0.06)
TUNE = 43.65
# (bar, step, semitones above F1, steps held, accent?)
LINE = [(0, 0, 0, 10, 0), (0, 10, 0, 6, 1), (1, 0, 0, 10, 0), (1, 10, 3, 6, 1), (2, 0, 0, 10, 0), (2, 10, 0, 6, 1), (3, 0, 0, 12, 0), (3, 12, 12 * np.log2(65.41 / 43.65), 4, 1)]
BARS = 4


def shots(demo):
    def cut(f, a, b):
        x, sr = sf.read(f'{demo}/{f}'); x = x.mean(1) if x.ndim > 1 else x
        return x[int(a * sr):int(b * sr)]
    return dict(kick=cut('sm_kick.wav', 0.0, 0.40), hat=cut('sm_hihat.wav', 0.19, 0.38), rim=cut('steppers_perc.wav', 12.78, 13.00))


def drums(sh, n):
    y = np.zeros(n)
    def put(x, t, g=1.0):
        a = int(t * SR); m = min(len(x), n - a)
        if m > 0:
            y[a:a + m] += x[:m] * g
    kick = sh['kick'] * (10 ** (-6.6 / 20) / np.abs(sh['kick']).max())     # the demos' kick peak, -6.6 dBFS
    for bar in range(BARS):
        t0 = bar * 16 * STEP
        put(kick, t0); put(kick, t0 + 10 * STEP, 0.8)
        put(sh['rim'], t0 + 8 * STEP)
        for s in range(0, 16, 2):
            put(sh['hat'], t0 + s * STEP, 1.0 if s % 4 == 2 else 0.6)
    return y


def bass_params(accent, tau):
    n = int((BARS * 16 * STEP + 1.2) * SR)
    t = np.arange(n) / SR
    f0 = np.full(n, TUNE); env = np.zeros(n)
    P = L.const(n, f0=f0, **BASE)
    accents = []
    for bar, st, semi, hold, acc in LINE:
        on = (bar * 16 + st) * STEP
        a = int(on * SR); b = int((on + hold * STEP) * SR)
        P['f0'][a:] = TUNE * 2 ** (semi / 12)
        e = np.ones(b - a); na, nr = int(0.003 * SR), int(0.08 * SR)
        e[:na] = 0.5 - 0.5 * np.cos(np.pi * np.arange(na) / na); e[-nr:] *= 0.5 + 0.5 * np.cos(np.pi * np.arange(nr) / nr)
        env[a:b] = e
        if acc and accent:
            kind = accent if accent in ('G3', 'G4') else ('G3' if bar % 2 == 0 else 'G4')
            d = np.zeros(n); m = n - a
            d[a:] = np.exp(-np.arange(m) / SR / tau)
            if kind == 'G3':
                P['I'] = P['I'] + 0.25 * d; P['w'] = P['w'] + 0.08 * d
            else:
                P['f'] = P['f'] + 0.20 * d
    return P, env


def main():
    e2, e9, demo = sys.argv[1:4]
    L.load_m5(e2); A, _ = L.A_ref()
    os.makedirs(f'{e9}/wav', exist_ok=True)
    sh = shots(demo)
    variants = [('V1_G6_alone', None, 0), ('V2_G3_short', 'G3', 0.15), ('V3_G3_long', 'G3', 0.6), ('V4_G4_short', 'G4', 0.15), ('V5_G4_long', 'G4', 0.6),
                ('V6_G3G4_alternating_long', 'mix', 0.5)]
    # fixed bass gain from V1
    P, env = bass_params(None, 0)
    y1 = L.render(P, A, lock='corr', comp=True, focus='vps_full', os_=8, nquad=512)['y'] * env
    gain = 10 ** (-15.3 / 20) / np.sqrt(np.mean(y1 ** 2))
    n = len(y1)
    dr = drums(sh, n)
    sf.write(f'{e9}/wav/E9_drums_stem.wav', np.tanh(0.9 * dr).astype(np.float32), SR, subtype='FLOAT')
    idx = [f'bass gain (fixed for every file) = {gain:.3f} = {20 * np.log10(gain * A / 0.5):+.1f} dB re the 0.5/A voice gain; tempo {BPM:g}; drums: kick -6.6 dBFS peak, rimshot beat 3, hat on the 8ths (offbeats louder), second kick step 10.',
           'Accent notes: bar steps 10 and 12 (4 per file). V6 alternates G3 and G4 per bar.']
    for nm, acc, tau in variants:
        P, env = bass_params(acc, tau)
        y = L.render(P, A, lock='corr', comp=True, focus='vps_full', os_=8, nquad=512)['y'] * env * gain
        mix = np.tanh(0.9 * (y + dr))
        pre = 20 * np.log10(np.abs(y + dr).max()); post = 20 * np.log10(np.abs(mix).max())
        ya = np.tanh(0.9 * y)
        sf.write(f'{e9}/wav/E9_{nm}_bass.wav', ya.astype(np.float32), SR, subtype='FLOAT')
        sf.write(f'{e9}/wav/E9_{nm}_mix.wav', mix.astype(np.float32), SR, subtype='FLOAT')
        line = f'E9_{nm}: bass peak {20 * np.log10(np.abs(y).max()):+.1f} dBFS, rms {20 * np.log10(np.sqrt(np.mean(y ** 2))):+.1f}; mix peak before master {pre:+.1f}, after tanh(.9x) {post:+.1f} dBFS'
        idx.append(line); print(line)
    open(f'{e9}/wav/INDEX.txt', 'w').write('\n'.join(idx))
    print(idx[0])


if __name__ == '__main__':
    main()
