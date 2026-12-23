import os, sys, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from arch_fit import *
from arch_phrases import PhraseTarget
BASE = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison'); FITS = f'{BASE}/measurements/fits'
for pid in (4, 2, 3, 5, 1):
    T = PhraseTarget(pid); n = int(T.dur * SR); print(f'phrase {pid}')
    for a in 'DCG':
        P = json.load(open(f'{FITS}/wide_phrase{pid}_{a}.json'))['params']; q = build_params(a, P)
        y16 = render(a, T, q, f'n2_{a}{pid}_16', os_=16)[:n]; y32 = render(a, T, q, f'n2_{a}{pid}_32', os_=32)[:n]
        act = np.abs(y32) > 10 ** (-40 / 20) * np.abs(y32).max(); r = y16 - y32
        alias = 20 * np.log10(np.sqrt(np.mean(r[act] ** 2)) / np.sqrt(np.mean(y32[act] ** 2)) + 1e-12)
        F = np.fft.rfft(y32 * np.hanning(n)); f = np.fft.rfftfreq(n, 1 / SR); S = np.abs(F) ** 2
        tot = S[(f > 20) & (f < 4000)].sum(); sub = S[(f > 12) & (f < 28)].sum(); hi = S[(f > 500) & (f < 4000)].sum(); lo = S[(f > 28) & (f < 100)].sum()
        print(f'  {a} alias {alias:6.1f} dB | 12-28 Hz re 28-100 Hz {10*np.log10(sub/lo+1e-12):6.1f} | 500-4k re 28-100 {10*np.log10(hi/lo+1e-12):6.1f} | ' + ' '.join(f'{k}={v:.2f}' for k, v in P.items() if k in ('cut', 'ktrack', 'res', 'famt', 'fdec', 'mixC', 'sawMix', 'pw', 'pwAmt', 'layDb', 'layMix', 'hpRatio', 'lay_dec')))
