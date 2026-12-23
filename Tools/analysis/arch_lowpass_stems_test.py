"""Test 40: A + post low-pass (130 and 190.9 Hz) against F and D on stems. One file per reference: stem first (target), then four sounds in random order: A130, A190 (A fit with Weight/Grit/Fold from the D2 grid + low-pass), F fit, D fit.
usage: arch_lowpass_stems_test.py truthg|tnt|prowling   (one reference per process: each run module patches the stem loader);  arch_lowpass_stems_test.py index   (INDEX.txt). Local only."""
import os, sys, json, numpy as np, soundfile as sf, importlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); mode = sys.argv[1]; sys.argv = sys.argv[:1]
BASE = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison'); OUT = os.path.expanduser('~/Desktop/RawDub Blind Test 40'); AK = f'{BASE}/answer_key'; os.makedirs(OUT, exist_ok=True)
FILES = {'truthg': 1, 'tnt': 2, 'prowling': 3}
def ts(s): return '%d:%05.2f' % (s // 60, s % 60)
if mode == 'index':
    key = {r: json.load(open(f'{AK}/blind_test_40_{r}_key.json')) for r in FILES}; L = ['RawDub Blind Test 40', '', 'Three short files, one bass line each (Truth, TNT Roots, Prowling Lion). In EVERY file, sound 1 IS THE ORIGINAL BASS (your own extraction): it is the target, do not judge it. Sounds 2 to 5 are four synthesised sounds on the same notes and timing, one second of silence between sounds.',
        'Nothing in the names, metadata or this guide tells which sound is which. Same level rule as before (average level of the sounding part); no limiter. Same headphones as test 39 please (and tell me if not).',
        'For each file: which of sounds 2 to 5 is closest to sound 1 (weight, body and attack together)? Is any of them clicky ("claque") or too dark? Equal is a valid answer.', '']
    for r, n in FILES.items(): L += [f'blind_test_40_{n}.wav  ({key[r]["dur"]:.0f} s)'] + [f'  Sound {i + 1}  {key[r]["starts"][i]}' + ('   (original bass, target)' if i == 0 else '') for i in range(5)] + ['']
    open(f'{OUT}/INDEX.txt', 'w').write('\n'.join(L)); print('index written'); sys.exit()
ref = mode; importlib.import_module(f'arch_{ref}_run')
from arch_fit import *
KEYF = f'{AK}/blind_test_40_{ref}_key.json'; assert not os.path.exists(KEYF), 'key exists'
def fade(y, ms=8):
    n = int(ms * 1e-3 * SR); y = y.copy(); r = np.linspace(0, 1, n); y[:n] *= r; y[-n:] *= r[::-1]; return y
GRID = {'truthg': dict(Weight=.5, Grit=.2, Fold=0.), 'prowling': dict(Weight=.4, Grit=.4, Fold=.2), 'tnt': dict(Weight=.7, Grit=.1, Fold=0.)}
fits = json.load(open(f'{BASE}/measurements/fits/{ref}.json')); T = Target(ref); n = len(T.ref); pa = {**fits['P2_A']['params'], **GRID[ref]}
V = {'A130': ('A', {**pa, 'lp_post_hz': 130.0}), 'A190': ('A', {**pa, 'lp_post_hz': 190.9}), 'F': ('F', fits['P2_F']['params']), 'D': ('D', fits['P2_D']['params'])}; C = {}; gains = {}
for c, (arch, p) in V.items():
    y = render(arch, T, build_params(arch, p), f'asm40_{ref}_{c}', os_=16)[:n]; y = np.pad(y, (0, n - len(y))) if len(y) < n else y; g = T.rms / active_rms(y); C[c] = y * g; gains[c] = float(20 * np.log10(g))
    sf.write(f'{BASE}/individual_renders/{ref}_{c}40_matched.wav', fade(C[c]).astype(np.float32), SR, subtype='PCM_24')
trim = min(1.0, .891 / max(np.abs(v).max() for v in [T.ref, *C.values()])); rng = np.random.default_rng(20270608 + FILES[ref]); order = ['ref'] + [str(x) for x in rng.permutation(list(V))]
parts = []; starts = []; pos = 0.0
for c in order: v = fade((T.ref if c == 'ref' else C[c]) * trim); starts.append(pos); parts += [v, np.zeros(SR)]; pos += len(v) / SR + 1
sf.write(f'{OUT}/blind_test_40_{FILES[ref]}.wav', np.concatenate(parts[:-1]).astype(np.float32), SR, subtype='PCM_24')
json.dump(dict(ref=ref, order=order, starts=[ts(t) for t in starts], dur=pos - 1, variants={c: dict(arch=a, params=p) for c, (a, p) in V.items()}, gains_dB=gains, trim=trim, note='A130/A190 = A fit with Weight/Grit/Fold from D2 grid + post low-pass 130 / 190.9 Hz'), open(KEYF, 'w'), indent=1, default=float)
print(ref, 'built', gains)
