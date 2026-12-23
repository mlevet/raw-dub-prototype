#!/usr/bin/env python3
"""Nearest RawDub engine renders (Versatility coverage set, held F1) to the measured steady ladder of each reference note family."""
import sys, os, json, glob
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ref5_lib import *
ROOT = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/Versatility')
rows = []
for f in glob.glob(ROOT + '/explore/coverage*.json'): rows += json.load(open(f))
H = np.array([r['H'] for r in rows])
def target(key, fgroup=None, tmin=0, tmax=1e9, dmin=.2):
    N = json.load(open(f'{W}/analysis/{key}/notes_full.json'))['notes']
    ns = [n for n in N if n['dur'] >= dmin and tmin <= n['t'] < tmax]
    if fgroup: ns = [n for n in ns if abs(np.log2(n['f0'] / fgroup)) < .04]
    Hm = np.median([n['H'] for n in ns], 0)
    return Hm, len(ns)
if __name__ == '__main__':
    key = sys.argv[1]; fg = float(sys.argv[2]); t0 = float(sys.argv[3]); t1 = float(sys.argv[4])
    Hm, n = target(key, fg, t0, t1)
    print(f'{key} {fg} Hz, {n} notes: ladder H2..H8 = {np.round(Hm[1:8], 1)}')
    tg = np.maximum(Hm[1:8], -60)
    err = np.sqrt(((np.maximum(H[:, 1:8], -60) - tg) ** 2).mean(1))
    for i in np.argsort(err)[:3]:
        p = {k: round(v, 3) for k, v in rows[i]['params'].items() if k != 'Length'}
        print(f'   err {err[i]:.1f} dB  H2..H8 {np.round(H[i,1:8],0)}  {p}')
