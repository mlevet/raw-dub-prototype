"""Tone range study: how far must the post low-pass (4th order, after the Sub Lock) go up to leave A's experimental / industrial territory untouched, with a fully open end?
States: A with the B-anchor parameters (gnarly), gallery Round / Rust / Rattle / Wreck (slider values of Source/InstrumentPreset.h) and a made-up extreme. Phrase 3 notes. Per cutoff: level change per band re the open render, residual (null) depth, spectral centroid shift. Local only."""
import os, sys, json, numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); sys.argv = sys.argv[:1]
from arch_fit import *
from arch_phrases import PhraseTarget
BASE = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison'); T = PhraseTarget(3); n = int(T.dur * SR); pB = {**json.load(open(f'{BASE}/measurements/fits/phrase3.json'))['B']['params'], 'pdW': 0.0, 'pdG': 0.0, 'lp_post_hz': 0.0}
for k in ('dec_db_s', 'rel_ms'): pB.setdefault(k, 0 if k == 'dec_db_s' else 160)
ROUND = dict(Weight=.216, Grit=.4)
S = {'gnarly (B anchor, no LP)': pB, 'Round': dict(ROUND), 'Rust': dict(ROUND, Metal=.6102, Fold=.198), 'Rattle': dict(ROUND, Metal=.6102, Fold=.198, Instability=.8239), 'Wreck': dict(ROUND, Metal=.8454, Fold=.466, Instability=1.0, MetalRatio=2.76), 'extreme (made up)': dict(Weight=.4, Grit=.9, Fold=.8, Metal=1.0, Instability=1.0, MetalRatio=2.76, Focus=.5)}
CUT = [100, 150, 200, 300, 400, 600, 800, 1200, 1600, 2400, 3200, 4800, 6400, 9600]
BANDS = [(20, 100), (100, 400), (400, 1000), (1000, 2500), (2500, 6000), (6000, 16000)]
db = lambda x: 10 * np.log10(x + 1e-20)
def bands(y):
    Y = np.abs(np.fft.rfft(y * np.hanning(len(y)))) ** 2; f = np.fft.rfftfreq(len(y), 1 / SR); return np.array([db(Y[(f >= a) & (f < b)].sum()) for a, b in BANDS]), float((f * Y).sum() / Y.sum())
res = {}
for name, p in S.items():
    P = {**p}; P.pop('lp_post_hz', None); op = render('A', T, build_params('A', P), 'tone_open', os_=16)[:n]; bo, co = bands(op); rows = {}
    for c in CUT:
        y = render('A', T, build_params('A', {**P, 'lp_post_hz': float(c)}), 'tone_c', os_=16)[:n]; b, ce = bands(y); resid = float(20 * np.log10(np.sqrt(np.mean((y - op) ** 2)) / np.sqrt(np.mean(op ** 2))))
        rows[c] = dict(band_change_db=(b - bo).tolist(), residual_db=resid, centroid_hz=ce, rms_change_db=float(20 * np.log10(np.sqrt(np.mean(y ** 2)) / np.sqrt(np.mean(op ** 2)))))
    res[name] = dict(open_bands_db=bo.tolist(), open_centroid_hz=co, cutoffs=rows)
    print('\n%s  (open: centroid %.0f Hz; bands %s dB)' % (name, co, ' '.join('%.0f' % v for v in bo)))
    print('  cutoff | band change dB (20-100, 100-400, 400-1k, 1k-2.5k, 2.5k-6k, 6k-16k) | residual dB | RMS change dB')
    for c, r in rows.items(): print('  %6d | %s | %6.1f | %+5.1f' % (c, ' '.join('%+6.1f' % v for v in r['band_change_db']), r['residual_db'], r['rms_change_db']))
json.dump(res, open(f'{BASE}/measurements/tone_range.json', 'w'), indent=1)
