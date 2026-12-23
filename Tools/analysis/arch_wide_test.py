"""Blind test 5: D, C, G (widened-bound refits, experimental [X]) on the five phrases, one file each, same notes, same level rule as test 3/4."""
import os, sys, json, shutil
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from arch_fit import *
from arch_phrases import PHR, PhraseTarget
import soundfile as sf
BASE = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison'); FITS = f'{BASE}/measurements/fits'; SEED = 20270105
OUT = os.path.expanduser('~/Desktop/RawDub Blind Test 5')
def fade(y, ms=8):
    n = int(ms * 1e-3 * SR); y = y.copy(); r = np.linspace(0, 1, n); y[:n] *= r; y[-n:] *= r[::-1]; return y
def ts(s): return '%d:%05.2f' % (s // 60, s % 60)
def wr(p, y): os.makedirs(os.path.dirname(p), exist_ok=True); sf.write(p, y.astype(np.float32), SR, subtype='PCM_24')
shutil.rmtree(OUT, ignore_errors=True); os.makedirs(OUT); key = {}
L = ['RawDub Blind Test 5', '', 'Five files, one phrase each. In every file three candidates play exactly the same notes and timing, separated by one second of silence.',
     'Nothing in the names, metadata or this guide tells which candidate is which. Same level-matching rule as the previous tests (average level of the sounding part); no limiter. Change the volume once for the whole file if needed.',
     'Suggested verdict per file: rank the three candidates (1st, 2nd, 3rd) and note what you hear (weight, clarity, articulation, character).', '']
for pid in (1, 2, 3, 4, 5):
    T = PhraseTarget(pid); n = int(T.dur * SR); ys = {}
    for a in 'DCG':
        f = json.load(open(f'{FITS}/wide_phrase{pid}_{a}.json'))
        ys[a] = render(a, T, build_params(a, f['params']), f'w5_{a}{pid}', os_=16)[:n]
    rms = {a: active_rms(y) for a, y in ys.items()}; tgt = float(np.exp(np.mean(np.log(list(rms.values())))))
    m = {a: ys[a] * tgt / rms[a] for a in ys}; pk = max(np.abs(v).max() for v in m.values()); trim = min(1.0, .891 / pk)
    rng = np.random.default_rng(SEED + pid); order = [str(x) for x in rng.permutation(['D', 'C', 'G'])]
    parts = []; starts = []; pos = 0.0
    for a in order: v = fade(m[a] * trim); starts.append(pos); parts += [v, np.zeros(SR)]; pos += len(v) / SR + 1
    name = f'blind_test_{pid}.wav'; wr(f'{OUT}/{name}', np.concatenate(parts[:-1]))
    for a in ys: wr(f'{BASE}/individual_renders/wide_test/phrase{pid}_{a}_matched.wav', fade(m[a] * trim)); wr(f'{BASE}/individual_renders/wide_test/phrase{pid}_{a}_raw.wav', ys[a])
    key[f'phrase{pid}'] = dict(seed=SEED + pid, order=order, starts=[ts(t) for t in starts], gains_db={a: float(20 * np.log10(tgt / rms[a])) for a in ys}, trim=float(trim), peaks_dbfs={a: float(20 * np.log10(np.abs(m[a] * trim).max())) for a in ys})
    L += [f'{name}  (phrase {pid}: {PHR[pid]["name"].replace("_", " ")}, {pos - 1:.0f} s)'] + [f'  Candidate {i + 1}  {ts(t)}' for i, t in enumerate(starts)] + ['']
    print(pid, {a: round(g, 1) for a, g in key[f'phrase{pid}']['gains_db'].items()}, 'trim', round(trim, 2), 'peaks', {a: round(v, 1) for a, v in key[f'phrase{pid}']['peaks_dbfs'].items()})
open(f'{OUT}/INDEX.txt', 'w').write('\n'.join(L)); json.dump(dict(seed_base=SEED, note='D, C, G refitted with widened bounds on phrase briefs', files=key), open(f'{BASE}/answer_key/blind_test_5_key.json', 'w'), indent=1)
