"""Refine note onsets/offsets of the babylon2 literal from the stem envelope: notes that follow a dip start on the rising edge, notes before a dip end on the falling edge. Writes literal_A.json (old one saved as literal_A_before_refine.json). Local only."""
import os, json, numpy as np, soundfile as sf
from scipy.signal import butter, sosfiltfilt
R = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/references/analysis/babylon2/literal_A.json'); d = json.load(open(R)); N = d['notes']
y, sr = sf.read(os.path.expanduser('~/Music/RawDub Analysis/stems/babylon/bass.wav')); y = y.mean(1)[200 * sr:208 * sr]
s = sosfiltfilt(butter(4, 300, fs=sr, output='sos'), y); n3 = int(.003 * sr); e = np.sqrt(np.convolve(s * s, np.ones(n3) / n3, 'same'))
db = lambda x: 20 * np.log10(x + 1e-12); TH = -12
json.dump(d, open(R.replace('literal_A', 'literal_A_before_refine'), 'w'), indent=1)
for i, q in enumerate(N):
    a = int(q['t'] * sr); b = int((q['t'] + q['dur']) * sr); pk = np.percentile(e[a:b], 90); th = pk * 10 ** (TH / 20)
    pre = e[max(0, a - int(.04 * sr)):a + 1]
    q['gap_before'] = bool(db(np.mean(pre)) < db(pk) - 9 or a < int(.06 * sr) and e[max(0, a)] < th)
q_prev = None
for i, q in enumerate(N):
    a = int(q['t'] * sr); b = int((q['t'] + q['dur']) * sr); pk = np.percentile(e[a:b], 90); th = pk * 10 ** (TH / 20)
    t_on = q['t']
    if q['gap_before']:
        lo = max(0, a - int(.01 * sr)); hi = min(len(e) - 1, a + int(.15 * sr)); k = np.argmax(e[lo:hi] > th); t_on = (lo + k) / sr
    nxt = N[i + 1] if i + 1 < len(N) else None; t_end = q['t'] + q['dur']
    if nxt is not None and nxt['gap_before']:       # falling edge: last time above threshold before the next note's (refined) onset search window
        lo = int((t_on + .03) * sr); hi = int(min(nxt['t'] + .15, 8.0) * sr); seg = e[lo:hi] > th; idx = np.where(seg)[0]
        # last index of the first continuous run above threshold
        run_end = idx[0]
        for j in idx[1:]:
            if j - run_end <= int(.012 * sr): run_end = j
            else: break
        t_end = (lo + run_end) / sr
    q['_on'] = t_on; q['_end'] = t_end
for q in N: q['t_old'] = q['t']; q['dur_old'] = q['dur']; q['t'] = q['_on']; q['dur'] = max(.05, q['_end'] - q['_on']); q['len_steps'] = q['dur'] / .1; q['step'] = q['t'] / .1; del q['_on'], q['_end']
d['notes'] = N; json.dump(d, open(R, 'w'), indent=1)
print(' i  gap   t_old  dur_old ->  t_new  dur_new   dt(ms)  d_end(ms)')
for i, q in enumerate(N): print('%2d  %d  %6.3f %6.3f -> %6.3f %6.3f  %+5.0f  %+5.0f' % (i, q['gap_before'], q['t_old'], q['dur_old'], q['t'], q['dur'], 1e3 * (q['t'] - q['t_old']), 1e3 * (q['t'] + q['dur'] - q['t_old'] - q['dur_old'])))
