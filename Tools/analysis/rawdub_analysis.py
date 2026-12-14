#!/usr/bin/env python3
"""RawDub sound analysis - measure reference tracks and RawDubRender output
with the same yardsticks, so sound changes can be checked against the
references in REFERENCE_MEASUREMENTS.txt (see SOUND_PLAN.txt, Phase 0).

Subcommands (times in seconds; --start/--dur pick a section of the track):
  overview  FILE                         duration, tempo candidates, key guess, band balance, structure
  kick      FILE [--export WAV] [--save-hit NPY] [--bpm]
                                         coherent average of every kick hit, then pitch/envelope/band/harmonic profile
  bass      FILE --start --dur [--bpm]   note-per-16th transcription, harmonics, amplitude modulation
  snare     FILE [--start --dur] [--bpm] [--export WAV]
                                         the snare alone: average of the snare beats MINUS the other beats
                                         (kick + bass cancel), then resonances, tonality, decay per band
  skank     FILE --start --dur           spectral peaks / chord, brightness of the mid band
  delay     FILE --start --dur [--bpm]   echo times from envelope autocorrelation
  percs     FILE --start --dur [--bpm]   percussion hits clustered by timbre, with grid position
  lead      FILE --start --dur           lead pitch range, notes, vibrato, harmonics, note envelope
  tone      FILE                         harmonic profile of a clean, pitched render (e.g. RawDubRender bass)

Reference tracks are full mixes, so every measurement is an estimate:
the kick is averaged over hundreds of aligned hits so the rest of the
mix mostly cancels; pitched parts are separated with HPSS + band filters.
Numbers past ~90 ms on averaged kicks still contain some bass residue.
"""
import argparse
import numpy as np
import scipy.signal as sg
import librosa

SR = 44100
NOTE_NAMES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B']


def lp(x, hi, order=4):
    return sg.sosfiltfilt(sg.butter(order, hi, 'lp', fs=SR, output='sos'), x)


def hp(x, lo, order=4):
    return sg.sosfiltfilt(sg.butter(order, lo, 'hp', fs=SR, output='sos'), x)


def bp(x, lo, hi, order=4):
    return sg.sosfiltfilt(sg.butter(order, [lo, hi], 'bp', fs=SR, output='sos'), x)


def db(x):
    return 20 * np.log10(np.maximum(x, 1e-12))


def note(hz):
    return librosa.hz_to_note(hz).replace('♯', '#')


def load(path, start=0.0, dur=None):
    y, _ = librosa.load(path, sr=SR, mono=True, offset=start, duration=dur)
    return y / max(np.abs(y).max(), 1e-9)


def band_shares(x, bands):
    if len(x) > 1 << 16:
        # whole tracks: averaged spectrum (a single FFT of n points would silently truncate the input)
        f, X = sg.welch(x, fs=SR, nperseg=1 << 14)
    else:
        X = np.abs(np.fft.rfft(x * np.hanning(len(x)), 1 << 16)) ** 2
        f = np.fft.rfftfreq(1 << 16, 1 / SR)
    tot = X[f > 20].sum()
    return ", ".join(f"{lo}-{hi}Hz {100 * X[(f >= lo) & (f < hi)].sum() / tot:.1f}%" for lo, hi in bands)


def beat_grid(y, bpm_hint, hop=128):
    _, beats = librosa.beat.beat_track(y=y, sr=SR, hop_length=hop, start_bpm=bpm_hint, tightness=400)
    bt = librosa.frames_to_time(beats, sr=SR, hop_length=hop)
    steps = np.concatenate([bt[k] + np.arange(4) * (bt[k + 1] - bt[k]) / 4 for k in range(len(bt) - 1)])
    return bt, steps


def harmonic_profile(spec, freqs, f0_track, voiced, count=8):
    rows = []
    for j in np.where(voiced)[0]:
        if j >= spec.shape[1]:
            continue
        a = np.array([spec[np.argmin(abs(freqs - k * f0_track[j])), j] for k in range(1, count + 1)])
        if a[0] > 0:
            rows.append(db(a / a[0]))
    return np.median(rows, axis=0).astype(float) if rows else None


