"""Blind test 7: D with odd harmonics only vs D and C on octave dialogue. Experimental [X]."""
import os, sys, json, shutil
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from arch_fit import *
from arch_phrases import PhraseTarget
import soundfile as sf, arch_clarity as CL
BASE = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison'); FITS = f'{BASE}/measurements/fits'; SEED = 20270119; OUT = os.path.expanduser('~/Desktop/RawDub Blind Test 7')
def fade(y, ms=8):
    n = int(ms * 1e-3 * SR); y = y.copy(); r = np.linspace(0, 1, n); y[:n] *= r; y[-n:] *= r[::-1]; return y
def ts(s): return '%d:%05.2f' % (s // 60, s % 60)
def wr(p, y): os.makedirs(os.path.dirname(p), exist_ok=True); sf.write(p, y.astype(np.float32), SR, subtype='PCM_24')
T = PhraseTarget(4); n = int(T.dur * SR); PD = json.load(open(f'{FITS}/wide_phrase4_D.json'))['params']; PO = json.load(open(f'{FITS}/odd_phrase4_D.json'))['params']; PC = json.load(open(f'{FITS}/wide_phrase4_C.json'))['params']
V = {'D0': render('D', T, build_params('D', PD), 'o_D0', os_=16)[:n],
     'Dodd_same': render('D', T, build_params('D', dict(PD, sawMix=0.0, pw=0.5, pwAmt=0.0)), 'o_Ds', os_=16)[:n],   # same settings, square wave instead
     'Dodd_fit': render('D', T, build_params('D', PO), 'o_Df', os_=16)[:n],                                         # refitted with the odd oscillator
     'C': render('C', T, build_params('C', PC), 'o_C', os_=16)[:n]}
rms = {a: active_rms(y) for a, y in V.items()}; tgt = float(np.exp(np.mean(np.log(list(rms.values())))))
m = {a: V[a] * tgt / rms[a] for a in V}; pk = max(np.abs(v).max() for v in m.values()); trim = min(1.0, .891 / pk)
rng = np.random.default_rng(SEED); order = [str(x) for x in rng.permutation(list(V))]
shutil.rmtree(OUT, ignore_errors=True); os.makedirs(OUT); parts = []; starts = []; pos = 0.0
for a in order: v = fade(m[a] * trim); starts.append(pos); parts += [v, np.zeros(SR)]; pos += len(v) / SR + 1
wr(f'{OUT}/blind_test_7.wav', np.concatenate(parts[:-1]))
for a in V: wr(f'{BASE}/individual_renders/odd_test/phrase4_{a}_matched.wav', fade(m[a] * trim))
L = ['RawDub Blind Test 7', '', 'One file, four candidates on the same phrase (same notes and timing), separated by one second of silence.', 'Nothing in the name, metadata or this guide tells which candidate is which. Same level rule as before (average level of the sounding part); no limiter.',
     'Suggested verdict: for each candidate, is the melodic line clear (each note distinct) or blurred? Then rank them and say what you hear in the sound (weight, grain, character).', '', f'blind_test_7.wav  (octave dialogue, {pos - 1:.0f} s)'] + [f'  Candidate {i + 1}  {ts(t)}' for i, t in enumerate(starts)]
open(f'{OUT}/INDEX.txt', 'w').write('\n'.join(L))
json.dump(dict(seed=SEED, order=order, starts=[ts(t) for t in starts], what={'D0': 'D wide fit', 'Dodd_same': 'D settings with square oscillator (sawMix 0, pw .5, pwAmt 0)', 'Dodd_fit': 'D square oscillator refitted (sweep bounded)', 'C': 'C wide fit'}, trim=float(trim), gains_db={a: float(20 * np.log10(tgt / rms[a])) for a in V}), open(f'{BASE}/answer_key/blind_test_7_key.json', 'w'), indent=1)
print('gains', {a: round(20 * np.log10(tgt / rms[a]), 1) for a in V}, 'trim', round(trim, 2))
for a in V: mm = CL.measure(m[a] * trim); print(f'  {a:10} H2-H1 {mm["h2"]:6.1f}  H3-H1 {mm["h3"]:6.1f}  carry-over {mm["carry"]:6.1f}  other-f0 {mm["other"]:6.1f}  peak {20*np.log10(np.abs(m[a]*trim).max()):.1f} dBFS')
