#!/usr/bin/env python3
"""E9b: three minimal four-bar bass patterns (articulation, silence, rhythmic interaction). Offline Bass V2 prototype, nothing new in the synthesis.
  e9b_patterns.py E2DIR E9bDIR DEMOSCRATCH
74 BPM, 16 steps per bar; each step = one 16th at 74 BPM = one 8th at the 148 BPM double-time feel (step = 202.7 ms). Strictly quantised: every note starts on a step.
Same drum stem as E9 (kick steps 0 and 10 at 80%, rimshot step 8, hi-hat on the even steps with odd-quarter offbeats at full level, others at 0.6) for the main comparison; second drum mix = hi-hat -4 dB.
No reverb, delay, humanisation, mastering change or extra instrument. Voice: corr lock, full-range VPS, fixed 8x shaper, bass gain fixed (same as E9, no compensation), master tanh(0.9 x).
"""
import os, sys
import numpy as np
import soundfile as sf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import e6_lib as L  # noqa: E402
from e9_gallery import shots, STEP, BARS, TUNE, SR  # noqa: E402

G6 = dict(g=0.4, R=1.41, I=0.2, w=0.04, sig=0.05, f=0.06)
CLEAN = dict(g=0.4, R=1.41, I=0.05, w=0.01, sig=0.0, f=0.02)          # pattern C start: cleaner than G6
ACC = {'G3': dict(I=0.25, w=0.08), 'G4': dict(f=0.20), 'G3strong': dict(I=0.70, w=0.20)}
NAMES = {0: 'F1', 3: 'Ab1', 5: 'Bb1', 7: 'C2', 12: 'F2'}
BASS_GAIN = 0.209                                                      # E9: plain G6 line at -15.3 dBFS RMS, kept fixed
# (bar 1-4, step 0-15, semitones above F1 (43.65 Hz), length in steps, accent or None)
PATTERNS = {
    'A_heavy_digital_roots': dict(base=G6, notes=[
        *[(b, s, 0, l, None) for b in (1, 2, 4) for s, l in ((0, 2), (4, 1), (6, 2), (12, 1))],
        (3, 0, 0, 9, None), (3, 12, 0, 1, None)], accent_note={(4, 6): 'G3'}, descr='short gated F1 roots, big silences, bar 3 has the one long note (9 steps), one G3 accent (bar 4 step 6)'),
    'B_mechanical_syncopation': dict(base=G6, notes=[
        (1, 3, 0, 2, None), (1, 7, 0, 1, None), (1, 9, 0, 1, None), (1, 12, 7, 2, None), (1, 15, 0, 1, None),
        (2, 2, 0, 1, None), (2, 5, 3, 2, None), (2, 9, 0, 1, None), (2, 12, 12, 1, 'G4'), (2, 15, 0, 1, None),
        (3, 3, 0, 2, None), (3, 7, 0, 1, None), (3, 9, 0, 1, None), (3, 12, 7, 2, None),
        (4, 3, 0, 2, None), (4, 6, 3, 1, None), (4, 9, 0, 1, None), (4, 11, 7, 1, None), (4, 12, 12, 1, 'G4')], accent_note=None,
        descr='anticipations on steps 9 and 15 (kicks at 10 and 0), delayed answers on 3 and 12, fifth (C2) and octave (F2), G4 accents on the octave notes'),
    'C_radical_minimalism': dict(base=CLEAN, notes=[
        (1, 0, 0, 6, None), (2, 10, 0, 2, 'G3strong'), (3, 4, 3, 5, None), (4, 10, 0, 2, 'G3strong')], accent_note=None,
        descr='four notes only, round near-clean start, a strong metallic (G3-strong) accent in bars 2 and 4'),
}
TAUS = {'short': 0.15, 'long': 0.60}


def f0_of(semi):
    return TUNE * 2 ** (semi / 12)


