#!/usr/bin/env python3
"""E7 listening gallery (corr lock, 4x shaper unless stated). Each file: [1] no Sub Lock  [2] Sub Lock corr  (0.5 s apart), RMS-matched; *_raw.wav keeps the
common gain 0.5/A.  Focus is full-range VPS wherever f > 0.  Moderate settings first, then expressive DRAW paths, then extremes.
  e7_listen.py E1DIR E2DIR E7DIR
"""
import os, sys
import numpy as np
import soundfile as sf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import e6_lib as L  # noqa: E402
from e6_listen import pick_phrase, phrase_params, sustained  # noqa: E402

SR = L.SR
index = []


def decay(n, notes_on, tau, amp):
    """per-note decaying envelope aligned to the phrase onsets (accent-like gesture)."""
    return None


def make(name, P, env, A, focus='none', os_=4, pair=('none', 'corr'), raw=True):
    segs = [L.render(P, A, lock=k, comp=True, focus=focus, os_=os_, nquad=512)['y'] * env for k in pair]
    snd = env > 0.05
    rms = [np.sqrt(np.mean(s[snd] ** 2)) for s in segs]
    gap = np.zeros(int(0.5 * SR))
    tgt = 10 ** (-20 / 20) / rms[0]
    x = np.concatenate([np.concatenate([s * (rms[0] / r) * tgt, gap]) for s, r in zip(segs, rms)])
    if np.abs(x).max() > 0.95:
        x *= 0.95 / np.abs(x).max()
    sf.write(f'{OUT}/{name}.wav', x.astype(np.float32), SR, subtype='FLOAT')
    pk = [20 * np.log10(np.abs(s).max() / A) for s in segs]
    line = f'{name}.wav [{" | ".join(pair)}] rms offset {20 * np.log10(rms[1] / rms[0]):+.1f} dB, peak re A {pk[0]:+.1f} / {pk[1]:+.1f} dB'
    if raw:
        xr = np.concatenate([np.concatenate([s * 0.5 / A, gap]) for s in segs])
        sc = min(1.0, 0.89 / np.abs(xr).max())
        sf.write(f'{OUT}/{name}_raw.wav', (xr * sc).astype(np.float32), SR, subtype='FLOAT')
        line += f'; raw at 0.5/A' + (f' scaled {20 * np.log10(sc):+.1f} dB' if sc < 1 else '')
    index.append(line)
    print(line)


def onsets(P_len, notes):
    t0 = notes[0]['start'] - 0.09
    return [int((n['start'] - 0.09 - t0 + 0.15) * SR) for n in notes]


def accent_env(n, notes, tau, amp, only_accents=True):
    e = np.zeros(n)
    on = onsets(n, notes)
    for i, nt in enumerate(notes):
        if only_accents and not nt['accent']:
            continue
        a = on[i]
        m = min(n - a, int(1.0 * SR))
        e[a:a + m] = amp * np.exp(-np.arange(m) / SR / tau)
    return e