# ---------------------------------------------------------------- overview
def cmd_overview(a):
    y = load(a.file)
    print(f"duration {len(y) / SR / 60:.1f} min | RMS {db(np.sqrt(np.mean(y ** 2))):.1f} dBFS | "
          f"energy <150Hz {100 * np.mean(lp(y, 150) ** 2) / np.mean(y ** 2):.0f}%")
    mid = y[int(len(y) * 0.25):int(len(y) * 0.6)]
    tg = librosa.feature.tempogram(y=mid, sr=SR)
    bpms = librosa.tempo_frequencies(tg.shape[0], sr=SR)
    m = tg.mean(1) * ((bpms > 55) & (bpms < 200))
    print("tempo candidates (BPM):", [round(float(bpms[i]), 1) for i in np.argsort(-m)[:5]],
          "- check against `kick --bpm` / the kick periodicity, triplet feels fool the tracker")
    chroma = librosa.feature.chroma_cqt(y=librosa.resample(y, orig_sr=SR, target_sr=22050), sr=22050).mean(1)
    major = np.array([6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88])
    minor = np.array([6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17])
    keys = sorted(((np.corrcoef(chroma, np.roll(p, i))[0, 1], NOTE_NAMES[i] + m) for i in range(12)
                   for p, m in [(major, ' maj'), (minor, ' min')]), reverse=True)[:3]
    print("key guess (unreliable for modal dub):", [(k, round(float(c), 2)) for c, k in keys])
    print("band balance:", band_shares(y, [(20, 60), (60, 150), (150, 500), (500, 2000), (2000, 6000), (6000, 16000)]))
    print("structure, 15 s blocks (dB):   bass   mid    hi")
    for s in range(0, int(len(y) / SR) - 5, 15):
        b = y[s * SR:(s + 15) * SR]
        X = np.abs(np.fft.rfft(b)) ** 2
        f = np.fft.rfftfreq(len(b), 1 / SR)
        e = lambda mk: 10 * np.log10(X[mk].sum() + 1e-9)
        print(f"  {s // 60}:{s % 60:02d}                     {e((f > 30) & (f < 200)):6.1f} {e((f > 300) & (f < 3000)):6.1f} {e(f > 5000):6.1f}")


# ---------------------------------------------------------------- kick
def extract_kick(y, pre, length):
    """Coherent average of all strong low-band hits, aligned to the sample by
    cross-correlation - uncorrelated material (bass notes, other parts) averages out."""
    P = librosa.effects.percussive(y, margin=2.0)
    env = librosa.onset.onset_strength(y=bp(P, 40, 150), sr=SR, hop_length=128)
    pk = librosa.util.peak_pick(env, pre_max=40, post_max=40, pre_avg=40, post_avg=40,
                                delta=np.percentile(env, 90) * 0.3, wait=60)
    pk = pk[env[pk] > np.percentile(env[pk], 30)]
    onsets = librosa.frames_to_samples(pk, hop_length=128)
    ref = np.mean([y[o - pre:o + length] for o in onsets if o - pre > 0 and o + length < len(y)], axis=0)
    margin = 400
    for _ in range(3):
        r = lp(ref, 300)[:pre + int(0.06 * SR)]
        hits = []
        for o in onsets:
            if o - pre - margin < 0 or o + length + margin > len(y):
                continue
            seg = lp(y[o - pre - margin:o + pre + int(0.06 * SR) + margin], 300)
            shift = np.argmax(np.correlate(seg, r, 'valid')) - margin
            hits.append(y[o - pre + shift:o + length + shift])
        ref = np.mean(hits, axis=0)
    return ref, len(hits), onsets


KICK_BANDS = [(20, 45), (45, 70), (70, 110), (110, 200), (200, 1000), (1000, 5000), (5000, 16000)]
KICK_PITCH_TIMES = (3, 15, 25, 40, 60, 90, 130)


