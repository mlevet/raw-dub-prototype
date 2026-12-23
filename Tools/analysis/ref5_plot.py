#!/usr/bin/env python3
"""Annotated passage figure: spectrogram of original and bass stem, f0 track,
harmonic envelopes (bands around k*f0), drums.   ref5_plot.py KEY T0 T1 [--f0 HZ] [--fmax HZ] [--out FILE]"""
import sys, os, argparse
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ref5_lib import *
import matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
import librosa

ap = argparse.ArgumentParser(); ap.add_argument('key'); ap.add_argument('t0', type=float); ap.add_argument('t1', type=float)
ap.add_argument('--f0', type=float, default=None); ap.add_argument('--fmax', type=float, default=500)
ap.add_argument('--out', default=None); ap.add_argument('--nh', type=int, default=4)
a = ap.parse_args()
o, sr = load(a.key, 'orig'); b, _ = load(a.key, 'bass'); d, _ = load(a.key, 'drums')
s0, s1 = int(a.t0 * sr), int(a.t1 * sr)
x = np.arange(s0, s1) / sr
f0 = a.f0
if f0 is None:
    f0 = peak_freq(lp(b[s0:s1], sr, 130), sr, 28, 130)
fig, ax = plt.subplots(5, 1, figsize=(16, 14), sharex=True, gridspec_kw=dict(height_ratios=[2, 2, 1.3, 2, 1]))
for i, (w, y) in enumerate([('original', o), ('bass stem', b)]):
    S = np.abs(librosa.stft(y[s0:s1], n_fft=8192, hop_length=256))
    fr = librosa.fft_frequencies(sr=sr, n_fft=8192); m = fr < a.fmax
    mx = 20 * np.log10(S.max())
    ax[i].imshow(20 * np.log10(S[m] + 1e-6), origin='lower', aspect='auto', extent=[a.t0, a.t1, 0, fr[m].max()], vmin=mx - 55, vmax=mx, cmap='magma')
    ax[i].set_ylabel('Hz'); ax[i].set_title(f'{a.key}: {w}  (reference f0 = {f0:.1f} Hz)', fontsize=9)
    for k in range(1, a.nh + 1):
        if k * f0 < a.fmax: ax[i].axhline(k * f0, color='c', lw=.3, alpha=.5)
fi, amp, _ = inst_freq(b[s0 - 2000:s1 + 2000], sr, f0 * .6, f0 * 1.5, 10)
fi = fi[2000:-2000]; ai = 20 * np.log10(amp[2000:-2000] + 1e-9); ai -= ai.max()
ax[2].plot(x[ai > -25], fi[ai > -25], '.', ms=1); ax[2].set_ylabel('f0 (Hz), gated'); ax[2].set_ylim(f0 * .7, f0 * 1.4)
for k in range(1, a.nh + 1):
    e = envdb(bp(b, sr, f0 * k * .8, f0 * k * 1.2, 3), sr, 10)[s0:s1]
    ax[3].plot(x, e - (envdb(bp(b, sr, f0 * .8, f0 * 1.2, 3), sr, 10)[s0:s1]).max(), lw=.8, label=f'H{k} band')
ax[3].legend(fontsize=7, ncol=4); ax[3].set_ylabel('dB re H1 peak'); ax[3].set_ylim(-60, 6)
ax[4].plot(x, d[s0:s1], lw=.3, c='gray'); ax[4].set_ylabel('drums'); ax[4].set_xlabel('s')
plt.tight_layout(); plt.savefig(a.out or f'{W}/plots/{a.key}_{int(a.t0)}-{int(a.t1)}.png', dpi=60)
