#!/usr/bin/env python3
"""Cross-track comparison figure + table (ladders of the main pitches, duty cycle, pitch range, harmonic ladder vs pitch)."""
import sys, os, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ref5_lib import *
import matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
SEL = {'truth': (60, 200, [42.5, 38.0, 86.4]), 'heights': (60, 200, [46.4, 92.7]), 'warming': (60, 300, [66.4, 78.6, 58.8]),
       'kitachi': (100, 200, [41.2, 55.0]), 'highrise': (40, 100, [59.4, 56.1, 37.3, 74.6])}
fig, ax = plt.subplots(1, 2, figsize=(15, 6))
print('track      pitch   n   H2    H3    H4    H5    H6    H7    H8   (dB re H1, stem, steady part of notes >= 200 ms)')
for k, (t0, t1, fs) in SEL.items():
    N = [n for n in json.load(open(f'{W}/analysis/{k}/notes_full.json'))['notes'] if t0 <= n['t'] < t1 and n['dur'] >= .2]
    for f in fs:
        ns = [n for n in N if abs(np.log2(n['f0'] / f)) < .04]
        if len(ns) < 5: continue
        H = np.median([n['H'] for n in ns], 0)
        print('%-9s %6.1f %4d ' % (k, f, len(ns)) + ' '.join('%5.1f' % x for x in H[1:8]))
        ax[0].plot(range(1, 9), np.maximum(H, -80), 'o-', label=f'{k} {f:.0f} Hz', lw=1.2)
ax[0].set_xlabel('harmonic'); ax[0].set_ylabel('dB re fundamental'); ax[0].set_title('steady ladders (stem, measured)'); ax[0].legend(fontsize=7, ncol=2); ax[0].set_ylim(-80, 8); ax[0].grid(alpha=.3)
print('\ntrack     notes/bar(4 beats)  median dur ms  median IOI ms  duty (dur/IOI)  f0 range 5-95%')
for k, (t0, t1, fs) in SEL.items():
    N = [n for n in json.load(open(f'{W}/analysis/{k}/notes_full.json'))['notes'] if t0 <= n['t'] < t1 and n['dur'] > .08]
    t = np.array([n['t'] for n in N]); d = np.array([n['dur'] for n in N]); ioi = np.diff(t)
    ioi = ioi[ioi < 2]
    bpm = {'truth': 140.13, 'heights': 131.815, 'warming': 123.9, 'kitachi': 119.885, 'highrise': 134.21}[k]
    nb = len(N) / ((t[-1] - t[0]) / (240 / bpm))
    print('%-9s %6.1f  %8.0f  %8.0f  %6.2f   %5.1f-%5.1f Hz' % (k, nb, np.median(d) * 1000, np.median(ioi) * 1000, np.median(d[:-1][:len(ioi)] / ioi[:len(d) - 1]) if len(ioi) else 0, np.percentile([n['f0'] for n in N], 5), np.percentile([n['f0'] for n in N], 95)))
    ax[1].hist(d * 1000, bins=np.arange(0, 1500, 25), histtype='step', label=k, density=True)
ax[1].set_xlabel('note duration (ms)'); ax[1].set_title('duration distributions'); ax[1].legend()
plt.tight_layout(); plt.savefig(f'{W}/plots/five_ladders_and_durations.png', dpi=60)
