"""Test 21: does the reference's level contour (soft onset, intra-note variation/decay) give the near-sine candidates their weight? Lab-only gain contour g(t) = ref envelope / candidate envelope, limited and smoothed, applied inside the reference's note segments; energy re-matched. Local only."""
import os, sys, json, numpy as np, soundfile as sf
from scipy.ndimage import maximum_filter1d, uniform_filter1d
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'arch_gate_crest.py')).read().split("OUT = {}")[0])
OUT = os.path.expanduser('~/Desktop/RawDub Blind Test 21'); SEED = 20270518; os.makedirs(OUT, exist_ok=True)
def ts(s): return '%d:%05.2f' % (s // 60, s % 60)
def penv(y): return uniform_filter1d(maximum_filter1d(np.abs(y), int(.03 * SR)), int(.06 * SR)) + 1e-6
def contour(ref, y, segs):
    g = np.ones(len(y)); er, ec = penv(ref), penv(y)
    for a, b in segs:
        r = np.clip(er[a:b] / ec[a:b], 10 ** (-12 / 20), 10 ** (8 / 20)); g[a:b] = r
    g = uniform_filter1d(g, int(.02 * SR)); return y * g
def arms(y): a = np.abs(y) > 10 ** (-40 / 20) * np.abs(y).max(); return float(np.sqrt(np.mean(y[a] ** 2)))
rng = np.random.default_rng(SEED); files = {}; info = {}
for tr in ('warming', 'heights'):
    d = f'{BASE}/individual_renders/{tr}/protocol2'; C = {c: rd(f'{d}/{c}_matched.wav') for c in 'AF'}; n = len(C['A']); ref = rd(f'{BASE}/blind/{tr}_protocol2_blind.wav')[:n]; S = segments(ref)
    V = {'A': C['A'], 'Ac': contour(ref, C['A'], S), 'F': C['F'], 'Fc': contour(ref, C['F'], S)}
    for k in ('Ac', 'Fc'): V[k] = V[k] * arms(C[k[0]]) / arms(V[k])      # same active RMS as the uncontoured base
    pk = max(np.abs(v).max() for v in V.values()); trim = min(1.0, .891 / pk); V = {k: v * trim for k, v in V.items()}; ref = ref * trim
    info[tr] = {k: dict(crest=float(db(np.abs(v).max()) - db(np.sqrt(np.mean(v[np.abs(v) > 1e-3 * np.abs(v).max()] ** 2)))), peak=float(db(np.abs(v).max()))) for k, v in {'ref': ref, **V}.items()}; files[tr] = (ref, V, trim); print(tr, 'trim %.2f' % trim, {k: (round(i['crest'], 1), round(i['peak'], 1)) for k, i in info[tr].items()})
ids = [int(i) for i in rng.permutation(4) + 1]; key = {}; L = ['RawDub Blind Test 21', '',
 'Four short files: two for one bass line, two for another (mixed in random order). Each file holds FIVE sounds on the same notes and timing, separated by one second of silence. The two files of a bass line play the same four sounds in opposite orders.',
 'SOUND 1 OF EACH FILE IS THE ORIGINAL BASS (taken from a separation of the recording, it can have small artefacts). Do not judge it: it is the target. Compare sounds 2 to 5 with it.',
 'Nothing in the names, metadata or this guide tells which sound is which. Same level rule as before (average level of the sounding part); no limiter. Please keep the same listening level and the same headphones or speakers for the four files, and tell me which.',
 'For each file: say which of sounds 2 to 5 are closest to sound 1, which have the most weight, power and authority, and which you like best as a bass. Group the ones that sound alike. Describe what you hear (weight, onset, movement inside the notes, grain, anything unpleasant). "Equal" is a valid answer.', '']
k = 0
for tr in ('warming', 'heights'):
    ref, V, trim = files[tr]; base = [str(x) for x in rng.permutation(['A', 'Ac', 'F', 'Fc'])]
    for order4 in (base, base[::-1]):
        fid = ids[k]; k += 1; order = ['ref'] + order4; parts = []; starts = []; pos = 0.0
        for c in order: v = ref if c == 'ref' else V[c]; starts.append(pos); parts += [v, np.zeros(SR)]; pos += len(v) / SR + 1
        y = np.concatenate(parts[:-1]); sf.write(f'{OUT}/blind_test_21_{fid}.wav', y.astype(np.float32), SR, subtype='PCM_24'); key[str(fid)] = dict(track=tr, order=order, starts=[ts(t) for t in starts], dur=pos - 1)
for fid in sorted(key, key=int): L += [f'blind_test_21_{fid}.wav  ({key[fid]["dur"]:.0f} s)'] + [f'  Sound {i + 1}  {key[fid]["starts"][i]}' + ('   (original bass, target)' if i == 0 else '') for i in range(5)] + ['']
open(f'{OUT}/INDEX.txt', 'w').write('\n'.join(L)); json.dump(dict(seed=SEED, note='Ac/Fc = A/F with the reference level contour (limits -12/+8 dB, 60 ms smoothing), active RMS equal to the base; ref = first section of the first-study blind wav', info=info, files=key), open(f'{BASE}/answer_key/blind_test_21_key.json', 'w'), indent=1)
print({f: (key[f]['track'], key[f]['order']) for f in sorted(key, key=int)}); print(sorted(os.listdir(OUT)))