def main():
    global OUT
    e1, e2, e7 = sys.argv[1:4]
    OUT = f'{e7}/wav'
    os.makedirs(OUT, exist_ok=True)
    L.load_m5(e2)
    A, _ = L.A_ref()
    notes = pick_phrase(e1)
    P, env = phrase_params(notes)
    n = len(P['f0'])
    ae = lambda tau, amp: accent_env(n, notes, tau, amp)
    t = np.arange(n) / SR
    index.append('Phrase: Babylon notes from E1 (accents also push Grit +0.25, tau 100 ms). Pair = [no lock | corr lock].')

    # --- moderate: round core with occasional accents
    make('G1_round_core', *phrase_params(notes), A)
    for nm, ex, foc in (
        ('G2_accent_metal', dict(R=1.41, I=ae(0.12, 0.35)), 'none'),
        ('G3_accent_metal_fold', dict(R=1.41, I=ae(0.12, 0.45), w=ae(0.15, 0.12)), 'none'),
        ('G4_accent_vps_bite', dict(f=ae(0.15, 0.25)), 'vps_full'),
        ('G5_accent_electric', dict(R=2.76, I=ae(0.1, 0.5), sig=ae(0.08, 0.15), f=ae(0.15, 0.12)), 'vps_full'),
        ('G6_steady_hint', dict(R=1.41, I=0.2, w=0.04, sig=0.05, f=0.06), 'vps_full'),
        ('G7_steady_edge', dict(R=1.41, I=0.5, w=0.1, sig=0.1, f=0.12), 'vps_full'),
    ):
        P, env = phrase_params(notes, extra={k: (v if isinstance(v, np.ndarray) else v) for k, v in ex.items()})
        make(nm, P, env, A, focus=foc)

    # --- expressive DRAW paths (sustained B0 / E1, slow)
    def path(f0, name, secs=8.0, foc='vps_full', **kw):
        P, env = sustained(f0, secs, **kw)
        make(name, P, env, A, focus=foc)
    path(30.87, 'G8_B0_draw_slow_combo', g=0.4, R=1.41, I=lambda n: L.ramp(n, 0, 0.8, 0, 8), w=lambda n: L.ramp(n, 0, 0.15, 0, 8),
         sig=lambda n: L.ramp(n, 0, 0.2, 0, 8), f=lambda n: L.ramp(n, 0, 0.15, 2, 8))
    path(41.20, 'G9_E1_C5_to_C6_fine', g=0.4, R=1.41, I=1.0, w=0.198, sig=lambda n: L.ramp(n, 0, 0.4, 0, 8), foc='none')
    # fast DRAW (hand-drawn wobble) at C2: zipper audibility
    sinw = lambda lo, hi, hz: (lambda n: lo + (hi - lo) * (0.5 + 0.5 * np.sin(2 * np.pi * hz * np.arange(n) / SR)))
    path(65.41, 'G10_C2_fast_fold_5Hz', secs=4.0, g=0.4, w=sinw(0, 0.5, 5.0))
    path(65.41, 'G11_C2_fast_vps_5Hz', secs=4.0, g=0.4, f=sinw(0, 0.6, 5.0))
    path(65.41, 'G12_C2_fast_metal_20Hz', secs=4.0, g=0.4, R=1.41, I=sinw(0, 1.0, 20.0))
    path(65.41, 'G13_C2_random_steps_each_tick', secs=3.0, g=0.4, foc='vps_full', R=2.76,
         w=lambda n: np.repeat(np.random.default_rng(3).uniform(0, 0.6, n // 32 + 2), 32)[:n],
         f=lambda n: np.repeat(np.random.default_rng(4).uniform(0, 1, n // 32 + 2), 32)[:n],
         I=lambda n: np.repeat(np.random.default_rng(5).uniform(0, 2, n // 32 + 2), 32)[:n])

    # --- extremes
    for nm, ex in (('G14_C5_phrase', dict(R=1.41, I=1.0, w=0.198)), ('G15_C6_phrase', dict(R=1.41, I=1.0, w=0.198, sig=0.4)),
                   ('G16_C7_phrase', dict(R=2.76, I=2.0, w=0.466, sig=1.0)),
                   ('G17_destroy_all', dict(g=1.0, R=2.76, I=3.0, w=1.0, sig=1.0, f=1.0))):
        P, env = phrase_params(notes, extra=ex)
        make(nm, P, env, A, focus='vps_full' if 'f' in ex else 'none')
    # alias audibility: same C7 phrase at 1x vs 4x vs 8x (pair semantics: lock corr in all)
    P, env = phrase_params(notes, extra=dict(R=2.76, I=2.0, w=0.466, sig=1.0))
    segs = [L.render(P, A, lock='corr', comp=True, focus='none', os_=o, nquad=512)['y'] * env for o in (1, 4, 8)]
    rms = [np.sqrt(np.mean(s[env > .05] ** 2)) for s in segs]
    gap = np.zeros(int(0.5 * SR))
    x = np.concatenate([np.concatenate([s * (rms[0] / r) * 10 ** (-1) / rms[0], gap]) for s, r in zip(segs, rms)])
    sf.write(f'{OUT}/G18_C7_alias_1x_4x_8x.wav', x.astype(np.float32), SR, subtype='FLOAT')
    index.append('G18_C7_alias_1x_4x_8x.wav [shaper 1x | 4x | 8x], all with corr lock')
    open(f'{OUT}/INDEX.txt', 'w').write('\n'.join(index))


if __name__ == '__main__':
    main()
