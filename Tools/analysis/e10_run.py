#!/usr/bin/env python3
"""E10 (BASS_ARCHITECTURE_ASSESSMENT section 8): tempo-locked amplitude. Is the AM line in the references articulation (note gaps, per-step levels) or continuous AM?
  e10_run.py STEMS_DIR OUTDIR
Method [tested here, mine]: bass envelope (20 ms RMS, 5 ms hop, dB) -> grid from the drum onsets (tempo refined on a +-3% grid by comb energy at the 16th rate) ->
notes segmented by a hysteresis gate on the envelope -> two RawDub-style renderings of the SAME line, run through the same envelope pipeline:
  M1  one level per note (the gate and the gaps only: pure articulation, RawDub 'step on/off + length')
  M2  one level per 16th inside each note (RawDub per-step levels)
  both with the note envelope used in the demos (3 ms attack, 80 ms release), carrier = sine at the note's median pitch is NOT needed: only envelopes are compared.
Then the residual (measured - model, dB, where either is sounding) is analysed: rms, line strength at beat / 8th / 16th rate of the log-envelope, and its fold over one beat.
Sources: Babylon and Nomadix bass stems (clean). Solomon And Sheba is a full mix (bass band 30-110 Hz, kick not removed: reported with that caveat).
The TNT Roots 'Salvation' WAV is not on this machine (the assessment says it was supplied in an earlier session), so it is NOT measured here.
"""
import os, sys
import numpy as np
import soundfile as sf
import librosa
from scipy.signal import butter, sosfiltfilt

SR = 44100
HOP = int(0.005 * SR)
WIN = int(0.02 * SR)


def load(path, a, b):
    x, sr = sf.read(path, start=int(a * 44100), stop=int(b * 44100))
    x = x.mean(1) if x.ndim > 1 else x
    if sr != 44100:
        x = librosa.resample(x, orig_sr=sr, target_sr=44100)
    return x


def env_db(x, lo, hi):
    y = sosfiltfilt(butter(4, [lo / (SR / 2), hi / (SR / 2)], 'band', output='sos'), x)
    fr = np.lib.stride_tricks.sliding_window_view(y, WIN)[::HOP]
    return 10 * np.log10(np.mean(fr ** 2, axis=1) + 1e-14)


def grid(drums, mult=1.0):
    o = librosa.onset.onset_strength(y=drums, sr=SR, hop_length=HOP)
    t = np.arange(len(o)) * HOP / SR
    oc = o - o.mean(); ac = np.correlate(oc, oc, 'full')[len(oc) - 1:]
    lags = np.arange(len(ac)) * HOP / SR
    cand = [(ac[k], 60 / lags[k]) for k in range(1, len(ac)) if 60 <= 60 / lags[k] <= 180]
    bpm0 = max(cand)[1] * mult
    best = None
    for bpm in np.arange(bpm0 * 0.97, bpm0 * 1.03, 0.02):
        T = 60 / bpm / 4
        for off in np.arange(0, 4 * T, 0.004):
            k = np.arange(off, t[-1], T)
            sc = np.interp(k, t, o).sum() / len(k)
            if best is None or sc > best[0]:
                best = (sc, bpm, off)
    return best[1], best[2], bpm0


def segment(e, hi_db=-30, hyst=3.0):
    lvl = np.percentile(e, 95)
    thr = lvl - 12
    on = np.zeros(len(e), bool); st = False
    for i, v in enumerate(e):
        if not st and v > thr:
            st = True
        elif st and v < thr - hyst:
            st = False
        on[i] = st
    notes = []
    i = 0
    while i < len(e):
        if on[i]:
            j = i
            while j < len(e) and on[j]:
                j += 1
            if (j - i) * 0.005 > 0.06:
                notes.append((i, j))
            i = j
        else:
            i += 1
    return notes, thr


