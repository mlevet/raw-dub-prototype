"""Test 41: Way Down In A Babylon (odd-led staccato; corrected timing of test 29, babylon2 fits). Stem first (target) then three sounds: A + Tone 130 Hz, A + Tone 250 Hz (A fit with Weight .7, Grit .1, Fold 0, the TNT-like odd-led setting), D fit. THREE files = a cyclic Latin square over the three candidates: each candidate appears once in each position 2, 3, 4; file numbers are shuffled. Local only."""
import os, sys, json, numpy as np, soundfile as sf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); sys.argv = sys.argv[:1]
import arch_babylon2_run
from arch_fit import *
BASE = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison'); SEED = 20270609
OUT = os.path.expanduser('~/Desktop/RawDub Blind Test 41'); KEY = f'{BASE}/answer_key/blind_test_41_key.json'; os.makedirs(OUT, exist_ok=True)
assert not os.path.exists(KEY), 'key 41 exists'
def ts(s): return '%d:%05.2f' % (s // 60, s % 60)
def fade(y, ms=8):
    n = int(ms * 1e-3 * SR); y = y.copy(); r = np.linspace(0, 1, n); y[:n] *= r; y[-n:] *= r[::-1]; return y
fits = json.load(open(f'{BASE}/measurements/fits/babylon2.json')); T = Target('babylon2'); n = len(T.ref); pa = {**fits['P2_A']['params'], 'Weight': .7, 'Grit': .1, 'Fold': 0.}
V = {'A130': ('A', {**pa, 'lp_post_hz': 130.0}), 'A250': ('A', {**pa, 'lp_post_hz': 250.0}), 'D': ('D', fits['P2_D']['params'])}; C = {}; gains = {}
for c, (arch, p) in V.items():
    y = render(arch, T, build_params(arch, p), f'asm41_{c}', os_=16)[:n]; y = np.pad(y, (0, n - len(y))) if len(y) < n else y; g = T.rms / active_rms(y); C[c] = y * g; gains[c] = float(20 * np.log10(g))
    sf.write(f'{BASE}/individual_renders/babylon2_{c}41_matched.wav', fade(C[c]).astype(np.float32), SR, subtype='PCM_24')
trim = min(1.0, .891 / max(np.abs(v).max() for v in [T.ref, *C.values()])); rng = np.random.default_rng(SEED); base = [str(x) for x in rng.permutation(list(V))]; ids = [int(i) for i in rng.permutation(3) + 1]; key = {}
for r, fid in enumerate(ids):
    order = ['ref'] + base[r:] + base[:r]; parts = []; starts = []; pos = 0.0
    for c in order: v = fade((T.ref if c == 'ref' else C[c]) * trim); starts.append(pos); parts += [v, np.zeros(SR)]; pos += len(v) / SR + 1
    sf.write(f'{OUT}/blind_test_41_{fid}.wav', np.concatenate(parts[:-1]).astype(np.float32), SR, subtype='PCM_24'); key[str(fid)] = dict(order=order, starts=[ts(t) for t in starts], dur=pos - 1)
L = ['RawDub Blind Test 41', '', 'Three short files of the same bass line (Way Down In A Babylon). In EVERY file, sound 1 IS THE ORIGINAL BASS (your own extraction): it is the target, do not judge it. Sounds 2 to 4 are three synthesised sounds on the same notes and timing, one second of silence between sounds. The three files contain the same three sounds, in different orders (each sound appears once in each position).',
     'Nothing in the names, metadata or this guide tells which sound is which. Same level rule as before; no limiter. Same headphones as tests 39 and 40 please.',
     'For each file: which of sounds 2 to 4 is closest to sound 1 (weight, body, and above all the short staccato attacks)? Is one clicky, dull or too low? Equal is a valid answer.', '']
for fid in sorted(key, key=int): L += [f'blind_test_41_{fid}.wav  ({key[fid]["dur"]:.0f} s)'] + [f'  Sound {i + 1}  {key[fid]["starts"][i]}' + ('   (original bass, target)' if i == 0 else '') for i in range(4)] + ['']
open(f'{OUT}/INDEX.txt', 'w').write('\n'.join(L)); json.dump(dict(seed=SEED, note='A130/A250 = babylon2 P2_A with Weight .7 Grit .1 Fold 0 + post low-pass; D = babylon2 P2_D; cyclic Latin square', variants={c: dict(arch=a, params=p) for c, (a, p) in V.items()}, gains_dB=gains, trim=trim, files=key), open(KEY, 'w'), indent=1, default=float)
print('built', sorted(key), gains)
