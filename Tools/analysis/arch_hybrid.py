"""Small blind test: B (improved V2), G (clean sub + separate layer) and H = G's clean sub + B's harmonics (B high-passed above 1.5 x f0 with a TPT state-variable
high-pass, Sheet FILT-TPT-001) on three original phrases. H is an experimental construction [X]. Output: Desktop 'RawDub Blind Test 3', key in answer_key/."""
import os, sys, json, shutil
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from arch_fit import *
from arch_phrases import PHR, PhraseTarget
import soundfile as sf
BASE = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison'); FITS = f'{BASE}/measurements/fits'; SEED = 20261220
OUT = os.path.expanduser('~/Desktop/RawDub Blind Test 3')


def tpt_hp(x, fc, fs=SR, Q=0.7071):
    g = np.tan(np.pi * np.minimum(fc, .45 * fs) / fs); R = 1 / (2 * Q); h = 1 / (1 + 2 * R * g + g * g); s1 = s2 = 0.0; y = np.empty_like(x)
    for i in range(len(x)):
        hp = (x[i] - (2 * R + g[i]) * s1 - s2) * h[i]; bp = g[i] * hp + s1; lp = g[i] * bp + s2; s1 = g[i] * hp + bp; s2 = g[i] * bp + lp; y[i] = hp
    return y


def fade(y, ms=8):
    n = int(ms * 1e-3 * SR); y = y.copy(); r = np.linspace(0, 1, n); y[:n] *= r; y[-n:] *= r[::-1]; return y


def ts(s): return '%d:%05.2f' % (s // 60, s % 60)


def wr(p, y): os.makedirs(os.path.dirname(p), exist_ok=True); sf.write(p, y.astype(np.float32), SR, subtype='PCM_24')


shutil.rmtree(OUT, ignore_errors=True); os.makedirs(OUT); key = {}; L = ['RawDub Blind Test 3', '', 'Three files, one phrase each. In every file three candidates play exactly the same notes and timing, separated by one second of silence.',
     'Nothing in the names, metadata or this guide tells which candidate is which. Same level-matching rule for all (average level of the sounding part); no limiter. Change the volume once for the whole file if needed.',
     'Suggested verdict per file: rank the three candidates (1st, 2nd, 3rd) and note what you hear (weight, clarity, articulation, character).', '']
for pid in (1, 3, 4):
    T = PhraseTarget(pid); n = int(T.dur * SR); fits = json.load(open(f'{FITS}/phrase{pid}.json'))
    yB = render('B', T, build_params('B', fits['B']['params']), f'hy_B{pid}', os_=16)[:n]
    yG = render('G', T, build_params('G', fits['G']['params']), f'hy_G{pid}', os_=16)[:n]
    sub = render('G', T, build_params('G', dict(fits['G']['params'], layDb=-120.0)), f'hy_S{pid}', os_=16)[:n]
    # cutoff track: 1.5 x f0 of the current note, smoothed
    f0 = np.zeros(n); 
    for i, nt in enumerate(T.notes):
        a = int((nt['t'] - PRE) * SR); b = int((T.notes[i + 1]['t'] - PRE) * SR) if i + 1 < len(T.notes) else n; f0[max(0, a):b] = nt['freq']
    f0[:int(T.notes[0]['t'] * 0 + 1)] = T.notes[0]['freq']; f0 = np.where(f0 == 0, T.notes[0]['freq'], f0); k = int(.03 * SR); f0 = np.convolve(f0, np.ones(k) / k, 'same')
    hB = tpt_hp(yB.astype(float), 1.5 * f0)
    fb = note_feats(yB, T.nw); fs_ = note_feats(sub, T.nw); d = [a['h1'] - b['h1'] for a, b in zip(fb, fs_) if a is not None and b is not None]; s = 10 ** (np.median(d) / 20)
    yH = s * sub + hB
    ys = {'B': yB, 'G': yG, 'H': yH}; rms = {a: active_rms(y) for a, y in ys.items()}; tgt = float(np.exp(np.mean(np.log(list(rms.values())))))
    m = {a: ys[a] * tgt / rms[a] for a in ys}; pk = max(np.abs(v).max() for v in m.values()); trim = min(1.0, .891 / pk)
    rng = np.random.default_rng(SEED + pid); order = [str(x) for x in rng.permutation(['B', 'G', 'H'])]
    parts = []; starts = []; pos = 0.0
    for a in order: v = fade(m[a] * trim); starts.append(pos); parts += [v, np.zeros(SR)]; pos += len(v) / SR + 1
    name = f'blind_test_{pid}.wav'; wr(f'{OUT}/{name}', np.concatenate(parts[:-1]))
    for a in ys: wr(f'{BASE}/individual_renders/hybrid_test/phrase{pid}_{a}_matched.wav', fade(m[a] * trim)); wr(f'{BASE}/individual_renders/hybrid_test/phrase{pid}_{a}_raw.wav', ys[a])
    key[f'phrase{pid}'] = dict(seed=SEED + pid, order=order, starts=[ts(t) for t in starts], sub_scale_db=float(np.median(d)), gains_db={a: float(20 * np.log10(tgt / rms[a])) for a in ys}, trim=float(trim))
    L += [f'{name}  (phrase {pid}: {PHR[pid]["name"].replace("_", " ")}, {pos - 1:.0f} s)'] + [f'  Candidate {i + 1}  {ts(t)}' for i, t in enumerate(starts)] + ['']
    print(pid, order, key[f'phrase{pid}']['gains_db'], 'trim', round(trim, 2), 'sub scale %.1f dB' % np.median(d))
open(f'{OUT}/INDEX.txt', 'w').write('\n'.join(L)); json.dump(dict(seed_base=SEED, note='B improved V2; G clean sub + layer; H = G sub + B harmonics above 1.5 f0', files=key), open(f'{BASE}/answer_key/blind_test_3_key.json', 'w'), indent=1)