def model_env(e, notes, T16, off, per_step):
    """envelope in dB of the modelled line, measured through the same RMS pipeline: build amplitude signal then env."""
    n = len(e) * HOP + WIN
    a = np.zeros(n)
    ste = T16 * SR
    for (i, j) in notes:
        s, f = i * HOP, j * HOP + WIN // 2
        lev = np.median(e[i + 6:max(i + 7, j - 6)])
        seg = np.full(f - s, 10 ** (lev / 20))
        if per_step:
            k0 = int(np.ceil((s - off * SR) / ste)); k1 = int((f - off * SR) // ste)
            edges = [s] + [int(off * SR + k * ste) for k in range(k0, k1 + 1) if s < off * SR + k * ste < f] + [f]
            for u, v in zip(edges[:-1], edges[1:]):
                ia, ib = max(0, (u - WIN // 2) // HOP), min(len(e), (v - WIN // 2) // HOP)
                if ib - ia >= 2:
                    core = e[ia:ib][int(0.2 * (ib - ia)):max(int(0.2 * (ib - ia)) + 1, int(0.8 * (ib - ia)))]
                    seg[u - s:v - s] = 10 ** (np.median(core) / 20)
        na, nr = int(0.003 * SR), int(0.08 * SR)
        nr = min(nr, len(seg) // 2)
        seg[:na] *= 0.5 - 0.5 * np.cos(np.pi * np.arange(na) / na)
        seg[-nr:] *= 0.5 + 0.5 * np.cos(np.pi * np.arange(nr) / nr)
        a[s:f] = seg
    # model amplitude -> power envelope through the same 20 ms RMS (carrier power 1/2 cancels in the level offset)
    fr = np.lib.stride_tricks.sliding_window_view(a ** 2, WIN)[::HOP]
    return 10 * np.log10(np.mean(fr, axis=1)[:len(e)] + 1e-14)


def line(x, f, hop_s=0.005):
    t = np.arange(len(x)) * hop_s
    w = np.hanning(len(x))
    z = np.sum((x - np.average(x, weights=w)) * w * np.exp(-2j * np.pi * f * t)) * 2 / w.sum()
    return abs(z)


def analyse(name, e, bpm, off):
    T16 = 60 / bpm / 4
    notes, thr = segment(e)
    floor = np.percentile(e, 95) - 40
    ec = np.maximum(e, floor)
    m1 = np.maximum(model_env(e, notes, T16, off, False), floor)
    m2 = np.maximum(model_env(e, notes, T16, off, True), floor)
    snd = (e > thr) | (m1 > thr)
    f_beat, f_8, f_16 = bpm / 60, bpm / 30, bpm / 15
    sd = lambda x: np.sqrt(np.mean(x[snd] ** 2))
    r1, r2 = ec - m1, ec - m2
    print(f'--- {name}: {bpm:.2f} BPM (16th {T16 * 1000:.0f} ms), {len(notes)} notes in {len(e) * 0.005:.0f} s, sounding {snd.mean() * 100:.0f}% of frames, held-note length median {np.median([(j - i) * 5 for i, j in notes]):.0f} ms')
    print(f'    AM line of the log-envelope (dB units of level change, amplitude of the sinusoidal component) at beat {f_beat:.2f} / 8th {f_8:.2f} / 16th {f_16:.2f} Hz')
    for lab, x in (('measured', ec), ('M1 gaps+note levels', m1), ('M2 +per-16th levels', m2), ('residual after M1', r1), ('residual after M2', r2)):
        print(f'      {lab:22} ' + ' / '.join(f'{line(x, f):5.2f}' for f in (f_beat, f_8, f_16)))
    print(f'    rms residual in sounding frames: after M1 {sd(r1):.2f} dB, after M2 {sd(r2):.2f} dB;  (rms of the measured level deviation inside notes: {sd(ec - np.median(ec[snd])):.2f})')
    # fold of the residual over one beat (bar phase from the grid)
    ph = ((np.arange(len(e)) * 0.005 - off) / (4 * T16)) % 1.0
    for lab, r in (('M1', r1), ('M2', r2)):
        fb = [np.mean(r[snd & (ph >= k / 16) & (ph < (k + 1) / 16)]) if np.any(snd & (ph >= k / 16) & (ph < (k + 1) / 16)) else np.nan for k in range(16)]
        print(f'    residual {lab} folded over one beat (16 bins of {T16 / 4 * 1000:.0f} ms, dB): ' + ' '.join(f'{v:+.1f}' for v in fb) + f'   p-p {np.nanmax(fb) - np.nanmin(fb):.1f}')
    return notes


def main():
    stems, out = sys.argv[1:3]
    os.makedirs(out, exist_ok=True)
    for name, d, a, b, lo, hi in (('Babylon bass stem', f'{stems}/babylon', 60, 100, 25, 250), ('Nomadix bass stem', f'{stems}/nomadix', 60, 100, 25, 250)):
        bass = load(f'{d}/bass.wav', a, b); dr = load(f'{d}/drums.wav', a, b)
        for mult in (1.0, 2.0):
            bpm, off, bpm0 = grid(dr, mult)
            if bpm < 200:
                analyse(name + f' (tempo hypothesis x{mult:g})', env_db(bass, lo, hi), bpm, off)
    mp = os.path.expanduser('~/Downloads/Solomon And Sheba - Alpha & Omega – Overstanding A5.mp3')
    x = load(mp, 60, 100)
    hi = sosfiltfilt(butter(4, 2500 / (SR / 2), 'high', output='sos'), x)
    for mult in (1.0, 2.0):
        bpm, off, bpm0 = grid(hi, mult)
        analyse(f'Solomon And Sheba full mix, band 30-110 Hz (kick present) (tempo hypothesis x{mult:g})', env_db(x, 30, 110), bpm, off)


if __name__ == '__main__':
    main()
