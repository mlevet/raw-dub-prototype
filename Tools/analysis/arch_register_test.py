"""Test 38: elastic legato (phrase 3, synthetic notes). Seven sounds: the B anchor split into its Register parts (R0 all off, R1 filter only, R2 per-octave Weight/Grit only, R3 = anchor B) plus the phrase-3 fits of D, F, C as colour references. Level matching as in arch_assemble (geometric mean of the active RMS values). Two files, reverse orders. Local only."""
import os, sys, json, numpy as np, soundfile as sf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); sys.argv = sys.argv[:1]
from arch_fit import *
from arch_phrases import PHR, PhraseTarget
BASE = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison'); SEED = 20270606
OUT = os.path.expanduser('~/Desktop/RawDub Blind Test 38'); KEY = f'{BASE}/answer_key/blind_test_38_key.json'; os.makedirs(OUT, exist_ok=True)
assert not os.path.exists(KEY), 'key 38 exists'
def ts(s): return '%d:%05.2f' % (s // 60, s % 60)
def fade(y, ms=8):
    n = int(ms * 1e-3 * SR); y = y.copy(); r = np.linspace(0, 1, n); y[:n] *= r; y[-n:] *= r[::-1]; return y
fits = json.load(open(f'{BASE}/measurements/fits/phrase3.json')); T = PhraseTarget(3); n = int(T.dur * SR); pB = fits['B']['params']
V = {'R0': ('B', {**pB, 'pdW': 0.0, 'pdG': 0.0, 'lp_post_hz': 0.0}), 'R1': ('B', {**pB, 'pdW': 0.0, 'pdG': 0.0}), 'R2': ('B', {**pB, 'lp_post_hz': 0.0}), 'R3': ('B', dict(pB)),
     'D': ('D', fits['D']['params']), 'F': ('F', fits['F']['params']), 'C': ('C', fits['C']['params'])}
raw = {}; rms = {}
for c, (arch, p) in V.items():
    y = render(arch, T, build_params(arch, p), f'asm38_{c}', os_=16)[:n]; raw[c] = np.pad(y, (0, n - len(y))) if len(y) < n else y; rms[c] = active_rms(raw[c])
tgt = float(np.exp(np.mean(np.log(list(rms.values()))))); mt = {c: raw[c] * tgt / rms[c] for c in V}; pk = max(np.abs(v).max() for v in mt.values()); trim = min(1.0, .891 / pk)
for c in V: sf.write(f'{BASE}/individual_renders/phrase3_{c}38_matched.wav', fade(mt[c] * trim).astype(np.float32), SR, subtype='PCM_24')
rng = np.random.default_rng(SEED); base = [str(x) for x in rng.permutation(list(V))]; ids = [int(i) for i in rng.permutation(2) + 1]; key = {}
L = ['RawDub Blind Test 38', '', 'Two files with the same phrase (a connected bass phrase through several pitches), each with SEVEN sounds on the same notes and timing, separated by one second of silence. The two files play the same seven sounds in opposite orders.',
     'There is no reference here and no right answer. Nothing in the names, metadata or this guide tells which sound is which. Same level rule as before (average level of the sounding part); no limiter. Same headphones or speakers for both files please, and tell me which.',
     'For each file: group the sounds that feel the same, say which ones you would want in the instrument as a colour (and for what), which ones are redundant with another, and what, in words, distinguishes the groups. Mark any that has the quality you called "façon Move You Run". "Equal" is a valid answer.', '']
for fid, order in zip(ids, (base, base[::-1])):
    parts = []; starts = []; pos = 0.0
    for c in order: v = fade(mt[c] * trim); starts.append(pos); parts += [v, np.zeros(SR)]; pos += len(v) / SR + 1
    sf.write(f'{OUT}/blind_test_38_{fid}.wav', np.concatenate(parts[:-1]).astype(np.float32), SR, subtype='PCM_24'); key[str(fid)] = dict(order=order, starts=[ts(t) for t in starts], dur=pos - 1)
for fid in sorted(key, key=int): L += [f'blind_test_38_{fid}.wav  ({key[fid]["dur"]:.0f} s)'] + [f'  Sound {i + 1}  {key[fid]["starts"][i]}' for i in range(7)] + ['']
open(f'{OUT}/INDEX.txt', 'w').write('\n'.join(L)); json.dump(dict(seed=SEED, note='R0 B-anchor params with Register fully off (pdW=pdG=0, lp_post_hz=0); R1 filter only; R2 per-octave Weight/Grit only; R3 = anchor B (phrase3.json B); D, F, C = phrase3.json fits', variants={c: dict(arch=a, params=p) for c, (a, p) in V.items()}, trim=trim, target_rms=tgt, files=key), open(KEY, 'w'), indent=1, default=float)
print('built', sorted(key))   # order not printed: blind
