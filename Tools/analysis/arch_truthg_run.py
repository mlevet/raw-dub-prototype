"""Family 2 redo: fit A, B, D, F (protocol 2) to the user's own Truth stem (~/Downloads/Truth_Dub_grave.wav = Demucs bass of truth at 34.35 s, high end cleaned). Transcription built from notes_full.json for that window. Local only.   arch_truthg_run.py"""
import os, sys, json, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np, soundfile as sf
from scipy.signal import resample_poly
import arch_fit
from arch_fit import *
from ref5_lib import load
W_ = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/references'); D_ = f'{W_}/analysis/truthg'; os.makedirs(D_, exist_ok=True)
GRAVE = os.path.expanduser('~/Downloads/Truth_Dub_grave.wav'); START = 34.350; STEPS = 76
base = json.load(open(f'{W_}/analysis/truth/literal_A.json')); ss = base['step_s']; N = json.load(open(f'{W_}/analysis/truth/notes_full.json'))['notes']
notes = []
for n in N:
    if START - .05 <= n['t'] < START + STEPS * ss - .05 and n['dur'] > .08:
        notes.append(dict(t=n['t'], dur=n['dur'], f0=n['f0'], f_peak=n['f0'], lvl=n['lvl'], att_ms=n.get('att_ms'), slope_db_s=float('nan'), carry=False, legato=False, step=round((n['t'] - START) / ss * 2) / 2, resid_ms=0.0, len_steps=n['dur'] / ss))
L = dict(key='truthg', bpm=base['bpm'], start=START, steps=STEPS, step_s=ss, notes=notes); json.dump(L, open(f'{D_}/literal_A.json', 'w'), indent=1)
def ref_excerpt_g(key, L):
    dur = L['steps'] * L['step_s']; out = {}; g, gs = sf.read(GRAVE); g = g if g.ndim == 1 else g.mean(1); g = resample_poly(g, 44100, gs) if gs != 44100 else g
    out['bass'] = g[:int(dur * 44100)]
    for w in ('drums', 'orig'):
        y, s_ = load('truth', w, mono=False); seg = y[int(START * s_):int((START + dur) * s_)]; out[w] = resample_poly(seg, 44100, s_, axis=0) if s_ != 44100 else seg
    return out, dur
arch_fit.ref_excerpt = ref_excerpt_g
OUTD = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison/measurements/fits')
def main(quick=True):
    T = Target('truthg'); print('notes', len(T.notes), 'dur %.2f' % T.dur, 'ref samples', len(T.ref), flush=True); res = {}; t0 = time.time(); k = dict(n_rand=40 if quick else 70, nm_iters=60 if quick else 90)
    def rec(arch, p, tot, P): res[f'P2_{arch}'] = dict(params={a: float(b) for a, b in p.items()}, score=tot, parts=P); print(f'truthg P2 {arch}: {tot:.2f} up_rel {P["up_rel_dB"]:+.1f} ladder {P["ladder"]:.1f} ltas {P["ltas"]:.1f} env {P["env"]:.1f} ({time.time()-t0:.0f}s)', flush=True); json.dump(res, open(f'{OUTD}/truthg.json', 'w'), indent=1)
    pA, tA, PA = fit('A', T, 2, None, **k); rec('A', pA, tA, PA)
    pB, tB, PB = fit('B', T, 2, None, start=dict(pA, pdW=0.0, pdG=0.0, lp_post_hz=3000.0, dec_db_s=6.0, rel_ms=100.0), **k); rec('B', pB, tB, PB)
    for arch in 'DF':
        p, tot, P = fit(arch, T, 2, None, **k); rec(arch, p, tot, P)
    print('done %.0f s' % (time.time() - t0))
if __name__ == '__main__': main()
