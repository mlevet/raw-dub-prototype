"""Kitachi: long 41 Hz notes are runs of repeated notes (user: bassline starts with the same note repeated, glued). Split notes > 0.5 s at the dips of the 300 Hz-low-passed envelope (prominence 1.5 dB, min spacing 0.09 s). literal_A.json -> literal_A.json (old saved as literal_A_before_split.json). Local only."""
import os, json, copy, numpy as np, soundfile as sf
from scipy.signal import butter, sosfiltfilt, find_peaks
R = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/references/analysis/kitachi/literal_A.json'); Bk = R.replace('literal_A', 'literal_A_before_split')
if not os.path.exists(Bk): json.dump(json.load(open(R)), open(Bk, 'w'), indent=1)
d = json.load(open(Bk)); st = d['start']; ss = d['step_s']
y, sr = sf.read(os.path.expanduser('~/Music/RawDub Analysis/bass_v2/references/stems/htdemucs/kitachi/bass.wav')); y = y.mean(1)[int(st * sr):int((st + 8.3) * sr)]
w = sosfiltfilt(butter(4, 300, fs=sr, output='sos'), y); ew = np.sqrt(np.convolve(w * w, np.ones(int(.008 * sr)) / int(.008 * sr), 'same')); E = 20 * np.log10(ew / np.percentile(ew, 99) + 1e-6)[::441]
pk, _ = find_peaks(-E, prominence=1.5, distance=8); dips = pk / 100.0
out = []
for n in d['notes']:
    t0 = n['t'] - st; t1 = t0 + n['dur']
    if n['dur'] <= .5: out.append(n); continue
    cuts = [x for x in dips if t0 + .06 < x < t1 - .1]; on = [max(t0, 0.0) if t0 < 0 else t0]
    for x in cuts:
        if x - on[-1] >= .09: on.append(float(x))
    on.append(t1)
    for a, b in zip(on[:-1], on[1:]):
        m = copy.deepcopy(n); m['t'] = st + a; m['dur'] = b - a; m['len_steps'] = (b - a) / ss; m['step'] = a / ss; m['carry'] = bool(n.get('carry')) and a == on[0] and t0 < 0; out.append(m)
d['notes'] = out; json.dump(d, open(R, 'w'), indent=1)
print(len(d['notes']), 'notes (was', len(json.load(open(Bk))['notes']), ')'); print([(round(n['t'] - st, 2), round(n['dur'], 2), round(n['f0'])) for n in out])
