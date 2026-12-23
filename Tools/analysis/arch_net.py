"""What do 'net' (clean/defined) and 'bave' (smeared) measure? Per-note metrics on the blind-test-5 renders (D, C, G), compared with the user's verdicts."""
import os, sys, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np, soundfile as sf
from arch_fit import PRE, SR
from arch_phrases import PhraseTarget, PHR
BASE = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison'); W = f'{BASE}/individual_renders/wide_test'
def env(y, ms=4):
    n = int(ms * 1e-3 * SR); k = np.ones(n) / n; return np.sqrt(np.convolve(y * y, k, 'same') + 1e-18)
def db(x): return 20 * np.log10(x + 1e-12)
def spec(seg, fs=SR):
    w = np.hanning(len(seg)); S = np.abs(np.fft.rfft(seg * w, 1 << int(np.ceil(np.log2(len(seg))) + 1))); f = np.fft.rfftfreq(2 * (len(S) - 1), 1 / fs); return f, S
def metrics(y, T):
    out = []; n = len(T.notes)
    for i, nt in enumerate(T.notes):
        t0 = nt['t'] - PRE; g = nt['gate']; f0 = nt['freq']
        if g < .15: continue
        nxt = (T.notes[i + 1]['t'] - PRE) if i + 1 < n else t0 + g + .5
        a, b = int(t0 * SR), int((t0 + g) * SR); seg = y[a:b]; e = env(y[a:min(len(y), int(nxt * SR))])
        if len(seg) < 800: continue
        sus = np.median(e[int(.5 * len(seg)) // 1: len(seg)]) if len(seg) > 10 else e.max()
        pk = e[:len(seg)].max(); d = {}
        # onset: time to 90 % of the note's own peak envelope; overshoot of the peak over the sustain level
        idx = np.argmax(e[:len(seg)] >= .9 * pk); d['rise_ms'] = 1e3 * idx / SR; d['overshoot_dB'] = db(pk) - db(sus)
        # tail: level 40 / 120 ms after gate end, relative to sustain (ringing into the next note); only if the next note starts later
        for ms in (40, 120):
            j = len(seg) + int(ms * 1e-3 * SR); d[f'tail{ms}_dB'] = db(e[j]) - db(sus) if (j < len(e) and t0 + g + ms * 1e-3 < nxt) else np.nan
        # hash: share of 40-1500 Hz energy (steady part) that is not within +-4 % of a multiple of f0
        s2 = seg[len(seg) // 3:]; f, S = spec(s2); band = (f > 40) & (f < 1500); P = S ** 2; r = f / f0; near = np.abs(r - np.round(r)) < .04 * np.maximum(1, np.round(r)) / np.maximum(1, np.round(r)) * 1.0
        near = np.abs(r - np.round(r)) < .04; d['hash_dB'] = 10 * np.log10(P[band & ~near].sum() / P[band & near].sum() + 1e-12)
        # mud: 120-400 Hz re fundamental (steady part)
        h1 = P[(np.abs(f - f0) < .08 * f0)].sum(); d['mud_dB'] = 10 * np.log10(P[(f > 120) & (f < 400)].sum() / (h1 + 1e-12) + 1e-12); d['upper_dB'] = 10 * np.log10(P[(f > 400) & (f < 1500)].sum() / (h1 + 1e-12) + 1e-12)
        # steadiness of the fundamental level inside the note (std of 1/4-note H1 level), and amplitude wobble of the envelope
        q = len(s2) // 4; lv = []
        for k in range(4):
            ff, SS = spec(s2[k * q:(k + 1) * q]); m_ = np.abs(ff - f0) < .08 * f0; lv.append(db(SS[m_].max() if m_.any() else SS[np.argmin(np.abs(ff - f0))]))
        d['h1_wobble_dB'] = float(np.std(lv)); es = e[len(seg) // 3: len(seg)]; d['am_dB'] = float(np.std(db(es)))
        d['crest_dB'] = db(np.abs(seg).max()) - db(np.sqrt(np.mean(seg ** 2)))
        out.append(d)
    return {k: float(np.nanmean([o[k] for o in out])) for k in out[0]}
if __name__ == '__main__':
    VERD = {1: 'D>C,G (hésitant)', 2: 'D net; G,C moins nets', 3: 'D bon; G proche moins impérial; C coin-coin', 4: 'C net; D,G bavent', 5: 'G meilleur'}
    key = json.load(open(f'{BASE}/answer_key/blind_test_5_key.json'))['files']; R = {}
    for pid in range(1, 6):
        T = PhraseTarget(pid); print(f'\nphrase {pid}  [{VERD[pid]}]'); R[pid] = {}
        for a in 'DCG':
            y = sf.read(f'{W}/phrase{pid}_{a}_matched.wav')[0]; m = metrics(y, T); R[pid][a] = m
        ks = list(R[pid]['D']); print('      ' + ' '.join(f'{k[:11]:>11}' for k in ks))
        for a in 'DCG': print(f'  {a}   ' + ' '.join(f'{R[pid][a][k]:11.1f}' for k in ks))
    json.dump(R, open(f'{BASE}/measurements/net_bave_metrics.json', 'w'), indent=1)
