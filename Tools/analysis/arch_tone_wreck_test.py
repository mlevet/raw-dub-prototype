"""Test 42: Tone range on A's experimental / industrial territory. Gallery sound Wreck (Source/InstrumentPreset.h slider values: Metal .8454, Fold .466, Instability 1, MetalRatio 2.76) on the elastic-legato notes, post low-pass at Open, 6400, 3200, 1600, 800, 400 Hz. No reference. Two files, reverse orders. Level: geometric mean of the active RMS values. Local only."""
import os, sys, json, numpy as np, soundfile as sf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); sys.argv = sys.argv[:1]
from arch_fit import *
from arch_phrases import PhraseTarget
BASE = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison'); SEED = 20270610
OUT = os.path.expanduser('~/Desktop/RawDub Blind Test 42'); KEY = f'{BASE}/answer_key/blind_test_42_key.json'; os.makedirs(OUT, exist_ok=True)
assert not os.path.exists(KEY), 'key 42 exists'
def ts(s): return '%d:%05.2f' % (s // 60, s % 60)
def fade(y, ms=8):
    n = int(ms * 1e-3 * SR); y = y.copy(); r = np.linspace(0, 1, n); y[:n] *= r; y[-n:] *= r[::-1]; return y
T = PhraseTarget(3); n = int(T.dur * SR); W = dict(Weight=.216, Grit=.4, Metal=.8454, Fold=.466, Instability=1.0, MetalRatio=2.76, dec_db_s=0, rel_ms=160, glide=70, Glide=70)
V = {'open': {**W}, **{f'T{c}': {**W, 'lp_post_hz': float(c)} for c in (6400, 3200, 1600, 800, 400)}}; raw = {}; rms = {}
for c, p in V.items():
    y = render('A', T, build_params('A', p), f'asm42_{c}', os_=16)[:n]; raw[c] = np.pad(y, (0, n - len(y))) if len(y) < n else y; rms[c] = active_rms(raw[c])
tgt = float(np.exp(np.mean(np.log(list(rms.values()))))); mt = {c: raw[c] * tgt / rms[c] for c in V}; trim = min(1.0, .891 / max(np.abs(v).max() for v in mt.values()))
rng = np.random.default_rng(SEED); base = [str(x) for x in rng.permutation(list(V))]; ids = [int(i) for i in rng.permutation(2) + 1]; key = {}
for fid, order in zip(ids, (base, base[::-1])):
    parts = []; starts = []; pos = 0.0
    for c in order: v = fade(mt[c] * trim); starts.append(pos); parts += [v, np.zeros(SR)]; pos += len(v) / SR + 1
    sf.write(f'{OUT}/blind_test_42_{fid}.wav', np.concatenate(parts[:-1]).astype(np.float32), SR, subtype='PCM_24'); key[str(fid)] = dict(order=order, starts=[ts(t) for t in starts], dur=pos - 1)
L = ['RawDub Blind Test 42', '', 'Two files with the same bass phrase, each with SIX sounds of an experimental / industrial bass (the destroyed end of the instrument) that differ only by a low-pass that darkens the top end to different degrees. The two files play the same six sounds in opposite orders.',
     'THERE IS NO REFERENCE AND NO TARGET: sound 1 is just one of the six. Same level rule as before (average level of the sounding part); no limiter. Same headphones as tests 39-41 please.',
     'For each file: put the sounds in order from the most open/destroyed to the most closed. Which steps are musically useful, which two are too close to be worth separate positions, and which one is your favourite as an experimental/industrial colour? Does the most open one feel different in kind from the others? "Equal" is a valid answer.', '']
for fid in sorted(key, key=int): L += [f'blind_test_42_{fid}.wav  ({key[fid]["dur"]:.0f} s, no reference)'] + [f'  Sound {i + 1}  {key[fid]["starts"][i]}' for i in range(6)] + ['']
open(f'{OUT}/INDEX.txt', 'w').write('\n'.join(L)); json.dump(dict(seed=SEED, note='Wreck on phrase-3 notes; open = no low-pass; T<c> = post low-pass at c Hz', variants=V, trim=trim, target_rms=tgt, files=key), open(KEY, 'w'), indent=1, default=float)
print('built', sorted(key))
