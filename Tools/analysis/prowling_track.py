"""First transcription of the Prowling Lion bass (user's Prowling_Lion_basse.wav, 6:29.7 in the mix) for the user to validate: f0 contour (50 ms Hann FFT, 25 ms hop), segmentation at envelope dips and pitch jumps, start/end pitch and harmonic ladder per note. Prints only; nothing is rendered or fitted. Local only."""
import os, json, numpy as np, soundfile as sf
from scipy.signal import butter, sosfiltfilt, resample_poly, find_peaks
y, sr = sf.read(os.path.expanduser('~/Downloads/Prowling_Lion_basse.wav')); y = resample_poly(y, 441, 480); sr = 44100
n3 = int(.008 * sr); e = np.sqrt(np.convolve(y * y, np.ones(n3) / n3, 'same')); E = 20 * np.log10(e / e.max() + 1e-6)[::441]
w = int(.05 * sr); hop = int(.0125 * sr); fr = np.fft.rfftfreq(1 << 16, 1 / sr); m = (fr > 28) & (fr < 140); T = []; F = []
for i in range(0, len(y) - w, hop):
    S = np.abs(np.fft.rfft(y[i:i + w] * np.hanning(w), 1 << 16)); k = np.argmax(S[m]); T.append((i + w / 2) / sr); F.append(fr[m][k])
T = np.array(T); F = np.array(F); semi = 12 * np.log2(F / 41.2)
dips, _ = find_peaks(-E, prominence=2.5, distance=12); dips = dips / 100.0
jump = [T[i] for i in range(2, len(T) - 2) if abs(np.median(semi[i:i + 3]) - np.median(semi[i - 3:i])) > 2.0 and (not jump_ if (jump_ := False) else True)]
cuts = sorted(set([round(float(d), 2) for d in dips] + [round(float(t), 2) for t in jump])); b = [0.0]
for c in cuts:
    if c - b[-1] >= .12: b.append(c)
b.append(len(y) / sr); names = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B']
def nm(f): s = int(round(12 * np.log2(f / 440) + 69)); return names[s % 12] + str(s // 12 - 1)
def lad(a, b_, f0):
    seg = y[int(a * sr):int(b_ * sr)]; 
    if len(seg) < int(.08 * sr): return None
    S = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), 1 << 17)); f = np.fft.rfftfreq(1 << 17, 1 / sr); L = lambda k: 20 * np.log10(S[(f > k * f0 * .96) & (f < k * f0 * 1.04)].max() + 1e-12)
    return [round(L(k) - L(1), 1) for k in range(2, 7)]
print(' #  onset   dur   pitch start->end (Hz)   median    note    ladder H2..H6 (dB re H1, last 60% of note)')
rows = []
for i, (a, c) in enumerate(zip(b[:-1], b[1:])):
    sel = (T >= a) & (T < c)
    if sel.sum() < 3: continue
    f = F[sel]; s0 = np.median(f[:2]); s1 = np.median(f[-3:]); med = np.median(f); L = lad(a + .4 * (c - a), c - .02, med)
    rows.append(dict(t=a, dur=c - a, f_start=float(s0), f_end=float(s1), f_med=float(med))); print('%2d %6.2f %5.2f   %5.1f -> %5.1f        %5.1f   %5s    %s' % (i, a, c - a, s0, s1, med, nm(med), L))
json.dump(rows, open(os.path.expanduser('~/Music/RawDub Analysis/bass_v2/references/analysis/prowling_first_transcription.json'), 'w'), indent=1)
