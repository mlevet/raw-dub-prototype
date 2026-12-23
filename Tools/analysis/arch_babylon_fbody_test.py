"""Test 28: F with more body (Babylon). F0 = fitted F; Fa = tilt 9.6 (160-500 Hz band matched to the reference); Fb = dec_db_s 8 (decay across the note matched); Fc = both. Lab only. Way Down in Babylon (family 3 proxy for High Rise). Reference = Demucs bass stem 200-208 s; candidates A, B, D, F fitted to it (protocol 2), matched to the reference's active RMS. Two files, reverse orders. Local only."""
import os, sys, json, numpy as np, soundfile as sf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import arch_babylon2_run as G
from arch_fit import *
BASE = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison'); SEED = 20270527
OUT = os.path.expanduser('~/Desktop/RawDub Blind Test 28'); KEY = f'{BASE}/answer_key/blind_test_28_key.json'; os.makedirs(OUT, exist_ok=True)
assert not os.path.exists(KEY), 'key 23 exists'
def ts(s): return '%d:%05.2f' % (s // 60, s % 60)
def fade(y, ms=8):
    n = int(ms * 1e-3 * SR); y = y.copy(); r = np.linspace(0, 1, n); y[:n] *= r; y[-n:] *= r[::-1]; return y
fits = json.load(open(f'{BASE}/measurements/fits/babylon2.json')); T = Target('babylon2'); n = len(T.ref); C = {}; gains = {}
P0 = fits['P2_F']['params']; VAR = {'F0': P0, 'Fa': dict(P0, tilt=9.6), 'Fb': dict(P0, dec_db_s=8.0), 'Fc': dict(P0, tilt=9.6, dec_db_s=8.0)}
for a, P in VAR.items():
    y = render('F', T, build_params('F', P), f'asm_babylon2_{a}', os_=16)[:n]; y = np.pad(y, (0, n - len(y))) if len(y) < n else y
    g = T.rms / active_rms(y); C[a] = y * g; gains[a] = float(20 * np.log10(g)); sf.write(f'{BASE}/individual_renders/babylon2_{a}_matched.wav', fade(C[a]).astype(np.float32), SR, subtype='PCM_24')
ref = T.ref.copy(); pk = max(np.abs(v).max() for v in [ref, *C.values()]); trim = min(1.0, .891 / pk); ref = fade(ref * trim); C = {k: fade(v * trim) for k, v in C.items()}
rng = np.random.default_rng(SEED); base = ['Fb', 'F0', 'Fc', 'Fa']; ids = [int(i) for i in rng.permutation(2) + 1]; key = {}  # fixed non-monotone order, second file reversed; ids = [int(i) for i in rng.permutation(2) + 1]; key = {}
L = ['RawDub Blind Test 28', '', 'Two short files, same bass line (Way Down in Babylon), each with FIVE sounds on the same notes and timing, separated by one second of silence. The two files play the same four sounds in opposite orders.',
     'SOUND 1 OF EACH FILE IS THE ORIGINAL BASS (Demucs separation, it can have small artefacts). Do not judge it: it is the target. Compare sounds 2 to 5 with it.',
     'Nothing in the names, metadata or this guide tells which sound is which. Same level rule as before (average level of the sounding part); no limiter. Please keep the same listening level and the same headphones or speakers for both files, and tell me which.',
     'For each file: which of sounds 2 to 5 are closest to sound 1, which has the most weight, power and authority, which has the attack and the short staccato notes closest to sound 1, and which you like best as a bass. Group the ones that sound alike. Describe what you hear. "Equal" is a valid answer.', '']
for fid, order4 in zip(ids, (base, base[::-1])):
    order = ['ref'] + order4; parts = []; starts = []; pos = 0.0
    for c in order: v = ref if c == 'ref' else C[c]; starts.append(pos); parts += [v, np.zeros(SR)]; pos += len(v) / SR + 1
    sf.write(f'{OUT}/blind_test_28_{fid}.wav', np.concatenate(parts[:-1]).astype(np.float32), SR, subtype='PCM_24'); key[str(fid)] = dict(order=order, starts=[ts(t) for t in starts], dur=pos - 1)
for fid in sorted(key, key=int): L += [f'blind_test_28_{fid}.wav  ({key[fid]["dur"]:.0f} s)'] + [f'  Sound {i + 1}  {key[fid]["starts"][i]}' + ('   (original bass, target)' if i == 0 else '') for i in range(5)] + ['']
open(f'{OUT}/INDEX.txt', 'w').write('\n'.join(L)); json.dump(dict(seed=SEED, note='ref = Babylon Demucs stem 200-208 s; F variants of the babylon2 F fit', gains_dB=gains, trim=trim, files=key), open(KEY, 'w'), indent=1)
print(gains, trim, {f: key[f]['order'] for f in key})
