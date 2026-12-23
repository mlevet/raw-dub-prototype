"""Family 2, Nomadix: fit A, B, D, F (protocol 2) to the Nomadix bass stem, window from 230 s (clean, 10 notes). Transcription from bass_v2/E1/nomadix.json (unquantised times). Local only.   arch_truthg_run.py"""
import os, sys, json, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np, soundfile as sf
from scipy.signal import resample_poly
import arch_fit
from arch_fit import *
from ref5_lib import load
ROOT_ = os.path.expanduser('~/Music/RawDub Analysis'); W_ = f'{ROOT_}/bass_v2/references'; D_ = f'{W_}/analysis/nomadix'; os.makedirs(D_, exist_ok=True)
STEM = f'{ROOT_}/stems/nomadix'; NN = json.load(open(f'{ROOT_}/bass_v2/E1/nomadix.json'))['notes']; ss = .1; STEPS = 80
START = min(n['start'] for n in NN if n['start'] >= 230) - .02
notes = [dict(t=n['start'], dur=n['dur'], f0=n['f0'], f_peak=n['f0'], lvl=n['h1_db'] - 62.5, att_ms=None, slope_db_s=float('nan'), carry=False, legato=False, step=(n['start'] - START) / ss, resid_ms=0.0, len_steps=n['dur'] / ss) for n in NN if START <= n['start'] < START + STEPS * ss - .05 and n['dur'] > .08]
L = dict(key='nomadix', bpm=0, start=START, steps=STEPS, step_s=ss, notes=notes); json.dump(L, open(f'{D_}/literal_A.json', 'w'), indent=1)
def ref_excerpt_g(key, L):
    dur = L['steps'] * L['step_s']; out = {}
    for w in ('bass', 'drums'):
        y, s_ = sf.read(f'{STEM}/{w}.wav'); y = y.mean(1) if w == 'bass' else y; seg = y[int(START * s_):int((START + dur) * s_)]; out[w] = resample_poly(seg, 44100, s_, axis=0) if s_ != 44100 else seg
    out['orig'] = out['bass']      # no separate mix at hand: stem-reliability weights stay at 1
    return out, dur
arch_fit.ref_excerpt = ref_excerpt_g
OUTD = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison/measurements/fits')
def main(quick=True):
    T = Target('nomadix'); print('notes', len(T.notes), 'dur %.2f' % T.dur, 'ref samples', len(T.ref), flush=True); res = {}; t0 = time.time(); k = dict(n_rand=40 if quick else 70, nm_iters=60 if quick else 90)
    def rec(arch, p, tot, P): res[f'P2_{arch}'] = dict(params={a: float(b) for a, b in p.items()}, score=tot, parts=P); print(f'nomadix P2 {arch}: {tot:.2f} up_rel {P["up_rel_dB"]:+.1f} ladder {P["ladder"]:.1f} ltas {P["ltas"]:.1f} env {P["env"]:.1f} ({time.time()-t0:.0f}s)', flush=True); json.dump(res, open(f'{OUTD}/nomadix.json', 'w'), indent=1)
    pA, tA, PA = fit('A', T, 2, None, **k); rec('A', pA, tA, PA)
    pB, tB, PB = fit('B', T, 2, None, start=dict(pA, pdW=0.0, pdG=0.0, lp_post_hz=3000.0, dec_db_s=6.0, rel_ms=100.0), **k); rec('B', pB, tB, PB)
    for arch in 'DF':
        p, tot, P = fit(arch, T, 2, None, **k); rec(arch, p, tot, P)
    print('done %.0f s' % (time.time() - t0))
if __name__ == '__main__': main()
