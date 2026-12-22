"""Bass V3 step 3: engine D in production vs the frozen D anchor (D_truth_fascinating) and the lab fits.
Renders the anchor's own notes through the production BassVoice (RawDubBassParity, mode 'voice'), trims the lab's 1 s pre-roll, then:
  - prints the level (active RMS) against the frozen lab render and against engine A on the same notes (for the engine gain),
  - runs the anchor signature comparison (arch_anchor.check with the candidate).
usage: arch_d_production_check.py [gain]   (gain: linear factor applied to the production render before the comparison, default 1)"""
import os, sys, json, subprocess, numpy as np, soundfile as sf
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE); gain = float(sys.argv[1]) if len(sys.argv) > 1 else 1.0; sys.argv = sys.argv[:1]
import arch_anchor as AA
from arch_fit import SR
ROOT = os.path.abspath(os.path.join(HERE, '..', '..')); TOOL = ROOT + '/build/RawDubBassParity_artefacts/Release/RawDubBassParity'
SP = os.environ.get('SCRATCH', '/private/tmp/claude-501/s/778560057482/scratchpad') + '/dprod'; os.makedirs(SP, exist_ok=True)
PRE = 1.0
def d_rows(p):
    """lab D parameters -> production slider values (BassV2Mapping.h dCutoffHz etc.)"""
    return dict(Weight=float(np.log(p['cut'] / 50.0) / np.log(60.0)), Grit=p['famt'] / 3.0, Focus=1.0 - p['sawMix'], Fold=p.get('res', 0.0) / 0.8,
                Metal=(p['pw'] - 0.05) / 0.45, Instability=p['pwAmt'] / 0.3, Speed=p['fdec'], Decay=p['dec_db_s'], Release=p['rel_ms'])
def render(name, notes, dur, params, os_gate_fix=True):
    spec = dict(mode='voice', name=name, seconds=PRE + dur + 0.15, params=params,
                notes=[dict(t=n['t'], gate=n['gate'] - (0.003 if os_gate_fix else 0), freq=n['freq'], level=0.85, legato=n.get('legato', 0)) for n in notes])
    json.dump(spec, open(f'{SP}/{name}.json', 'w')); subprocess.run([TOOL, f'{SP}/{name}.json', SP, '44100'], check=True, capture_output=True)
    y = sf.read(f'{SP}/{name}.wav')[0]; return y[int(PRE * SR):]
def active_rms(y):
    act = np.abs(y) > 10 ** (-40 / 20) * np.abs(y).max(); return float(np.sqrt(np.mean(y[act] ** 2)))
if __name__ == '__main__':
    A = AA.anchors()['D_truth_fascinating']; n = A['n']; notes = A['notes']; dur = A['dur']
    rows = d_rows(A['params']); rows['Engine'] = 1.0
    yD = render('D_truth', notes, dur, rows)[:n]; yA = render('A_truth', notes, dur, dict(Engine=0.0))[:n]
    raw = AA.rd(f'{AA.ADIR}/audio/D_truth_fascinating_raw.wav')[:n]
    print('rows:', {k: round(v, 4) for k, v in rows.items()})
    print('active RMS dB: lab D anchor %.2f | production D (gain 1) %.2f | production A default %.2f' % (20 * np.log10(active_rms(raw)), 20 * np.log10(active_rms(yD)), 20 * np.log10(active_rms(yA))))
    print('  -> gain to equal A on these notes: x%.3f ; gain to equal the lab render: x%.3f' % (active_rms(yA) / active_rms(yD), active_rms(raw) / active_rms(yD)))
    c = yD * gain; sf.write(f'{SP}/D_truth_candidate.wav', c, SR)
    # shape match independent of level: normalised correlation of the 50 ms contours and of the waveforms
    k = min(len(raw), len(c)); a = raw[:k] / np.abs(raw).max(); b = c[:k] / np.abs(c).max(); print('waveform correlation with the frozen lab render: %.3f' % np.corrcoef(a, b)[0, 1])
    sys.argv = ['arch_anchor', 'check', f'D_truth_fascinating={SP}/D_truth_candidate.wav']; AA.argv = sys.argv[1:]
    AA.check(dict(a.split('=', 1) for a in AA.argv[1:]))
