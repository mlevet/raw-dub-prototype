#!/usr/bin/env python3
"""Section map of a track: per block, stem levels, bass note statistics and spectral character.  ref5_sections.py KEY [--block 8]"""
import sys, os, json, argparse
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ref5_lib import *
import matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
ap = argparse.ArgumentParser(); ap.add_argument('key'); ap.add_argument('--block', type=float, default=8)
a = ap.parse_args()
N = json.load(open(f'{W}/analysis/{a.key}/notes_full.json'))['notes']
st = {k: load(a.key, k)[0] for k in ('bass', 'drums', 'other', 'vocals')}
sr = load(a.key, 'bass')[1]; T = len(st['bass']) / sr
rows = []
print('  t0   bass drums other vocal | notes  f0med  H2med H3med  lvl  dur')
for t in np.arange(0, T, a.block):
    sl = slice(int(t * sr), int(min(T, t + a.block) * sr))
    lv = {k: 20 * np.log10(np.sqrt(np.mean(st[k][sl] ** 2)) + 1e-9) for k in st}
    m = [n for n in N if t <= n['t'] < t + a.block and n['dur'] > .08]
    r = dict(t=t, **lv, n=len(m))
    if m: r.update(f0=np.median([n['f0'] for n in m]), h2=np.median([n['H'][1] for n in m]), h3=np.median([n['H'][2] for n in m]), lvl=np.mean([n['lvl'] for n in m]), dur=np.median([n['dur'] for n in m]) * 1000)
    rows.append(r)
    print('%5.0f %5.1f %5.1f %5.1f %5.1f | %3d  %s' % (t, lv['bass'], lv['drums'], lv['other'], lv['vocals'], len(m), ('%5.1f %5.1f %5.1f %5.1f %4.0f' % (r['f0'], r['h2'], r['h3'], r['lvl'], r['dur'])) if m else '-'))
json.dump(rows, open(f'{W}/analysis/{a.key}/sections.json', 'w'))
fig, ax = plt.subplots(3, 1, figsize=(15, 8), sharex=True)
t = [r['t'] for r in rows]
for k, c in (('bass', 'r'), ('drums', 'k'), ('other', 'g'), ('vocals', 'b')): ax[0].plot(t, [r[k] for r in rows], c, label=k)
ax[0].legend(ncol=4); ax[0].set_ylabel('stem level dBFS'); ax[0].set_title(f'{a.key}: section map ({a.block:.0f} s blocks)')
ax[1].plot(t, [r.get('f0', np.nan) for r in rows], 'o-'); ax[1].set_ylabel('median bass f0 Hz')
ax[2].plot(t, [r.get('h2', np.nan) for r in rows], 'o-', label='H2 re H1'); ax[2].plot(t, [r.get('h3', np.nan) for r in rows], 's-', label='H3 re H1'); ax[2].legend(); ax[2].set_ylabel('dB'); ax[2].set_xlabel('s')
plt.tight_layout(); plt.savefig(f'{W}/plots/{a.key}_sections.png', dpi=60)
