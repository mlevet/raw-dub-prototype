"""Family 2, Nomadix: fit A, B, D, F (protocol 2) to the Nomadix bass stem, window from 230 s (clean, 10 notes). Transcription from bass_v2/E1/kitachi_split.json (unquantised times). Local only.   arch_truthg_run.py"""
import os, sys, json, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np, soundfile as sf
from scipy.signal import resample_poly
import arch_fit
from arch_fit import *
from ref5_lib import load
ROOT_ = os.path.expanduser('~/Music/RawDub Analysis'); W_ = f'{ROOT_}/bass_v2/references'
REFWAV = f'{ROOT_}/stems/babylon/bass.wav'; STEPS = 80; ss = .1; START = 200.0
def ref_excerpt_g(key, L):
    dur = L['steps'] * L['step_s']; y, s_ = sf.read(REFWAV); y = y.mean(1); b = y[int(START * s_):int((START + dur) * s_)]; assert s_ == 44100
    return dict(bass=b, drums=b, orig=b), dur      # no separate mix: stem-reliability weights stay at 1
pass  # kitachi uses the standard excerpt
OUTD = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison/measurements/fits')
def main(quick=True):
    T = Target('kitachi'); print('notes', len(T.notes), 'dur %.2f' % T.dur, 'ref samples', len(T.ref), flush=True); res = {}; t0 = time.time(); k = dict(n_rand=40 if quick else 70, nm_iters=60 if quick else 90)
    def rec(arch, p, tot, P): res[f'P2_{arch}'] = dict(params={a: float(b) for a, b in p.items()}, score=tot, parts=P); print(f'kitachi P2 {arch}: {tot:.2f} up_rel {P["up_rel_dB"]:+.1f} ladder {P["ladder"]:.1f} ltas {P["ltas"]:.1f} env {P["env"]:.1f} ({time.time()-t0:.0f}s)', flush=True); json.dump(res, open(f'{OUTD}/kitachi_split.json', 'w'), indent=1)
    pA, tA, PA = fit('A', T, 2, None, **k); rec('A', pA, tA, PA)
    pB, tB, PB = fit('B', T, 2, None, start=dict(pA, pdW=0.0, pdG=0.0, lp_post_hz=3000.0, dec_db_s=6.0, rel_ms=100.0), **k); rec('B', pB, tB, PB)
    for arch in 'CF':
        p, tot, P = fit(arch, T, 2, None, **k); rec(arch, p, tot, P)
    print('done %.0f s' % (time.time() - t0))
if __name__ == '__main__': main()