def kick_features(k, pre):
    """Every kick number as a dict - printed by `kick`, compared by fit_kick.py.
    k is one hit with `pre` samples of lead-in before the onset."""
    feats = {}
    kl = lp(k, 250)
    e = sg.savgol_filter(np.abs(sg.hilbert(kl)), 221, 2)
    p = np.argmax(e)
    edb = db(e / e[p])
    feats['sub_peak_ms'] = (p - pre) / SR * 1000
    for level in (6, 12, 20, 30):
        i = np.where(edb[p:] < -level)[0]
        feats[f'fall{level}_ms'] = i[0] / SR * 1000 if len(i) else float('nan')
    zc = np.where((kl[:-1] < 0) & (kl[1:] >= 0))[0]
    zc = zc[zc > pre]
    if len(zc) > 2:
        t = (zc[1:] - pre) / SR * 1000
        f = SR / np.diff(zc)
        for ms in KICK_PITCH_TIMES:
            feats[f'pitch{ms}_hz'] = f[np.argmin(abs(t - ms))]
    body = k[pre:pre + int(0.4 * SR)]
    X = np.abs(np.fft.rfft(body * np.hanning(len(body)), 1 << 16)) ** 2
    fr = np.fft.rfftfreq(1 << 16, 1 / SR)
    tot = X[fr > 20].sum()
    for lo, hi in KICK_BANDS:
        feats[f'band{lo}_{hi}_pct'] = 100 * X[(fr >= lo) & (fr < hi)].sum() / tot
    rms = lambda x: np.sqrt(np.mean(x ** 2) + 1e-20)
    sub = rms(lp(k, 120)[pre:pre + int(0.1 * SR)])
    feats['knock_db'] = db(rms(bp(k, 200, 600)[pre:pre + int(0.06 * SR)]) / sub)
    feats['click_db'] = db(rms(bp(k, 1000, 8000)[pre - int(0.002 * SR):pre + int(0.015 * SR)]) / sub)
    feats['crest_db'] = db(np.abs(k).max() / rms(k[pre:pre + int(0.2 * SR)]))
    seg = k[pre + int(0.04 * SR):pre + int(0.12 * SR)]
    X = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), 1 << 16))
    lo = np.argmax(fr > 30)
    f0 = fr[lo + np.argmax(X[(fr > 30) & (fr < 120)])]
    h = [X[np.argmin(abs(fr - n * f0)) - 3:np.argmin(abs(fr - n * f0)) + 4].max() for n in range(1, 6)]
    feats['body_f0_hz'] = f0
    for n in range(2, 6):
        feats[f'h{n}_db'] = db(h[n - 1] / h[0])
    return feats


def describe_kick(k, pre):
    f = kick_features(k, pre)
    print(f"sub peak {f['sub_peak_ms']:.1f} ms after onset | falls -6/-12/-20/-30 dB at "
          f"{f['fall6_ms']:.0f} / {f['fall12_ms']:.0f} / {f['fall20_ms']:.0f} / {f['fall30_ms']:.0f} ms")
    if 'pitch3_hz' in f:
        print("pitch, period-averaged (Hz):", "  ".join(f"{ms}ms:{f[f'pitch{ms}_hz']:.0f}" for ms in KICK_PITCH_TIMES))
    print("bands:", ", ".join(f"{lo}-{hi}Hz {f[f'band{lo}_{hi}_pct']:.1f}%" for lo, hi in KICK_BANDS))
    print(f"knock 200-600Hz vs sub: {f['knock_db']:.1f} dB | click 1-8kHz (first 15 ms) vs sub: {f['click_db']:.1f} dB | "
          f"crest {f['crest_db']:.1f} dB")
    print(f"body 40-120 ms: f0 {f['body_f0_hz']:.0f} Hz, H2..H5 {[round(float(f[f'h{n}_db']), 1) for n in range(2, 6)]} dB")


