"""Test 37: Truth (truthg) and Prowling Lion. Reference stem + A (old fit) + A2 (A re-ranged: Weight/Grit/Fold from the D2 part 2 grid, other controls from the fit) + F (fit). Two files (one per reference), 3 candidates in random order after the reference. Local only."""
import os, sys, json, numpy as np, soundfile as sf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); sys.argv = sys.argv[:1]
from arch_fit import *
BASE = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison'); SEED = 20270605
OUT = os.path.expanduser('~/Desktop/RawDub Blind Test 37'); KEY = f'{BASE}/answer_key/blind_test_37_key.json'; os.makedirs(OUT, exist_ok=True)
assert not os.path.exists(KEY), 'key 37 exists'
def ts(s): return '%d:%05.2f' % (s // 60, s % 60)
def fade(y, ms=8):
    n = int(ms * 1e-3 * SR); y = y.copy(); r = np.linspace(0, 1, n); y[:n] *= r; y[-n:] *= r[::-1]; return y
NEW = {'truthg': dict(Weight=.5, Grit=.2, Fold=0.), 'prowling': dict(Weight=.4, Grit=.4, Fold=.2)}
rng = np.random.default_rng(SEED); key = {}; gains = {}; L = ['RawDub Blind Test 37', '', 'Two short files. Each starts with the ORIGINAL BASS (sound 1, the target, do not judge it), then three sounds on the same notes and timing, separated by one second of silence.',
  'Nothing in the names, metadata or this guide tells which sound is which. Same level rule as before (average level of the sounding part); no limiter. Same headphones or speakers for both files please, and tell me which.',
  'One question per file: which of sounds 2 to 4 is closest to sound 1 (weight, body and attack together)? Equal is a valid answer; a few words on what differs are welcome.', '']
for fid, k in ((1, 'truthg'), (2, 'prowling')):
    if k == 'truthg': import arch_truthg_run
    else: import arch_prowling_run
    T = Target(k); n = len(T.ref); fits = json.load(open(f'{BASE}/measurements/fits/{k}.json')); pa = fits['P2_A']['params']; C = {}; gains[k] = {}
    for c, (arch, p) in dict(A=('A', pa), N=('A', {**pa, **NEW[k]}), F=('F', fits['P2_F']['params'])).items():
        y = render(arch, T, build_params(arch, p), f'asm37_{k}_{c}', os_=16)[:n]; y = np.pad(y, (0, n - len(y))) if len(y) < n else y
        g = T.rms / active_rms(y); C[c] = y * g; gains[k][c] = float(20 * np.log10(g)); sf.write(f'{BASE}/individual_renders/{k}_{c}37_matched.wav', fade(C[c]).astype(np.float32), SR, subtype='PCM_24')
    pk = max(np.abs(v).max() for v in [T.ref, *C.values()]); trim = min(1.0, .891 / pk)
    order = ['ref'] + [str(x) for x in rng.permutation(list('ANF'))]; parts = []; starts = []; pos = 0.0
    for c in order: v = fade((T.ref if c == 'ref' else C[c]) * trim); starts.append(pos); parts += [v, np.zeros(SR)]; pos += len(v) / SR + 1
    sf.write(f'{OUT}/blind_test_37_{fid}.wav', np.concatenate(parts[:-1]).astype(np.float32), SR, subtype='PCM_24'); key[str(fid)] = dict(ref=k, order=order, starts=[ts(t) for t in starts], dur=pos - 1, trim=trim)
for fid in key: L += [f'blind_test_37_{fid}.wav  ({key[fid]["dur"]:.0f} s)'] + [f'  Sound {i + 1}  {key[fid]["starts"][i]}' + ('   (original bass, target)' if i == 0 else '') for i in range(4)] + ['']
open(f'{OUT}/INDEX.txt', 'w').write('\n'.join(L)); json.dump(dict(seed=SEED, note='A=old fit, N=A re-ranged (NEW dict), F=fit; D2 part 2', new=NEW, gains_dB=gains, files=key), open(KEY, 'w'), indent=1)
print(gains)  # order not printed: blind