def build(pat, tau, gate=False):
    n = int((BARS * 16 * STEP + 1.2) * SR)
    P = L.const(n, f0=TUNE, **pat['base'])
    env = np.zeros(n)
    acc_log = []
    for bar, st, semi, ln, ac in pat['notes']:
        acc = ac or (pat['accent_note'] or {}).get((bar, st))
        on = ((bar - 1) * 16 + st) * STEP
        a = int(on * SR); b = int((on + ln * STEP) * SR)
        P['f0'][a:] = f0_of(semi)
        e = np.ones(b - a); na = int(0.003 * SR); nr = min(int(0.08 * SR), (b - a) // 2)
        e[:na] = 0.5 - 0.5 * np.cos(np.pi * np.arange(na) / na)
        e[-nr:] *= 0.5 + 0.5 * np.cos(np.pi * np.arange(nr) / nr)
        env[a:b] = e
        if acc:
            d = np.zeros(n); end = b if gate else n; d[a:end] = np.exp(-np.arange(end - a) / SR / tau)   # gate=True: the accent is cut with the note (D7 per-note); False: carries over
            for k, v in ACC[acc].items():
                P[k] = P[k] + v * d
            acc_log.append((bar, st, acc))
    return P, env


def drums(sh, n, hat_db):
    y = np.zeros(n)
    def put(x, t, g=1.0):
        a = int(t * SR); m = min(len(x), n - a)
        if m > 0:
            y[a:a + m] += x[:m] * g
    kick = sh['kick'] * (10 ** (-6.6 / 20) / np.abs(sh['kick']).max())
    hg = 10 ** (hat_db / 20)
    for bar in range(BARS):
        t0 = bar * 16 * STEP
        put(kick, t0); put(kick, t0 + 10 * STEP, 0.8); put(sh['rim'], t0 + 8 * STEP)
        for s in range(0, 16, 2):
            put(sh['hat'], t0 + s * STEP, hg * (1.0 if s % 4 == 2 else 0.6))
    return y


def document(out):
    L_ = ['E9b pattern sheet. Tempo 74 BPM, 16 steps per bar (step = 1/16 at 74 BPM = 1/8 at the 148 BPM double-time feel = %.1f ms), 4 bars, steps counted 0..15 from the bar start, all quantised.' % (STEP * 1000),
          f'Pitch: tune {TUNE} Hz = F1; semitone offsets from F1 (F1 0, Ab1 +3, Bb1 +5, C2 +7, F2 +12). Note envelope: 3 ms raised-cosine attack, gate = length x step, 80 ms (or half the note) raised-cosine release. No overlap or legato.',
          'Voice: Grit A (M5) g 0.4 at rest, Weight 0.07, Metal ratio 1.41 constant, full-range VPS, Sub Lock corr, 20 Hz HP compensation, ControlGrid lanes, shaper 8x. Bass gain fixed at %.3f for every file (no per-file compensation).' % BASS_GAIN,
          'Base timbres: G6 = ' + ', '.join(f'{k} {v}' for k, v in G6.items()) + ';  clean start (pattern C) = ' + ', '.join(f'{k} {v}' for k, v in CLEAN.items()) + '.',
          'Accents (added to the base at the note onset, then exp(-t/tau); tau short 0.15 s / long 0.60 s): ' + '; '.join(f'{k}: ' + ', '.join(f'{p} +{v}' for p, v in d.items()) for k, d in ACC.items()) + '. G3strong is only used in pattern C.',
          'Drums (identical in all main files): kick steps 0 and 10 of every bar (step 10 at 80%), rimshot step 8, hi-hat on even steps (steps 2,6,10,14 full level, 0,4,8,12 at 0.6). _hat-4dB mixes lower the hi-hat by 4 dB, nothing else.', '']
    for nm, pat in PATTERNS.items():
        L_.append(f'== Pattern {nm}: {pat["descr"]}')
        L_.append('bar step  pitch  Hz     length(steps/ms)  start(s)  accent')
        for bar, st, semi, ln, ac in pat['notes']:
            acc = ac or (pat['accent_note'] or {}).get((bar, st))
            nmx = NAMES.get(semi, f'+{semi:.1f}')
            L_.append(f'{bar:>3} {st:>4}  {nmx:<5} {f0_of(semi):6.2f}  {ln:>2} / {ln * STEP * 1000:5.0f}        {((bar - 1) * 16 + st) * STEP:7.3f}   {acc or ""}')
        L_.append('')
    open(f'{out}/PATTERNS.txt', 'w').write('\n'.join(L_))
    return L_


def main():
    e2, out, demo = sys.argv[1:4]
    L.load_m5(e2); A, _ = L.A_ref()
    wav = f'{out}/wav'; os.makedirs(wav, exist_ok=True)
    sh = shots(demo)
    document(wav)
    idx = []
    for nm, pat in PATTERNS.items():
        for tn, tau in TAUS.items():
            P, env = build(pat, tau)
            y = L.render(P, A, lock='corr', comp=True, focus='vps_full', os_=8, nquad=512)['y'] * env * BASS_GAIN
            n = len(y)
            sf.write(f'{wav}/E9b_{nm}_{tn}_bass.wav', np.tanh(0.9 * y).astype(np.float32), SR, subtype='FLOAT')
            for lab, hdb in (('mix', 0.0), ('mix_hat-4dB', -4.0)):
                dr = drums(sh, n, hdb)
                mix = np.tanh(0.9 * (y + dr))
                sf.write(f'{wav}/E9b_{nm}_{tn}_{lab}.wav', mix.astype(np.float32), SR, subtype='FLOAT')
            dr = drums(sh, n, 0.0)
            pre = 20 * np.log10(np.abs(y + dr).max()); post = 20 * np.log10(np.abs(np.tanh(0.9 * (y + dr))).max())
            snd = env > 0.05
            idx.append(f'{nm}_{tn}: bass peak {20 * np.log10(np.abs(y).max()):+.1f} dBFS, rms while sounding {20 * np.log10(np.sqrt(np.mean(y[snd] ** 2))):+.1f}, whole-file rms {20 * np.log10(np.sqrt(np.mean(y ** 2))):+.1f}; mix peak {pre:+.1f} before / {post:+.1f} after master, sounding {snd.mean() * 100:.0f}% of the time')
            print(idx[-1])
    sf.write(f'{wav}/E9b_drums_stem.wav', np.tanh(0.9 * drums(sh, n, 0.0)).astype(np.float32), SR, subtype='FLOAT')
    sf.write(f'{wav}/E9b_drums_stem_hat-4dB.wav', np.tanh(0.9 * drums(sh, n, -4.0)).astype(np.float32), SR, subtype='FLOAT')
    open(f'{wav}/INDEX.txt', 'w').write('\n'.join(idx))


if __name__ == '__main__':
    main()
