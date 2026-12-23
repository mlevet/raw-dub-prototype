"""Per-note crest factor and attack shape of the reference vs candidates A, E, F (Warming, Heights). Local data only."""
import os, json, numpy as np, soundfile as sf
from scipy.ndimage import maximum_filter1d
SR = 44100; BASE = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison')
def rd(p): y, _ = sf.read(p); return y if y.ndim == 1 else y[:, 0]
def env(y, ms): n = max(1, int(ms * 1e-3 * SR)); return np.sqrt(np.convolve(y * y, np.ones(n) / n, 'same') + 1e-20)
def db(x): return 20 * np.log10(np.asarray(x) + 1e-12)
def segments(ref):
    e = env(ref, 10); thr = e.max() * 10 ** (-24 / 20); on = e > thr; segs = []; i = 0
    while i < len(on):
        if on[i]:
            j = i
            while j < len(on) and on[j]: j += 1
            if (j - i) / SR > .15: segs.append((i, j))
            i = j
        else: i += 1
    return segs
def note_metrics(y, a, b):
    seg = y[a:b]; e = maximum_filter1d(np.abs(seg), int(.03 * SR)); e_s = e; pk = e.max(); n = len(seg); sus = np.median(e_s[n // 2:]); rms = np.sqrt(np.mean(seg ** 2))
    i10 = np.argmax(e >= .1 * pk); i90 = np.argmax(e >= .9 * pk); ipk = int(np.argmax(e)); early = np.sum(seg[:int(.05 * SR)] ** 2) / np.sum(seg ** 2)
    # slope of the decay between 30 % and 100 % of the note, dB/s, from the 30 ms envelope
    k = np.arange(n // 3, n) / SR; sl = np.polyfit(k, db(e_s[n // 3:]), 1)[0]
    return dict(crest_dB=float(db(np.abs(seg).max()) - db(rms)), peak_over_sustain_dB=float(db(pk) - db(sus)), rise10_90_ms=1e3 * (i90 - i10) / SR, peak_time_ms=1e3 * ipk / SR, early50_share=float(early), decay_dB_s=float(sl), dur_s=n / SR)
OUT = {}
for tr in ('warming', 'heights'):
    d = f'{BASE}/individual_renders/{tr}/protocol2'; C = {c: rd(f'{d}/{c}_matched.wav') for c in 'AEF'}; n = len(C['A']); ref = rd(f'{BASE}/blind/{tr}_protocol2_blind.wav')[:n]
    S = segments(ref); print(f'\n{tr}: {len(S)} notes, durations', [round((b - a) / SR, 2) for a, b in S]); OUT[tr] = {}
    M = {'ref': ref, **C}; R = {k: [note_metrics(v, a, b) for a, b in S] for k, v in M.items()}
    keys = list(R['ref'][0]); print('  per-note mean   ' + ' '.join(f'{k:>20}' for k in keys))
    for k in M: m = {q: float(np.mean([x[q] for x in R[k]])) for q in keys}; OUT[tr][k] = m; print(f'  {k:4s}           ' + ' '.join(f'{m[q]:20.2f}' for q in keys))
    print('  mean abs difference to the reference, per note (smaller = closer):')
    for c in 'AEF': print(f'   {c}: ' + '  '.join(f'{q} {np.mean([abs(R[c][i][q] - R["ref"][i][q]) for i in range(len(S))]):.2f}' for q in keys if q != 'dur_s'))
    OUT[tr]['notes'] = {k: R[k] for k in M}
json.dump(OUT, open(f'{BASE}/measurements/gate_crest_attack.json', 'w'), indent=1)
