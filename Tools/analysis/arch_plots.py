"""Plots and summary tables for the architecture comparison."""
import os, sys, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
import matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
import soundfile as sf
from arch_fit import ltas, EDGES, SR, Target
BASE = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison'); FITS = f'{BASE}/measurements/fits'
KEYS = ['truth', 'warming', 'heights', 'kitachi', 'highrise']; ARCHS = list('ABCDEFG')
COL = dict(A='#555555', B='#1f77b4', C='#2ca02c', D='#d62728', E='#9467bd', F='#ff7f0e', G='#17becf')
fc = [np.sqrt(a * b) for a, b in zip(EDGES[:-1], EDGES[1:])]
fig, ax = plt.subplots(1, 5, figsize=(22, 4.2), sharey=True)
tab = {}
for a_, key in zip(ax, KEYS):
    T = Target(key); ref = ltas(T.ref); a_.plot(fc, ref - ref.max(), 'k', lw=2.4, label='reference stem')
    for A in ARCHS:
        y, _ = sf.read(f'{BASE}/individual_renders/{key}/protocol2/{A}_matched.wav'); l = ltas(y[:len(T.ref)]); a_.plot(fc, l - ref.max(), color=COL[A], lw=1.1, label=A)
    a_.set_xscale('log'); a_.set_title(key); a_.set_xlabel('Hz'); a_.set_ylim(-75, 3); a_.grid(alpha=.3)
ax[0].set_ylabel('third-octave level, dB re the stem maximum band'); ax[-1].legend(ncol=2, fontsize=8)
plt.tight_layout(); plt.savefig(f'{BASE}/plots/ltas_protocol2.png', dpi=80); plt.close()
rows = []
for key in KEYS:
    f = json.load(open(f'{FITS}/{key}.json'))
    for proto in (1, 2):
        rows.append((key, proto, [f[f'P{proto}_{A}']['score'] for A in ARCHS], [f[f'P{proto}_{A}']['parts']['up_rel_dB'] for A in ARCHS], [f[f'P{proto}_{A}']['parts']['ladder'] for A in ARCHS], [f[f'P{proto}_{A}']['parts']['env'] for A in ARCHS], [f[f'P{proto}_{A}']['parts']['ltas'] for A in ARCHS]))
fig, ax = plt.subplots(1, 2, figsize=(13, 4.2))
for i, proto in enumerate((1, 2)):
    M = np.array([r[2] for r in rows if r[1] == proto]); im = ax[i].imshow(M, cmap='viridis_r', vmin=3, vmax=14, aspect='auto')
    ax[i].set_xticks(range(7)); ax[i].set_xticklabels(ARCHS); ax[i].set_yticks(range(5)); ax[i].set_yticklabels(KEYS); ax[i].set_title(f'Protocol {proto}: objective (dB, lower is closer)')
    for y_ in range(5):
        for x_ in range(7): ax[i].text(x_, y_, '%.1f' % M[y_, x_], ha='center', va='center', color='w', fontsize=8)
plt.tight_layout(); plt.savefig(f'{BASE}/plots/objective_matrix.png', dpi=80); plt.close()
m = json.load(open(f'{BASE}/measurements/fundamental_and_articulation.json')); d = json.load(open(f'{BASE}/measurements/diversity.json'))
fig, ax = plt.subplots(1, 3, figsize=(15, 4))
x = np.arange(7); ax[0].bar(x - .2, [m[A]['lock0']['h1_range_db'] for A in ARCHS], .4, label='natural (lock 0)'); ax[0].bar(x + .2, [m[A]['lock1']['h1_range_db'] for A in ARCHS], .4, label='lock 1'); ax[0].set_xticks(x); ax[0].set_xticklabels(ARCHS); ax[0].set_title('H1 spread B0..G2 (dB)'); ax[0].legend()
ax[1].bar(x, [d[A]['cells_occupied_by_60_clean'] for A in ARCHS], color=[COL[A] for A in ARCHS]); ax[1].set_xticks(x); ax[1].set_xticklabels(ARCHS); ax[1].set_title('H2/H3 ladder cells reached by 60 clean random settings (of 121)')
ax[2].bar(x, [100 * d[A]['clean_fraction'] for A in ARCHS], color=[COL[A] for A in ARCHS]); ax[2].set_xticks(x); ax[2].set_xticklabels(ARCHS); ax[2].set_title('% of random settings that are clean (250-1000 Hz <= -25 dB re 25-100 Hz)')
plt.tight_layout(); plt.savefig(f'{BASE}/plots/fundamental_and_diversity.png', dpi=80); plt.close()
json.dump([dict(key=r[0], protocol=r[1], objective=dict(zip(ARCHS, r[2])), up_rel_db=dict(zip(ARCHS, r[3])), ladder=dict(zip(ARCHS, r[4])), env=dict(zip(ARCHS, r[5])), ltas=dict(zip(ARCHS, r[6]))) for r in rows], open(f'{BASE}/measurements/objective_summary.json', 'w'), indent=1)
print('plots written')
