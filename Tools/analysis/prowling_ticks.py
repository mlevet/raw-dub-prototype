"""Validation file for the Prowling Lion transcription: the user's bass with a short tick at each detected note start (1 kHz tick = envelope dip, 2 kHz tick = pitch jump). Local only."""
import os, json, numpy as np, soundfile as sf
from scipy.signal import resample_poly, find_peaks
y, sr = sf.read(os.path.expanduser('~/Downloads/Prowling_Lion_basse.wav')); y = resample_poly(y, 441, 480); sr = 44100
n3 = int(.008 * sr); e = np.sqrt(np.convolve(y * y, np.ones(n3) / n3, 'same')); E = 20 * np.log10(e / e.max() + 1e-6)[::441]
w = int(.05 * sr); hop = int(.0125 * sr); fr = np.fft.rfftfreq(1 << 16, 1 / sr); m = (fr > 28) & (fr < 140); T = []; F = []
for i in range(0, len(y) - w, hop):
    S = np.abs(np.fft.rfft(y[i:i + w] * np.hanning(w), 1 << 16)); k = np.argmax(S[m]); T.append((i + w / 2) / sr); F.append(fr[m][k])
T = np.array(T); semi = 12 * np.log2(np.array(F) / 41.2)
dips = [round(float(d) / 100, 2) for d in find_peaks(-E, prominence=2.5, distance=12)[0]]
jumps = []
for i in range(3, len(T) - 3):
    if abs(np.median(semi[i:i + 3]) - np.median(semi[i - 3:i])) > 2.0 and (not jumps or T[i] - jumps[-1] > .12): jumps.append(round(float(T[i]), 2))
def tick(f, n=int(.004 * sr)): t = np.arange(n) / sr; return np.sin(2 * np.pi * f * t) * np.hanning(n)
out = y * 0.5; 
for t in dips: a = int(t * sr); out[a:a + int(.004 * sr)] += 0.35 * tick(1000)
for t in jumps: a = int(t * sr); out[a:a + int(.004 * sr)] += 0.35 * tick(2000)
os.makedirs(os.path.expanduser('~/Desktop/RawDub Prowling Lion check'), exist_ok=True)
sf.write(os.path.expanduser('~/Desktop/RawDub Prowling Lion check/prowling_basse_avec_tics.wav'), out.astype(np.float32), sr, subtype='PCM_24')
open(os.path.expanduser('~/Desktop/RawDub Prowling Lion check/LISEZ_MOI.txt'), 'w').write('Prowling_Lion_basse (7.35 s) at half level with a short tick at each detected note start.\n1 kHz tick = start at an envelope dip; 2 kHz tick = start at a pitch jump.\nQuestion: do the ticks fall on the starts of the notes of the line? Which ones are wrong (too many, missing, late)? Time of the ticks:\n  1 kHz: ' + ', '.join('%.2f' % t for t in dips) + '\n  2 kHz: ' + ', '.join('%.2f' % t for t in jumps) + '\n')
print(len(dips), 'dip ticks;', len(jumps), 'jump ticks'); print(dips); print(jumps)
