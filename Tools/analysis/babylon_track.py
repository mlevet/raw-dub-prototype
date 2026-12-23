"""Note tracker for the Babylon bass stem, 8 s window from START: pyin f0 + envelope dips -> literal draft (key babylon2). Local only."""
import os, sys, json, numpy as np, soundfile as sf, librosa
from scipy.signal import butter, sosfiltfilt, resample_poly
START = float(sys.argv[1]) if len(sys.argv) > 1 else 200.0
y, sr = sf.read(os.path.expanduser('~/Music/RawDub Analysis/stems/babylon/bass.wav')); y = y.mean(1)[int(START * 44100):int((START + 8) * 44100)]; y = resample_poly(y, 44100, sr) if sr != 44100 else y; sr = 44100
y = sosfiltfilt(butter(4, 400, fs=sr, output='sos'), y); hop = 441
f0, vf, vp = librosa.pyin(y, fmin=30, fmax=140, sr=sr, frame_length=8192, hop_length=hop, fill_na=np.nan)
env = np.sqrt(np.convolve(y * y, np.ones(int(.02 * sr)) / int(.02 * sr), 'same'))[::hop][:len(f0)]; E = 20 * np.log10(env / env.max() + 1e-9)
semi = 12 * np.log2(f0 / 41.2)
print('frames', len(f0), 'voiced %.2f' % np.mean(vf))
# boundaries: f0 jump > .6 semitone between smoothed neighbours, or envelope local dip >= 5 dB below both sides within 60 ms
b = [0]
for i in range(3, len(f0) - 3):
    a_, c_ = np.nanmedian(semi[i - 3:i]), np.nanmedian(semi[i:i + 3])
    jump = np.isfinite(a_) and np.isfinite(c_) and abs(c_ - a_) > .6
    dip = E[i] < E[max(0, i - 6):i - 1].max() - 5 and E[i] < E[i + 2:i + 7].max() - 5 and E[i] == E[i - 2:i + 3].min()
    if (jump or dip) and i - b[-1] >= 4: b.append(i)
b.append(len(f0)); notes = []
for s, e in zip(b[:-1], b[1:]):
    seg = semi[s:e]; seg = seg[np.isfinite(seg)]
    if e - s < 4 or len(seg) < 3 or E[s:e].max() < -25: continue
    st = np.round(np.median(seg)); f = 41.2 * 2 ** (np.median(seg) / 12)
    notes.append(dict(t=s * hop / sr, dur=(e - s) * hop / sr, f0=float(f), f_peak=float(f), lvl=float(E[s:e].max()), att_ms=None, slope_db_s=float('nan'), carry=False, legato=False, step=s * hop / sr / .1, resid_ms=0.0, len_steps=(e - s) * hop / sr / .1, semi=float(np.median(seg))))
for n in notes: print('%5.2f %5.2f %5.1f Hz %+5.1f st  lvl %5.1f' % (n['t'], n['dur'], n['f0'], n['semi'], n['lvl']))
json.dump(dict(key='babylon2', bpm=0, start=START, steps=int(len(y) / sr / .1), step_s=.1, notes=notes), open(os.path.expanduser('~/Music/RawDub Analysis/bass_v2/references/analysis/babylon2_literal_draft.json'), 'w'), indent=1)
print(len(notes), 'notes'); print(' '.join('%d' % v for v in E[::5][:140]))
