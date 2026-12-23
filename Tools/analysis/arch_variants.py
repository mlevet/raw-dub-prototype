"""Blind test 6: single-change variants of D on 'octave dialogue' (widened-bound fit), plus C as the 'net' anchor. Experimental [X]."""
import os, sys, json, shutil
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from arch_fit import *
from arch_phrases import PHR, PhraseTarget, phrase_params
from scipy.signal import butter, sosfilt
import soundfile as sf
import arch_net as NET
BASE = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison'); FITS = f'{BASE}/measurements/fits'; SEED = 20270112
OUT = os.path.expanduser('~/Desktop/RawDub Blind Test 6')
def fade(y, ms=8):
    n = int(ms * 1e-3 * SR); y = y.copy(); r = np.linspace(0, 1, n); y[:n] *= r; y[-n:] *= r[::-1]; return y
def ts(s): return '%d:%05.2f' % (s // 60, s % 60)
def wr(p, y): os.makedirs(os.path.dirname(p), exist_ok=True); sf.write(p, y.astype(np.float32), SR, subtype='PCM_24')
pid = 4; T = PhraseTarget(pid); n = int(T.dur * SR)
PD = json.load(open(f'{FITS}/wide_phrase4_D.json'))['params']; PC = json.load(open(f'{FITS}/wide_phrase4_C.json'))['params']
print('brief env', phrase_params(pid, 'D'), 'D rel/dec in fit', PD.get('rel_ms'), PD.get('dec_db_s'), 'atk', PD.get('atk_ms'))
def shelf(y, fc=400, g_db=-9):
    lo = sosfilt(butter(2, fc, 'low', fs=SR, output='sos'), y); return lo + 10 ** (g_db / 20) * (y - lo)
V = {}
V['D0'] = render('D', T, build_params('D', PD), 'v_D0', os_=16)[:n]
V['D1'] = shelf(V['D0'])                                                                                    # steady upper harmonics -9 dB above 400 Hz
V['D2'] = render('D', T, build_params('D', dict(PD, rel_ms=min(PD.get('rel_ms', 100), 40))), 'v_D2', os_=16)[:n]  # short release
V['D3'] = render('D', T, build_params('D', dict(PD, famt=2.0, fdec=25.0, res=max(PD['res'], .5))), 'v_D3', os_=16)[:n]  # resonant ping at the attack
V['D4'] = shelf(render('D', T, build_params('D', dict(PD, rel_ms=min(PD.get('rel_ms', 100), 40), famt=2.0, fdec=25.0, res=max(PD['res'], .5))), 'v_D4', os_=16)[:n])
V['C'] = render('C', T, build_params('C', PC), 'v_C', os_=16)[:n]
rms = {a: active_rms(y) for a, y in V.items()}; tgt = float(np.exp(np.mean(np.log(list(rms.values())))))
m = {a: V[a] * tgt / rms[a] for a in V}; pk = max(np.abs(v).max() for v in m.values()); trim = min(1.0, .891 / pk)
rng = np.random.default_rng(SEED); order = [str(x) for x in rng.permutation(list(V))]
shutil.rmtree(OUT, ignore_errors=True); os.makedirs(OUT); parts = []; starts = []; pos = 0.0
for a in order: v = fade(m[a] * trim); starts.append(pos); parts += [v, np.zeros(SR)]; pos += len(v) / SR + 1
wr(f'{OUT}/blind_test_6.wav', np.concatenate(parts[:-1]))
for a in V: wr(f'{BASE}/individual_renders/variants_test/phrase4_{a}_matched.wav', fade(m[a] * trim))
L = ['RawDub Blind Test 6', '', 'One file, six candidates on the same phrase (same notes and timing), separated by one second of silence.', 'Nothing in the name, metadata or this guide tells which candidate is which. Same level rule as before (average level of the sounding part); no limiter.',
     'Suggested verdict: for each candidate say whether it is "net" or "baveux" (and where: attack, middle or end of the note), then rank them.', '', f'blind_test_6.wav  (octave dialogue, {pos - 1:.0f} s)'] + [f'  Candidate {i + 1}  {ts(t)}' for i, t in enumerate(starts)]
open(f'{OUT}/INDEX.txt', 'w').write('\n'.join(L))
info = {'D0': 'D fitted (wide bounds), unchanged', 'D1': 'D0 with -9 dB shelf above 400 Hz (steady upper harmonics)', 'D2': 'D0 with release 40 ms', 'D3': 'D0 with filter ping famt 2 oct, fdec 25 ms, res>=0.5',
        'D4': 'D2+D3 params then the -9 dB shelf', 'C': 'C fitted (wide bounds)'}
json.dump(dict(seed=SEED, order=order, starts=[ts(t) for t in starts], what=info, trim=float(trim), gains_db={a: float(20 * np.log10(tgt / rms[a])) for a in V}), open(f'{BASE}/answer_key/blind_test_6_key.json', 'w'), indent=1)
print('gains', {a: round(20 * np.log10(tgt / rms[a]), 1) for a in V}, 'trim', round(trim, 2))
print('measured (matched files, hidden from user):')
for a in V:
    mm = NET.metrics(m[a] * trim, T); print(f'  {a}: tail40 {mm["tail40_dB"]:.1f}  upper(steady) {mm["upper_dB"]:.1f}  overshoot {mm["overshoot_dB"]:.1f}  rise {mm["rise_ms"]:.0f} ms  crest {mm["crest_dB"]:.1f}')
