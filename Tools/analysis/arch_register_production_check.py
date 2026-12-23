"""Bass V3, Register on A: the production BassVoice (engine A + Register Weight/Grit + Tone) against the frozen lab anchor B_elastic_legato (elastic legato, test 38/39: "tres beau facon Move You Run").
usage: arch_register_production_check.py [anchor name, default B_elastic_legato]
Renders the lab anchor (arch_fit.render, os 16) and the production voice (RawDubBassParity mode 'voice') on the same notes; prints correlation, level and the anchor-style signature differences."""
import os, sys, json, subprocess, numpy as np, soundfile as sf
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE); name = sys.argv[1] if len(sys.argv) > 1 else 'B_elastic_legato'; sys.argv = sys.argv[:1]
import arch_fit, arch_anchor as AA
from arch_fit import *
ROOT = os.path.abspath(os.path.join(HERE, '..', '..')); TOOL = ROOT + '/build/RawDubBassParity_artefacts/Release/RawDubBassParity'
SP = os.environ.get('SCRATCH', '/private/tmp/claude-501/s/778560057482/scratchpad') + '/regchk'; os.makedirs(SP, exist_ok=True); PRE = 1.0
a = AA.anchors()[name]; p = a['params']; notes = a['notes']; n = a['n']; T = a['T']
lab = render(a['arch'], T, build_params(a['arch'], dict(p)), 'regchk', os_=16)[:n]
toneU = 1.0 if not p.get('lp_post_hz') else float(np.log(p['lp_post_hz'] / 80.0) / np.log(12800.0 / 80.0) * 0.98)
rows = dict(Engine=0, Weight=p['Weight'], Grit=p['Grit'], Fold=p['Fold'], Focus=p['Focus'], Metal=p['Metal'], MetalRatio=p['MetalRatio'], RegisterWeight=p.get('pdW', 0.0), RegisterGrit=p.get('pdG', 0.0),
            Tone=toneU, Release=p.get('rel_ms', 100.0), Decay=p.get('dec_db_s', 0.0), Glide=p.get('Glide', p.get('glide', 0.0)), Settle=0, Drift=0)
GATE_TRIM = float(os.environ.get('GATE_TRIM', '0.0'))
spec = dict(mode='voice', name='prod', seconds=PRE + a['dur'] + .15, params={k: float(v) for k, v in rows.items()}, notes=[dict(t=q['t'], gate=q['gate'] - GATE_TRIM, freq=q['freq'], level=q.get('level', .85), legato=q.get('legato', 0)) for q in notes])
json.dump(spec, open(f'{SP}/prod.json', 'w')); subprocess.run([TOOL, f'{SP}/prod.json', SP, '44100'], check=True, capture_output=True)
prod = sf.read(f'{SP}/prod.wav')[0][int(PRE * SR):][:n]
act = lambda y: np.abs(y) > 10 ** (-40 / 20) * np.abs(y).max(); r = lambda y: float(np.sqrt(np.mean(y[act(y)] ** 2))); db = lambda x: 20 * np.log10(x)
print(name, 'Tone u %.4f' % toneU, 'rows', {k: round(float(v), 4) for k, v in rows.items()})
print('active RMS dB: lab %.2f | production %.2f | ratio lab/prod x%.3f' % (db(r(lab)), db(r(prod)), r(lab) / r(prod)))
k = min(len(lab), len(prod)); x = lab[:k]; y = prod[:k]
best = max(((np.corrcoef(x[200:-200], y[200 + s:len(y) - 200 + s])[0, 1], s) for s in range(-60, 61)), key=lambda t: t[0]) if k > 1000 else (np.nan, 0)
print('waveform correlation: %.4f at lag 0: %.4f' % (best[0], np.corrcoef(x, y)[0, 1]), '(best lag %d samples)' % best[1])
pm = prod * (r(lab) / r(prod)); sl = AA.signature(lab, notes, n); sp = AA.signature(pm, notes, n)
dl = np.array(sp['ladder_H2_H8']) - np.array(sl['ladder_H2_H8']); dt = np.array(sp['ltas_db']) - np.array(sl['ltas_db'])
print('signature (production level-matched to lab): ladder H2-H8 max |d| %.2f dB, LTAS max |d| %.2f dB, click %+.2f dB, <65Hz %+.2f dB' % (np.abs(dl).max(), np.abs(dt - dt.mean()).max(), sp['click_re_body'] - sl['click_re_body'], sp['low65'] - sl['low65']))
