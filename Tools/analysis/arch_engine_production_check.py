"""Bass V3 engine bank: a production engine against the lab engine with the same (reduced-refit) parameters, on the notes of a reference phrase.
usage: arch_engine_production_check.py <F|D|C|E> <truthg|prowling|tnt|babylon2|nomadix2|anchor2|anchor5|anchor1..5 for E> [gain]
Renders the lab engine (arch_fit.render, os 16) and the production BassVoice (RawDubBassParity mode 'voice') on the same notes, then prints the level ratio, the waveform
correlation and the anchor-style signature differences (harmonic ladder, long-term spectrum, click, crest)."""
import os, sys, json, importlib, subprocess, numpy as np, soundfile as sf
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE); eng, ref = sys.argv[1], sys.argv[2]; gain = float(sys.argv[3]) if len(sys.argv) > 3 else 1.0; sys.argv = sys.argv[:1]
if not ref.startswith('anchor'): importlib.import_module(f'arch_{ref}_run' if ref != 'truthg' else 'arch_truthg_run')
import arch_fit, arch_anchor as AA
from arch_phrases import PhraseTarget
from arch_fit import *
BASE = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison'); ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
TOOL = ROOT + '/build/RawDubBassParity_artefacts/Release/RawDubBassParity'; SP = os.environ.get('SCRATCH', '/private/tmp/claude-501/s/778560057482/scratchpad') + '/engchk'; os.makedirs(SP, exist_ok=True); PRE = 1.0
def rows_F(p): return dict(Engine=2, Weight=p['tilt'] / 40, Grit=(p['evenG'] + 30) / 36, Focus=p['hiDecay'] / 40, Fold=np.log(p['ro_hz'] / 100) / np.log(30), Metal=p['hiDelay'] / 200, Instability=p['ro_k'], Decay=p['dec_db_s'], Release=p['rel_ms'])
def rows_D(p): return dict(Engine=1, Weight=np.log(p['cut'] / 50) / np.log(60), Grit=p['famt'] / 3, Focus=1 - p['sawMix'], Fold=p['res'] / .8, Metal=(p['pw'] - .05) / .45, Instability=p['pwAmt'] / .3, Speed=p['fdec'], Decay=p['dec_db_s'], Release=p['rel_ms'])
def rows_C(p): return dict(Engine=3, Weight=np.log(p['cut'] / 50) / np.log(60), Grit=p['famt'] / 3, Focus=p['mixC'], Fold=p['res'] / .8, Metal=p['ktrack'] / 1.2, Speed=p['fdec'], Decay=p['dec_db_s'], Release=p['rel_ms'])
def rows_E(p): return dict(Engine=4, Weight=p['idx0'] / 8, Grit=p['idxS'] / 4, Focus=np.log(p['ratio'] / .5) / np.log(8), Fold=np.log(p['idxDec'] / 10) / np.log(60), Metal=p['idxKT'] / 1.2, Decay=p['dec_db_s'], Release=p['rel_ms'])
if eng == 'E':   # the lab's FM fits of the five phrases (fits/phraseN.json, key E), no refit
    pid = int(ref.replace('anchor', '')); red = json.load(open(f'{BASE}/measurements/fits/phrase{pid}.json'))['E']['params']; red = {k: v for k, v in red.items() if isinstance(v, (int, float))}
    T = PhraseTarget(pid); n = int(T.dur * SR); notes = T.notes
elif eng == 'C':   # the two illbient anchors (refs 'anchor2' / 'anchor5'): the frozen lab settings, no refit needed
    pid = int(ref.replace('anchor', '')); anc = json.load(open(ROOT + '/docs/architecture/anchors/anchors_settings.json'))['C_illbient_mech_roots' if pid == 2 else 'C_illbient_primitive']
    red = anc['params']; T = PhraseTarget(pid); n = int(T.dur * SR); notes = T.notes
else:
    red = json.load(open(f'{BASE}/measurements/fits/reduced_{ref}.json'))[eng]['params']; T = Target(ref); n = len(T.ref); notes = T.notes
if os.environ.get('NOGLIDE'): red['glide'] = 0; red['Glide'] = 0
lab = render(eng, T, build_params(eng, dict(red)), 'chk_' + eng, os_=16)[:n]
rows = dict(F=rows_F, D=rows_D, C=rows_C, E=rows_E)[eng](red); rows.update(Glide=0, Settle=0, Drift=0)
if eng == 'E': rows['Glide'] = red.get('Glide', 0)   # phrase 3's fit carries the 70 ms glide   # the lab has none of the frame's pitch behaviours
GATE_TRIM = float(os.environ.get('GATE_TRIM', '0.003'))   # production Length = gate - trim; a legato note starting exactly at the hold end is a retrigger there, not a legato
spec = dict(mode='voice', name='prod', seconds=PRE + T.dur + .15, params={k: float(v) for k, v in rows.items()}, notes=[dict(t=q['t'], gate=q['gate'] - GATE_TRIM, freq=q['freq'], level=.85, legato=q.get('legato', 0)) for q in notes])
json.dump(spec, open(f'{SP}/prod.json', 'w')); subprocess.run([TOOL, f'{SP}/prod.json', SP, '44100'], check=True, capture_output=True)
prod = sf.read(f'{SP}/prod.wav')[0][int(PRE * SR):][:n] * gain
act = lambda y: np.abs(y) > 10 ** (-40 / 20) * np.abs(y).max(); r = lambda y: float(np.sqrt(np.mean(y[act(y)] ** 2))); db = lambda x: 20 * np.log10(x)
print(f'{eng} {ref}: reduced params', {k: round(v, 3) for k, v in red.items()}); print('rows', {k: round(float(v), 4) for k, v in rows.items()})
print('active RMS dB: lab %.2f | production %.2f | ratio lab/prod x%.3f' % (db(r(lab)), db(r(prod)), r(lab) / r(prod)))
k = min(len(lab), len(prod)); a = lab[:k] / np.abs(lab).max(); b = prod[:k] / np.abs(prod).max(); print('waveform correlation (lab vs production): %.3f' % np.corrcoef(a, b)[0, 1])
pm = prod * (r(lab) / r(prod)); sl = AA.signature(lab, notes, n); sp = AA.signature(pm, notes, n)
dl = np.array(sp['ladder_H2_H8']) - np.array(sl['ladder_H2_H8']); dt = np.array(sp['ltas_db']) - np.array(sl['ltas_db'])
print('signature (production level-matched to lab): ladder H2-H8 max |d| %.1f dB, LTAS max |d| %.1f dB, click %+.1f dB, <65Hz %+.1f dB, crest %+.1f dB' % (np.abs(dl).max(), np.abs(dt - dt.mean()).max(), sp['click_re_body'] - sl['click_re_body'], sp['low65'] - sl['low65'], sp['crest_db'] - sl['crest_db'] if 'crest_db' in sl else float('nan')))
