"""Metrics for the Bass V2 parity audit: sounding-part loudness, third-octave long-term spectrum, harmonic ladder, band trajectories, onset."""
import numpy as np
from scipy.signal import welch, stft
import pyloudnorm as pyln

SR = 44100
BANDS3 = 10 ** (np.arange(-17, 14) / 10.0) * 1000.0           # third-octave centres from ~20 Hz to ~20 kHz
BROAD = [(20, 60), (60, 150), (150, 400), (400, 1000), (1000, 3000), (3000, 8000), (8000, 20000)]


def sounding(x, thr=0.003):
    return np.abs(x) > thr


def rms_db(x):
    s = sounding(x)
    return 20 * np.log10(np.sqrt(np.mean(x[s] ** 2)) + 1e-12)


def peak_db(x):
    return 20 * np.log10(np.abs(x).max() + 1e-12)


def lufs(x):
    m = pyln.Meter(SR)
    y = np.stack([x, x], 1) if x.ndim == 1 else x
    return float(m.integrated_loudness(y.astype(np.float64)))


def ltas(x, nper=16384):
    """power spectrum (dB) averaged over the sounding samples only."""
    s = sounding(x)
    y = x[s]
    f, p = welch(y, SR, nperseg=nper, window='hann')
    return f, p


def third_octave(f, p):
    out = []
    for c in BANDS3:
        lo, hi = c / 2 ** (1 / 6), c * 2 ** (1 / 6)
        m = (f >= lo) & (f < hi)
        out.append(10 * np.log10(p[m].sum() + 1e-20) if m.any() else -200.0)
    return np.array(out)


def broad_bands(f, p):
    return np.array([10 * np.log10(p[(f >= a) & (f < b)].sum() + 1e-20) for a, b in BROAD])


def harmonic_ladder(x, f0, t0, dur, n=40):
    """levels of H1..Hn (dB re H1) from a window of the note; the fundamental is searched +-3% around f0."""
    a, b = int(t0 * SR), int((t0 + dur) * SR)
    seg = x[a:b] * np.hanning(b - a)
    N = 1 << 17
    sp = np.abs(np.fft.rfft(seg, N))
    fr = np.fft.rfftfreq(N, 1 / SR)
    lv = []
    for k in range(1, n + 1):
        m = (fr > k * f0 * 0.97) & (fr < k * f0 * 1.03)
        lv.append(20 * np.log10(sp[m].max() + 1e-12) if m.any() else -200)
    lv = np.array(lv)
    return lv - lv[0], lv[0]


def band_traj(x, t0, dur, hop=0.005, edges=(20, 80, 300, 1000, 3000, 8000, 20000)):
    """short-time energy (dB) in broad bands for dur seconds from t0, hop 5 ms (window 20 ms)."""
    nfft = int(0.02 * SR)
    a = int(t0 * SR)
    seg = x[a:a + int(dur * SR) + nfft]
    seg = np.pad(seg, (0, max(0, int(dur * SR) + nfft - len(seg))))
    f, t, Z = stft(seg, SR, nperseg=nfft, noverlap=nfft - int(hop * SR), nfft=4096, window='hann', boundary=None)
    P = np.abs(Z) ** 2
    out = []
    for lo, hi in zip(edges[:-1], edges[1:]):
        m = (f >= lo) & (f < hi)
        out.append(10 * np.log10(P[m].sum(0) + 1e-14))
    return t, np.array(out)


def match_rms(a, b):
    """scale b so that its sounding RMS equals a's."""
    return b * 10 ** ((rms_db(a) - rms_db(b)) / 20)