def cmd_kick(a):
    y = load(a.file, a.start, a.dur)
    pre, length = int(0.03 * SR), int(0.6 * SR)
    k, n, onsets = extract_kick(y, pre, length)
    print(f"{n} hits averaged")
    describe_kick(k, pre)
    # most common spacing, not the median: stray detections between kicks drag the median down
    gaps = np.diff(onsets) / SR * 1000
    gaps = gaps[(gaps > 250) & (gaps < 1000)]
    hist, edges = np.histogram(gaps, bins=np.arange(250, 1000, 5))
    period = (edges[np.argmax(hist)] + 2.5) / 1000
    print(f"most common kick spacing {period * 1000:.0f} ms ({60 / period:.1f} BPM if one kick per beat)")
    if a.save_hit:
        np.save(a.save_hit, k)
        print("saved averaged hit (30 ms lead-in) to", a.save_hit, "- input for fit_kick.py")
    if a.export:
        import soundfile as sf
        bpm = a.bpm or 60 / period
        beat = int(60 / bpm * SR)
        one = k[pre:][:beat] * np.hanning(2 * beat)[beat:][:len(k[pre:][:beat])] ** 0.3
        one /= np.abs(one).max() / 0.9
        out = np.zeros(beat * 8)
        for i in range(8):
            out[i * beat:i * beat + len(one)] += one
        sf.write(a.export, out, SR)
        print("exported 8-hit loop to", a.export)


# ---------------------------------------------------------------- bass
def cmd_bass(a):
    y = load(a.file, a.start, a.dur)
    H = librosa.effects.harmonic(y, margin=2.0)
    hop = 128
    bt, steps = beat_grid(y, a.bpm)
    print(f"beat period {np.median(np.diff(bt)) * 1000:.0f} ms ({60 / np.median(np.diff(bt)):.1f} BPM)")
    yb = lp(H, 350, 6)
    f0, vf, _ = librosa.pyin(yb, fmin=30, fmax=250, sr=SR, frame_length=8192, hop_length=hop)
    tf = librosa.frames_to_time(np.arange(len(f0)), sr=SR, hop_length=hop)
    rb = librosa.feature.rms(y=yb, frame_length=1024, hop_length=hop)[0]
    ref = np.percentile(db(rb), 95)
    print(f"f0 median {np.nanmedian(f0[vf]):.1f} Hz, p5-p95 {np.nanpercentile(f0[vf], 5):.1f}-{np.nanpercentile(f0[vf], 95):.1f} Hz")
    print("notes per 16th ('.' = silent / below -15 dB), level dB under each bar:")
    for bar in range(len(steps) // 16):
        names, levels = [], []
        for s in range(16):
            i = bar * 16 + s
            if i + 1 >= len(steps):
                break
            m = (tf >= steps[i]) & (tf < steps[i + 1])
            fv = f0[m][vf[m]]
            lvl = db(rb[m].mean()) - ref
            names.append(note(np.median(fv)) if len(fv) > 3 and lvl > -15 else '.')
            levels.append(round(lvl))
        print(f"  {a.start + steps[bar * 16]:6.1f}s " + " ".join(f"{n:4s}" for n in names))
        print("          " + " ".join(f"{v:4d}" for v in levels))
    spec = np.abs(librosa.stft(H, n_fft=8192, hop_length=hop * 4))
    fr = librosa.fft_frequencies(sr=SR, n_fft=8192)
    hprof = harmonic_profile(spec, fr, f0[::4], vf[::4])
    if hprof is not None:
        print("harmonics H2..H8 (dB vs fundamental):", np.round(hprof[1:], 1).tolist())
    env = sg.decimate(sg.decimate(np.abs(sg.hilbert(bp(H, 35, 300))), 10), 10)
    fs2 = SR / 100
    fq, pw = sg.welch(env - env.mean(), fs=fs2, nperseg=4096)
    m = (fq > 0.3) & (fq < 12)
    pk, _ = sg.find_peaks(pw[m])
    top = sorted(pk, key=lambda i: -pw[m][i])[:6]
    beat_hz = 1 / np.median(np.diff(bt))
    print("amplitude modulation peaks (Hz):", [round(float(fq[m][i]), 2) for i in top],
          f"| beat {beat_hz:.2f} Hz, 16th {4 * beat_hz:.2f} Hz")


# ---------------------------------------------------------------- snare
def snare_features(snare, pre):
    """Measures of one isolated snare hit (pre samples of lead-in) - printed by `snare`."""
    feats = {}
    seg = snare[pre:pre + int(0.25 * SR)]
    X = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), 1 << 16)) ** 2
    f = np.fft.rfftfreq(1 << 16, 1 / SR)
    tot = X[f > 20].sum()
    for lo, hi in SNARE_BANDS:
        feats[f'band{lo}_{hi}_pct'] = 100 * X[(f >= lo) & (f < hi)].sum() / tot
    pk, _ = sg.find_peaks(10 * np.log10(X + 1e-20), prominence=10, distance=20)
    pk = pk[(f[pk] > 150) & (f[pk] < 8000)]
    top = sorted(np.argsort(-X[pk])[:6], key=lambda i: f[pk][i])
    feats['resonances'] = [(int(f[pk][i]), round(float(10 * np.log10(X[pk][i] / X[pk].max())), 1)) for i in top]
    m = (f > 200) & (f < 10000)
    feats['flatness'] = float(np.exp(np.mean(np.log(X[m] + 1e-20))) / np.mean(X[m]))
    for lo, hi, name in SNARE_DECAY_BANDS:
        e = sg.savgol_filter(np.abs(sg.hilbert(bp(snare, lo, hi))), 221, 2)
        p = np.argmax(e[:pre + int(0.05 * SR)])
        d = db(e[p:] / e[p])
        for level in (20, 40):
            below = np.where(d < -level)[0]
            feats[f'{name}_fall{level}_ms'] = below[0] / SR * 1000 if len(below) else float('nan')
        feats[f'{name}_level_db'] = float(db(e[p] / np.abs(snare).max()))
    return feats


