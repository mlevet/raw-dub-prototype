"""Truth Dub fitting discrepancy: reproduce, locate the cause, compare criteria. Writes measurements/truth_diagnosis.json"""
import os, sys, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from arch_fit import *
from lab_register import ladders
import soundfile as sf
BASE = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison')
T = Target('truth'); out = {}
# 1) independent re-measurement of the comparison WAV delivered in the Desktop review package (sections 0..5)
c, _ = sf.read(os.path.expanduser('~/Desktop/RawDub Listening Review/truth_comparison.wav')); secs = [(0, 7.85), (8.85, 15.7), (16.7, 23.55), (24.55, 31.4), (32.4, 39.25), (40.25, 47.1)]
out['review_package'] = {n: float(band(c[int(a * SR):int(b * SR)], 250, 1000) - band(c[int(a * SR):int(b * SR)], 25, 65)) for n, (a, b) in zip(['reference', 'v1', 'v2', 'v3', 'v4', 'v5'], secs)}
# 2) ablation of the old timbre
def ev(P):
    y = render('A', T, P, 'td'); n = len(T.ref); y = y[:n] * T.rms / active_rms(y[:n]); tot, Pt = T.score(y, True)
    lad = ladders(y, T.nw); ref = ladders(T.ref, T.nw); d = np.array([a - b for a, b in zip(lad, ref) if a is not None and b is not None])
    return dict(up_rel_db=Pt['up_rel_dB'], old_criterion_H2_H5_rms=float(np.sqrt(np.mean(d ** 2))), new_total=tot, ltas=Pt['ltas'], ladder=Pt['ladder'])
old = dict(Weight=.421, Grit=.446, Fold=.173, Focus=0, Metal=0, MetalRatio=4.0)
out['ablation'] = {'old fit (Fold .173, MetalRatio 4)': ev(old), 'old with Fold 0': ev(dict(old, Fold=0)), 'old with MetalRatio 1.0': ev(dict(old, MetalRatio=1.0))}
f = json.load(open(f'{BASE}/measurements/fits/truth.json')); out['new_fit_A'] = dict(params=f['P2_A']['params'], **ev(f['P2_A']['params']))
out['reference'] = dict(up_rel_db=float(T.rel_up), stem_vs_mix_harmonic_weights=T.hw.tolist())
# 3) reference stem vs original mix in 250-1000 Hz (upper bound: the mix contains other instruments)
out['reference']['orig_mix_up_rel_db'] = float(band(T.orig, 250, 1000) - band(T.orig, 25, 65))
json.dump(out, open(f'{BASE}/measurements/truth_diagnosis.json', 'w'), indent=1); print(json.dumps(out, indent=1))
