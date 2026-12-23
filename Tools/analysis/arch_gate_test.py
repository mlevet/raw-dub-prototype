"""Test 20: near-sine gate family (Warming, Heights). Per file: reference stem, then 3 candidates (A, E, F) in Latin-square rotation. Local only; key in answer_key/."""
import os, json, numpy as np, soundfile as sf
BASE = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison'); OUT = os.path.expanduser('~/Desktop/RawDub Blind Test 20'); SR = 44100; SEED = 20270511
os.makedirs(OUT, exist_ok=True)
def rd(p): y, sr = sf.read(p); assert sr == SR; return y if y.ndim == 1 else y[:, 0]
def ts(s): return '%d:%05.2f' % (s // 60, s % 60)
rng = np.random.default_rng(SEED); S = {}
for tr in ('warming', 'heights'):
    d = f'{BASE}/individual_renders/{tr}/protocol2'; cand = {c: rd(f'{d}/{c}_matched.wav') for c in 'AEF'}; n = len(cand['A'])
    ref = rd(f'{BASE}/blind/{tr}_protocol2_blind.wav')[:n]; S[tr] = (ref, cand)
    print(tr, 'n', n, 'ref rms %.4f' % np.sqrt(np.mean(ref ** 2)), {c: round(float(np.sqrt(np.mean(v ** 2))), 4) for c, v in cand.items()}, 'peaks', {c: round(float(np.abs(v).max()), 2) for c, v in cand.items()}, round(float(np.abs(ref).max()), 2))
ids = [int(i) for i in rng.permutation(6) + 1]; key = {}; L = ['RawDub Blind Test 20', '',
 'Six short files: three for one bass line, three for another (they are mixed in random order). Each file holds FOUR sounds on the same notes and timing, separated by one second of silence.',
 'SOUND 1 OF EACH FILE IS THE ORIGINAL BASS (taken from a separation of the recording, it can have small artefacts). Do not judge it: it is the target. Compare sounds 2, 3 and 4 with it.',
 'Nothing in the names, metadata or this guide tells which sound is which. Same level rule as before (average level of the sounding part); no limiter. Please keep the same listening level and the same headphones or speakers for the six files, and tell me which.',
 'For each file: say first which of sounds 2, 3, 4 is CLOSEST to sound 1 (the same bass), then, separately, which you like best as a bass whatever the target. Describe what you hear (weight, definition, attack, release, grain, anything unpleasant). "Equal" is a valid answer.', '']
k = 0
for tr in ('warming', 'heights'):
    ref, cand = S[tr]; base = [str(x) for x in rng.permutation(list('AEF'))]
    for r in range(3):
        fid = ids[k]; k += 1; order = ['ref'] + base[r:] + base[:r]; parts = []; starts = []; pos = 0.0
        for c in order: v = ref if c == 'ref' else cand[c]; starts.append(pos); parts += [v, np.zeros(SR)]; pos += len(v) / SR + 1
        y = np.concatenate(parts[:-1]); sf.write(f'{OUT}/blind_test_20_{fid}.wav', y.astype(np.float32), SR, subtype='PCM_24')
        key[str(fid)] = dict(track=tr, order=order, starts=[ts(t) for t in starts], dur=pos - 1, peak_db=float(20 * np.log10(np.abs(y).max())))
fids = sorted(key, key=int)
for fid in fids: L += [f'blind_test_20_{fid}.wav  ({key[fid]["dur"]:.0f} s)'] + [f'  Sound {i + 1}  {key[fid]["starts"][i]}' + ('   (original bass, target)' if i == 0 else '') for i in range(4)] + ['']
open(f'{OUT}/INDEX.txt', 'w').write('\n'.join(L)); json.dump(dict(seed=SEED, note='candidates are the first-study A (production V2 fit), E, F; *_matched renders are level-matched to the reference in the first study; reference = first section of the first-study blind wav', files=key), open(f'{BASE}/answer_key/blind_test_20_key.json', 'w'), indent=1)
print({f: (key[f]['track'], key[f]['order'], round(key[f]['peak_db'], 1)) for f in fids}); print(sorted(os.listdir(OUT)))