SNARE_BANDS = [(20, 100), (100, 250), (250, 600), (600, 1500), (1500, 4000), (4000, 10000), (10000, 20000)]
SNARE_DECAY_BANDS = [(100, 600, 'body'), (600, 1500, 'ring'), (1500, 6000, 'crack'), (6000, 16000, 'air')]


def cmd_snare(a):
    y = load(a.file, a.start, a.dur)
    P = librosa.effects.percussive(y, margin=2.0)
    _, beats = librosa.beat.beat_track(y=P, sr=SR, hop_length=128, start_bpm=a.bpm, tightness=600)
    bt = librosa.frames_to_samples(beats, hop_length=128)
    hi = bp(P, 1000, 5000)
    energy = np.array([np.sqrt(np.mean(hi[b:b + int(0.05 * SR)] ** 2)) for b in bt[:-1]])
    parity = 0 if energy[0::2].mean() > energy[1::2].mean() else 1
    print(f"{len(bt)} beats; snare every other beat (parity {parity}, "
          f"{db(energy[parity::2].mean() / energy[1 - parity::2].mean()):.1f} dB more 1-5 kHz than the others)")
    pre, length = int(0.02 * SR), int(0.5 * SR)

    def average(idx):
        return np.mean([y[b - pre:b + length] for b in idx if b - pre > 0 and b + length < len(y)], axis=0)

    snare_beats = [b for i, b in enumerate(bt[:-1]) if i % 2 == parity]
    other_beats = [b for i, b in enumerate(bt[:-1]) if i % 2 != parity]
    ref = average(snare_beats)
    aligned = []
    for b in snare_beats:  # align on the 1-8 kHz crack
        if b - pre - 300 < 0 or b + length + 300 > len(y):
            continue
        seg = bp(y[b - pre - 300:b + pre + int(0.04 * SR) + 300], 1000, 8000)
        r = bp(ref, 1000, 8000)[:2 * pre + int(0.04 * SR)]
        aligned.append(b + np.argmax(np.correlate(seg, r, 'valid')) - 300)
    others = average(other_beats)
    snare = average(aligned) - others
    print(f"snare peak vs the other beats' peak: {db(np.abs(snare).max() / np.abs(others).max()):.1f} dB")
    describe_snare(snare, pre)
    if a.save_hit:
        np.save(a.save_hit, snare)
        print("saved the isolated snare (20 ms lead-in) to", a.save_hit, "- input for fit_snare.py")
    if a.export:
        import soundfile as sf
        sf.write(a.export, snare / np.abs(snare).max() * 0.9, SR)
        print("exported the isolated snare to", a.export)


