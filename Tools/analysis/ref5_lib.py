"""Shared helpers for the five-reference bass study (Truth Dub, Dub Warming,
Higher Heights, Kitachi In Dub, High Rise Vibrations).  Audio stays in
~/Music/RawDub Analysis/bass_v2/references (never in the repo)."""
import os, numpy as np, soundfile as sf
from scipy.signal import butter, sosfiltfilt, sosfilt, hilbert, find_peaks

W = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/references')
NAMES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B']


def load(k, what='orig', mono=True):
    """Source or stem, always at the source sample rate (Demucs writes 44.1 kHz)."""
    src = f'{W}/src/{k}.wav'
    sr0 = sf.info(src).samplerate
    p = src if what == 'orig' else f'{W}/stems/htdemucs/{k}/{what}.wav'
    y, sr = sf.read(p)
    if mono and y.ndim > 1:
        y = y.mean(1)
    if sr != sr0:
        from scipy.signal import resample_poly
        from math import gcd
        g = gcd(sr0, sr)
        y = resample_poly(y, sr0 // g, sr // g, axis=0)
        n = sf.info(src).frames
        y = y[:n] if len(y) >= n else np.pad(y, [(0, n - len(y))] + [(0, 0)] * (y.ndim - 1))
        sr = sr0
    return y, sr


def lp(y, sr, fc, order=4):
    return sosfiltfilt(butter(order, fc, 'low', fs=sr, output='sos'), y)


def bp(y, sr, lo, hi, order=4):
    return sosfiltfilt(butter(order, [lo, hi], 'band', fs=sr, output='sos'), y)


def envdb(y, sr, ms=5):
    e = np.abs(hilbert(y))
    k = max(1, int(ms * 1e-3 * sr))
    e = np.convolve(e, np.ones(k) / k, 'same')
    return 20 * np.log10(e + 1e-9)


def note_name(f):
    if not f or f != f:
        return '?'
    m = 69 + 12 * np.log2(f / 440)
    r = int(round(m))
    return f'{NAMES[r % 12]}{r // 12 - 1}', (m - r) * 100


def peak_freq(seg, sr, fmin=25, fmax=220, nfft=None):
    """Spectral peak with parabolic interpolation (Hann, zero padded)."""
    n = len(seg)
    nfft = nfft or 1 << int(np.ceil(np.log2(n * 8)))
    s = np.abs(np.fft.rfft(seg * np.hanning(n), nfft))
    fr = np.fft.rfftfreq(nfft, 1 / sr)
    m = (fr >= fmin) & (fr <= fmax)
    i = np.argmax(np.where(m, s, 0))
    if 0 < i < len(s) - 1:
        a, b, c = np.log(s[i - 1] + 1e-12), np.log(s[i] + 1e-12), np.log(s[i + 1] + 1e-12)
        d = 0.5 * (a - c) / (a - 2 * b + c)
        return fr[i] + d * (fr[1] - fr[0])
    return fr[i]


def harmonics(seg, sr, f0, n=10):
    """Level of H1..Hn re H1 (dB), peak within +-3% of k*f0, Hann."""
    N = len(seg)
    nfft = 1 << int(np.ceil(np.log2(N * 8)))
    s = np.abs(np.fft.rfft(seg * np.hanning(N), nfft))
    fr = np.fft.rfftfreq(nfft, 1 / sr)
    out = []
    for k in range(1, n + 1):
        m = (fr > k * f0 * .97) & (fr < k * f0 * 1.03)
        out.append(s[m].max() if m.any() else 1e-12)
    out = np.array(out)
    return 20 * np.log10(out / out[0] + 1e-12)


def segment_notes(bass, sr, fc=130, thr_db=-16, min_ms=60, dip_db=8, smooth_ms=14):
    """Notes from a bass signal: gate on a smoothed low-passed envelope
    (thr re the 98th percentile), split where the envelope dips dip_db."""
    lo = lp(bass, sr, fc)
    e = envdb(lo, sr, smooth_ms)
    ref = np.percentile(e, 98)
    on = e > ref + thr_db
    idx = np.where(np.diff(on.astype(int)) != 0)[0] + 1
    if on[0]:
        idx = np.r_[0, idx]
    if on[-1]:
        idx = np.r_[idx, len(on)]
    segs = [(idx[i], idx[i + 1]) for i in range(0, len(idx) - 1, 2)]
    out = []
    for a, b in segs:
        if (b - a) / sr * 1000 < min_ms:
            continue
        # split on dips: local maxima separated by >= dip_db valley
        seg = e[a:b]
        pk, _ = find_peaks(seg, prominence=dip_db, distance=int(.06 * sr))
        if len(pk) <= 1:
            out.append((a, b))
        else:
            cuts = [a]
            for p, q in zip(pk[:-1], pk[1:]):
                cuts.append(a + p + int(np.argmin(seg[p:q])))
            cuts.append(b)
            out += [(cuts[i], cuts[i + 1]) for i in range(len(cuts) - 1)]
    return lo, e, ref, out


def note_table(bass, sr, t0=0, t1=None, **kw):
    t1 = t1 or len(bass) / sr
    a0, a1 = int(t0 * sr), int(t1 * sr)
    lo, e, ref, segs = segment_notes(bass[a0:a1], sr, **kw)
    rows = []
    for a, b in segs:
        d = (b - a) / sr
        m0, m1 = a + int(.35 * (b - a)), a + int(.85 * (b - a))
        if m1 - m0 < int(.04 * sr):
            m0, m1 = a, b
        f = peak_freq(lo[m0:m1], sr)
        nm = note_name(f)
        lvl = np.median(e[m0:m1]) - ref
        pk = a + int(np.argmax(e[a:b]))
        rows.append(dict(t=t0 + a / sr, dur=d, f0=f, note=nm[0], cents=nm[1], lvl=lvl,
                         peak_ms=(pk - a) / sr * 1000))
    return rows


def inst_freq(y, sr, f_lo, f_hi, smooth_ms=12):
    """Instantaneous frequency (Hz) and amplitude of the component in [f_lo, f_hi]."""
    z = hilbert(bp(y, sr, f_lo, f_hi, 3))
    ph = np.unwrap(np.angle(z))
    f = np.gradient(ph) * sr / (2 * np.pi)
    k = max(1, int(smooth_ms * 1e-3 * sr))
    f = np.convolve(f, np.ones(k) / k, 'same')
    return f, np.abs(z), z


def drum_onsets(d, sr, hop=256):
    """Onset times, strength and spectral centroid (Hz) of the drums stem."""
    import librosa
    S = np.abs(librosa.stft(d, n_fft=2048, hop_length=hop))
    fl = np.maximum(0, np.diff(np.log1p(S * 30), axis=1)).sum(0)
    fl = fl / (fl.max() + 1e-9)
    pk, _ = find_peaks(fl, height=.12, distance=int(.05 * sr / hop))
    fr = librosa.fft_frequencies(sr=sr, n_fft=2048)
    out = []
    for p in pk:
        s = S[:, p + 1:p + 5].mean(1)
        out.append((p * hop / sr, fl[p], float((fr * s).sum() / (s.sum() + 1e-9)),
                    float(s[fr < 120].sum() / (s.sum() + 1e-9))))
    return out


def tempo_from_onsets(times, lo=60, hi=170):
    """Best period by histogram of inter-onset multiples (comb score)."""
    t = np.asarray(times)
    best = None
    for bpm in np.arange(lo, hi, .1):
        p = 60 / bpm
        ph = (t / p) % 1
        ph = np.minimum(ph, 1 - ph)
        sc = np.mean(np.cos(2 * np.pi * ph))
        if best is None or sc > best[1]:
            best = (bpm, sc)
    return best
