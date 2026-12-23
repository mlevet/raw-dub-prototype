"""Test 22: family 2 (even-rich thump with onset pitch fall), Truth Dub. Ref + A, B, D, F (matched renders, protocol 2), two files in reverse orders. C skipped (cannot make even ladders), E and G weak. Local only."""
import os, json, numpy as np, soundfile as sf
BASE = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison'); SR = 44100; SEED = 20270521
OUT = os.path.expanduser('~/Desktop/RawDub Blind Test 22'); KEY = f'{BASE}/answer_key/blind_test_22_key.json'; os.makedirs(OUT, exist_ok=True)
assert not os.path.exists(KEY), 'key 22 exists, refuse to overwrite'
def rd(p): y, _ = sf.read(p); return y if y.ndim == 1 else y[:, 0]
def ts(s): return '%d:%05.2f' % (s // 60, s % 60)
d = f'{BASE}/individual_renders/truth/protocol2'; C = {c: rd(f'{d}/{c}_matched.wav') for c in 'ABDF'}; n = len(C['A']); ref = rd(f'{BASE}/blind/truth_protocol2_blind.wav')[:n]
pk = max(np.abs(v).max() for v in [ref, *C.values()]); trim = min(1.0, .891 / pk); ref = ref * trim; C = {k: v * trim for k, v in C.items()}
rng = np.random.default_rng(SEED); base = [str(x) for x in rng.permutation(list('ABDF'))]; ids = [int(i) for i in rng.permutation(2) + 1]; key = {}
L = ['RawDub Blind Test 22', '', 'Two short files, same bass line (Truth Dub), each with FIVE sounds on the same notes and timing, separated by one second of silence. The two files play the same four sounds in opposite orders.',
     'SOUND 1 OF EACH FILE IS THE ORIGINAL BASS (taken from a separation of the recording, it can have small artefacts). Do not judge it: it is the target. Compare sounds 2 to 5 with it.',
     'Nothing in the names, metadata or this guide tells which sound is which. Same level rule as before (average level of the sounding part); no limiter. Please keep the same listening level and the same headphones or speakers for both files, and tell me which.',
     'For each file: which of sounds 2 to 5 are closest to sound 1, which has the most weight, power and authority, which has the attack (thump, pitch drop at the start of the notes) closest to sound 1, and which you like best as a bass. Group the ones that sound alike. Describe what you hear. "Equal" is a valid answer.', '']
for fid, order4 in zip(ids, (base, base[::-1])):
    order = ['ref'] + order4; parts = []; starts = []; pos = 0.0
    for c in order: v = ref if c == 'ref' else C[c]; starts.append(pos); parts += [v, np.zeros(SR)]; pos += len(v) / SR + 1
    y = np.concatenate(parts[:-1]); sf.write(f'{OUT}/blind_test_22_{fid}.wav', y.astype(np.float32), SR, subtype='PCM_24'); key[str(fid)] = dict(order=order, starts=[ts(t) for t in starts], dur=pos - 1)
for fid in sorted(key, key=int): L += [f'blind_test_22_{fid}.wav  ({key[fid]["dur"]:.0f} s)'] + [f'  Sound {i + 1}  {key[fid]["starts"][i]}' + ('   (original bass, target)' if i == 0 else '') for i in range(5)] + ['']
open(f'{OUT}/INDEX.txt', 'w').write('\n'.join(L)); json.dump(dict(seed=SEED, note='Truth protocol2 matched renders A,B,D,F; ref = first section of truth_protocol2_blind.wav; common trim %.3f' % trim, files=key), open(KEY, 'w'), indent=1)
print(trim, {f: key[f]['order'] for f in key}); print(sorted(os.listdir(OUT)))