def describe_snare(snare, pre):
    f = snare_features(snare, pre)
    print("bands:", ", ".join(f"{lo}-{hi}Hz {f[f'band{lo}_{hi}_pct']:.1f}%" for lo, hi in SNARE_BANDS),
          "(20-100 Hz on a mix is mostly bass residue)")
    print("resonances (Hz, dB):", f['resonances'], f"| flatness {f['flatness']:.3f} (0 tonal, 1 noise)")
    for _, _, name in SNARE_DECAY_BANDS:
        print(f"  {name:6s}: level {f[f'{name}_level_db']:4.0f} dB, -20/-40 dB after {f[f'{name}_fall20_ms']:4.0f} / {f[f'{name}_fall40_ms']:4.0f} ms")


# ---------------------------------------------------------------- skank
def cmd_skank(a):
    y = load(a.file, a.start, a.dur)
    H = librosa.effects.harmonic(y, margin=2.0)
    ym = bp(H, 350, 5000)
    onsets = librosa.onset.onset_detect(y=ym, sr=SR, hop_length=256, units='time', delta=0.15)
    spec = np.abs(librosa.stft(H, n_fft=8192, hop_length=512))
    fr = librosa.fft_frequencies(sr=SR, n_fft=8192)
    idx = [int(t * SR / 512) + 3 for t in onsets if int(t * SR / 512) + 3 < spec.shape[1]]
    S = spec[:, idx]
    mean = S.mean(1)
    band = (fr > 180) & (fr < 2500)
    pk, _ = sg.find_peaks(db(mean[band]), prominence=6)
    pf, pa = fr[band][pk], db(mean[band][pk])
    top = sorted(np.argsort(-pa)[:10], key=lambda i: pf[i])
    print(f"{len(idx)} mid-band hits")
    print("spectral peaks at hits (Hz, note, dB):", [(int(round(pf[i])), note(pf[i]), round(float(pa[i] - pa.max()), 1)) for i in top])
    cen = (fr[:, None] * S).sum(0) / S.sum(0)
    e = lambda lo, hi: (S[(fr >= lo) & (fr < hi)] ** 2).sum()
    parts = np.array([e(350, 1000), e(1000, 3000), e(3000, 8000)])
    print(f"centroid {np.median(cen):.0f} Hz | 350-1k {100 * parts[0] / parts.sum():.0f}%, "
          f"1-3k {100 * parts[1] / parts.sum():.0f}%, 3-8k {100 * parts[2] / parts.sum():.0f}%")


# ---------------------------------------------------------------- delay
def cmd_delay(a):
    y = load(a.file, a.start, a.dur)
    H = librosa.effects.harmonic(y, margin=2.0)
    sixteenth = 60 / a.bpm / 4
    for lo, hi, name in [(350, 4000, 'mid'), (1500, 6000, 'high')]:
        env = librosa.feature.rms(y=bp(H, lo, hi), frame_length=512, hop_length=44)[0]
        env = env - sg.medfilt(env, 401)
        ac = np.correlate(env, env, 'full')[len(env) - 1:][:1300]
        ac /= ac[0]
        pk, _ = sg.find_peaks(ac[120:], distance=40)
        pk += 120
        top = sorted(sorted(pk, key=lambda p: -ac[p])[:6])
        ms = lambda p: p * 44 / SR * 1000
        print(f"{name:4s} echo candidates (ms, in 16ths, corr):",
              [(int(ms(p)), round(float(ms(p) / 1000 / sixteenth), 2), round(float(ac[p]), 2)) for p in top])


