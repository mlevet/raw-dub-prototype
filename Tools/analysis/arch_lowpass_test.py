"""Test 39. File 1: elastic legato (phrase 3, no reference): the A engine with the B anchor's parameters (per-octave part off) and the post low-pass at six settings (off, 400, 190.9 = anchor R1, 130, 90 Hz, 190.9 tracking the note). File 2: Prowling Lion, stem first (target), then A (old fit), A + low-pass 190.9, A re-ranged (test 37 'N') + low-pass 190.9, F. Level matching as before. Local only."""
import os, sys, json, numpy as np, soundfile as sf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); sys.argv = sys.argv[:1]
from arch_fit import *
from arch_phrases import PHR, PhraseTarget
BASE = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison'); SEED = 20270607
OUT = os.path.expanduser('~/Desktop/RawDub Blind Test 39'); KEY = f'{BASE}/answer_key/blind_test_39_key.json'; os.makedirs(OUT, exist_ok=True)
assert not os.path.exists(KEY), 'key 39 exists'
def ts(s): return '%d:%05.2f' % (s // 60, s % 60)
def fade(y, ms=8):
    n = int(ms * 1e-3 * SR); y = y.copy(); r = np.linspace(0, 1, n); y[:n] *= r; y[-n:] *= r[::-1]; return y
rng = np.random.default_rng(SEED); key = {}; allv = {}
# ---- file 1: phrase 3, no reference
fits = json.load(open(f'{BASE}/measurements/fits/phrase3.json')); T = PhraseTarget(3); n = int(T.dur * SR); pB = {**fits['B']['params'], 'pdW': 0.0, 'pdG': 0.0}
V = {'L0': {**pB, 'lp_post_hz': 0.0}, 'L400': {**pB, 'lp_post_hz': 400.0}, 'L190': dict(pB), 'L130': {**pB, 'lp_post_hz': 130.0}, 'L90': {**pB, 'lp_post_hz': 90.0}, 'L190T': {**pB, 'lp_k': 1.0, 'lp_ref': 55.0}}
raw = {}; rms = {}
for c, p in V.items():
    y = render('B', T, build_params('B', p), f'asm39_{c}', os_=16)[:n]; raw[c] = np.pad(y, (0, n - len(y))) if len(y) < n else y; rms[c] = active_rms(raw[c])
tgt = float(np.exp(np.mean(np.log(list(rms.values()))))); mt = {c: raw[c] * tgt / rms[c] for c in V}; trim = min(1.0, .891 / max(np.abs(v).max() for v in mt.values()))
order = [str(x) for x in rng.permutation(list(V))]; parts = []; starts = []; pos = 0.0
for c in order: v = fade(mt[c] * trim); starts.append(pos); parts += [v, np.zeros(SR)]; pos += len(v) / SR + 1
sf.write(f'{OUT}/blind_test_39_1.wav', np.concatenate(parts[:-1]).astype(np.float32), SR, subtype='PCM_24'); key['1'] = dict(kind='phrase3_no_reference', order=order, starts=[ts(t) for t in starts], dur=pos - 1, variants=V, trim=trim)
# ---- file 2: Prowling with stem
import arch_prowling_run
Tp = Target('prowling'); n2 = len(Tp.ref); f2 = json.load(open(f'{BASE}/measurements/fits/prowling.json')); pa = f2['P2_A']['params']; NEW = dict(Weight=.4, Grit=.4, Fold=.2); LP = 190.9
V2 = {'A': ('A', pa), 'AL': ('A', {**pa, 'lp_post_hz': LP}), 'NL': ('A', {**pa, **NEW, 'lp_post_hz': LP}), 'F': ('F', f2['P2_F']['params'])}; C = {}; gains = {}
for c, (arch, p) in V2.items():
    y = render(arch, Tp, build_params(arch, p), f'asm39p_{c}', os_=16)[:n2]; y = np.pad(y, (0, n2 - len(y))) if len(y) < n2 else y; g = Tp.rms / active_rms(y); C[c] = y * g; gains[c] = float(20 * np.log10(g))
trim2 = min(1.0, .891 / max(np.abs(v).max() for v in [Tp.ref, *C.values()])); order2 = ['ref'] + [str(x) for x in rng.permutation(list(V2))]; parts = []; starts = []; pos = 0.0
for c in order2: v = fade((Tp.ref if c == 'ref' else C[c]) * trim2); starts.append(pos); parts += [v, np.zeros(SR)]; pos += len(v) / SR + 1
sf.write(f'{OUT}/blind_test_39_2.wav', np.concatenate(parts[:-1]).astype(np.float32), SR, subtype='PCM_24'); key['2'] = dict(kind='prowling_with_stem', order=order2, starts=[ts(t) for t in starts], dur=pos - 1, variants={c: dict(arch=a, params=p) for c, (a, p) in V2.items()}, gains_dB=gains, trim=trim2)
L = ['RawDub Blind Test 39', '', 'Two short files.', '',
     'FILE 1 (blind_test_39_1.wav): SIX sounds of the same phrase (a connected bass phrase through several pitches), one second of silence between them. THERE IS NO REFERENCE AND NO TARGET in this file: sound 1 is just one of the six. Judge each sound for itself. Question: which would you keep as a colour, which are the same as another, and in what order of "dark/round" to "open/bright" would you put them?',
     'FILE 2 (blind_test_39_2.wav): here sound 1 IS THE ORIGINAL BASS (the target; do not judge it), then FOUR sounds on the same notes and timing. Question: which of sounds 2 to 5 is closest to sound 1 (weight, body, attack together)? Say too if one still has the clicky "Kitachi" character.',
     'Nothing in the names, metadata or this guide tells which sound is which. Same level rule as before; no limiter. Same headphones or speakers for both files please, and tell me which.', '']
L += [f'blind_test_39_1.wav  ({key["1"]["dur"]:.0f} s, no reference)'] + [f'  Sound {i + 1}  {key["1"]["starts"][i]}' for i in range(6)] + ['', f'blind_test_39_2.wav  ({key["2"]["dur"]:.0f} s)'] + [f'  Sound {i + 1}  {key["2"]["starts"][i]}' + ('   (original bass, target)' if i == 0 else '') for i in range(5)]
open(f'{OUT}/INDEX.txt', 'w').write('\n'.join(L)); json.dump(dict(seed=SEED, note='L0 no low-pass; L400; L190 = anchor R1; L130; L90; L190T = 190.9 Hz tracking the note (lp_k 1, ref 55 Hz). File 2: A=old fit, AL=A + lp 190.9, NL=A re-ranged (W.4 G.4 F.2) + lp 190.9, F=fit', files=key), open(KEY, 'w'), indent=1, default=float)
print('built', sorted(key))