# ---------------------------------------------------------------- percs
def cmd_percs(a):
    from scipy.cluster.vq import kmeans2, whiten
    y = load(a.file, a.start, a.dur)
    P = librosa.effects.percussive(y, margin=3.0)
    bt, _ = beat_grid(P, a.bpm)
    print(f"beat period {np.median(np.diff(bt)) * 1000:.0f} ms")
    Ph = hp(P, 150)
    win = int(0.12 * SR)
    feats, keep = [], []
    for o in librosa.onset.onset_detect(y=Ph, sr=SR, hop_length=128, units='samples', delta=0.08):
        w = Ph[o:o + win]
        if len(w) < win:
            continue
        X = np.abs(np.fft.rfft(w * np.hanning(win))) ** 2
        f = np.fft.rfftfreq(win, 1 / SR)
        cen = (f * X).sum() / X.sum()
        bw = np.sqrt(((f - cen) ** 2 * X).sum() / X.sum())
        m = (f > 200) & (f < 15000)
        flat = np.exp(np.mean(np.log(X[m] + 1e-12))) / np.mean(X[m])
        e = sg.savgol_filter(np.abs(sg.hilbert(w)), 221, 2)
        p = np.argmax(e)
        below = np.where(e[p:] < e[p] * 0.1)[0]
        dec = (below[0] if len(below) else len(e) - p) / SR * 1000
        feats.append([np.log(cen), np.log(bw), flat, np.log(dec + 1), db(e.max())])
        keep.append(o)
    feats, keep = np.array(feats), np.array(keep)
    _, labels = kmeans2(whiten(feats[:, :4]), a.clusters, minit='++', seed=3)
    for c in range(a.clusters):
        m = labels == c
        if m.sum() < 10:
            continue
        pos = []
        for t in keep[m] / SR:
            k = np.searchsorted(bt, t) - 1
            if 0 <= k < len(bt) - 1:
                pos.append((k % 2) * 4 + int(np.round((t - bt[k]) / (bt[k + 1] - bt[k]) * 4)) % 4)
        h = np.bincount(pos, minlength=8)[:8]
        W = np.mean([np.abs(np.fft.rfft(Ph[o:o + win] * np.hanning(win))) ** 2 for o in keep[m][:200]], 0)
        f = np.fft.rfftfreq(win, 1 / SR)
        mk = f > 150
        pk, _ = sg.find_peaks(db(W[mk]) / 2, prominence=6)
        res = sorted(int(f[mk][pk][i]) for i in np.argsort(-W[mk][pk])[:4])
        print(f"cluster {c}: {m.sum():4d} hits | centroid {np.exp(np.median(feats[m, 0])):5.0f} Hz | "
              f"noisiness {np.median(feats[m, 2]):.2f} | length(-20dB) {np.exp(np.median(feats[m, 3])) - 1:4.0f} ms | "
              f"level {np.median(feats[m, 4]):5.1f} dB | resonances {res}")
        print(f"           position over 2 beats [1 e & a 2 e & a]: {np.round(h / max(h.max(), 1), 2).tolist()}")


# ---------------------------------------------------------------- lead
def cmd_lead(a):
    y = load(a.file, a.start, a.dur)
    H = librosa.effects.harmonic(y, margin=3.0)
    yh = bp(H, 180, 8000)
    hop = 256
    f0, vf, vp = librosa.pyin(yh, fmin=150, fmax=1400, sr=SR, frame_length=4096, hop_length=hop)
    ok = vf & (vp > 0.5)
    fv = f0[ok]
    print(f"range p5-p95 {note(np.percentile(fv, 5))}-{note(np.percentile(fv, 95))} "
          "(pyin can be an octave off on bright leads - check the harmonic profile below)")
    names, counts = np.unique([note(v) for v in fv], return_counts=True)
    print("most frequent notes:", dict(sorted(zip(map(str, names), counts.tolist()), key=lambda x: -x[1])[:12]))
    midi = np.round(librosa.hz_to_midi(np.where(ok, f0, np.nan)))
    notes, cur, start = [], None, 0
    for i, m in enumerate(midi):
        m = None if np.isnan(m) else m
        if m != cur:
            if cur is not None and i - start >= 4:
                notes.append((start, i - start, int(cur)))
            cur, start = m, i
    durs = np.array([n[1] for n in notes]) * hop / SR * 1000
    print(f"{len(notes)} notes, median length {np.median(durs):.0f} ms (p25-p75 {np.percentile(durs, 25):.0f}-{np.percentile(durs, 75):.0f})")
    vib = []
    for s, d, _ in notes:
        if d * hop / SR > 0.3:
            c = 1200 * np.log2(f0[s:s + d] / np.nanmedian(f0[s:s + d]))
            c = c[np.isfinite(c)]
            if len(c) > 20:
                c = c - np.polyval(np.polyfit(np.arange(len(c)), c, 1), np.arange(len(c)))
                fq, pw = sg.periodogram(c, fs=SR / hop)
                mk = (fq > 2) & (fq < 10)
                vib.append((fq[mk][np.argmax(pw[mk])], 2 * np.sqrt(2) * np.std(c)))
    if vib:
        v = np.array(vib)
        print(f"vibrato (notes > 300 ms): {np.median(v[:, 0]):.1f} Hz, {np.median(v[:, 1]):.0f} cents peak-to-peak")
    spec = np.abs(librosa.stft(H, n_fft=4096, hop_length=hop))
    fr = librosa.fft_frequencies(sr=SR, n_fft=4096)
    rows = []
    for j in np.where(ok)[0][::2]:
        if j < spec.shape[1]:
            amp = np.array([spec[np.argmin(abs(fr - k * f0[j])), j] for k in range(1, 13)])
            if amp.max() > 0:
                rows.append(db(amp / amp.max()))
    print("harmonics H1..H12 (dB vs strongest):", np.round(np.median(rows, 0)).astype(int).tolist())


# ---------------------------------------------------------------- tone
def cmd_tone(a):
    y = load(a.file)
    f0, vf, _ = librosa.pyin(lp(y, 2000), fmin=30, fmax=1000, sr=SR, frame_length=8192, hop_length=512)
    spec = np.abs(librosa.stft(y, n_fft=8192, hop_length=512))
    fr = librosa.fft_frequencies(sr=SR, n_fft=8192)
    hprof = harmonic_profile(spec, fr, f0, vf, count=10)
    print(f"f0 median {np.nanmedian(f0[vf]):.1f} Hz")
    if hprof is not None:
        print("harmonics H2..H10 (dB vs fundamental):", np.round(hprof[1:], 1).tolist())
    cen = librosa.feature.spectral_centroid(y=y, sr=SR)[0]
    print(f"spectral centroid {np.median(cen[cen > 0]):.0f} Hz")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest='cmd', required=True)

    def add(name, fn, section=False, bpm=None, **extra):
        p = sub.add_parser(name)
        p.add_argument('file')
        p.add_argument('--start', type=float, default=0.0, required=section)
        p.add_argument('--dur', type=float, default=None, required=section)
        if bpm is not None:
            p.add_argument('--bpm', type=float, default=bpm)
        for flag, kw in extra.items():
            p.add_argument('--' + flag, **kw)
        p.set_defaults(fn=fn)

    add('overview', cmd_overview)
    add('kick', cmd_kick, bpm=0.0, export={'default': None}, **{'save-hit': {'default': None}})
    add('bass', cmd_bass, section=True, bpm=149.0)
    add('snare', cmd_snare, bpm=140.0, export={'default': None}, **{'save-hit': {'default': None}})
    add('skank', cmd_skank, section=True)
    add('delay', cmd_delay, section=True, bpm=149.0)
    add('percs', cmd_percs, section=True, bpm=129.0, clusters={'type': int, 'default': 5})
    add('lead', cmd_lead, section=True)
    add('tone', cmd_tone)
    args = ap.parse_args()
    args.fn(args)


if __name__ == '__main__':
    main()
