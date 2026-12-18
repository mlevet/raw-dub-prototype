#!/usr/bin/env python3
"""Bass V2 parity audit, step 4: per-note, onset-aligned comparison experiment vs production, and the listening files.
  OUTDIR/listen/<case>__A_experiment__B_production__raw.wav       A, 1 s silence, B, both at their own level
  OUTDIR/listen/<case>__A_experiment__B_production__matched.wav   same, B scaled so its sounding RMS equals A's
  OUTDIR/listen/<case>__A_experiment__B_model_on_grid.wav         A, then the python model fed what the sequencer plays (master included)
  OUTDIR/report/per_note.json, plots/<case>.png
"""
import json, os, sys
import numpy as np, soundfile as sf
import matplotlib; matplotlib.use('Agg')
import matplotlib.pyplot as plt
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import parity_lib as P, parity_metrics as M
SR = 44100
EDGES = [20, 150, 400, 1000, 3000, 8000, 20000]
WINS = [('attack 0-60ms', 0.0, 0.06), ('body 60-200ms', 0.06, 0.2), ('tail 200-500ms', 0.2, 0.5)]


def band_energy(x, t0, t1):
    a, b = int(t0 * SR), int(t1 * SR)
    seg = x[a:b] * np.hanning(b - a)
    sp = np.abs(np.fft.rfft(seg, 1 << 15)) ** 2
    fr = np.fft.rfftfreq(1 << 15, 1 / SR)
    return np.array([10 * np.log10(sp[(fr >= lo) & (fr < hi)].sum() + 1e-12) for lo, hi in zip(EDGES[:-1], EDGES[1:])])


def main():
    out = sys.argv[1]
    for d in ('listen', 'report', 'plots'):
        os.makedirs(f'{out}/{d}', exist_ok=True)
    meta = json.load(open(f'{out}/meta.json'))
    notes = P.phrase()
    allres = {}
    gap = np.zeros(SR)
    for case in P.CASES:
        o = sf.read(f'{out}/orig/{case}.wav')[0]; p = sf.read(f'{out}/prod/{case}.wav')[0]; m = sf.read(f'{out}/model/{case}.wav')[0]
        pm = M.match_rms(o, p)
        sf.write(f'{out}/listen/{case}__A_experiment__B_production__raw.wav', np.concatenate([o, gap, p]).astype(np.float32), SR, subtype='PCM_24') if False else None
        # normalise both by the same constant so nothing clips and the raw level relation is kept
        k = 0.89 / max(np.abs(o).max(), np.abs(p).max(), np.abs(pm).max())
        sf.write(f'{out}/listen/{case}__A_experiment__B_production__raw.wav', (np.concatenate([o, gap, p]) * k).astype(np.float32), SR, subtype='PCM_24')
        sf.write(f'{out}/listen/{case}__A_experiment__B_production__matched.wav', (np.concatenate([o, gap, pm]) * k).astype(np.float32), SR, subtype='PCM_24')
        sf.write(f'{out}/listen/{case}__A_experiment__B_model_on_grid.wav', (np.concatenate([o, gap, m]) * k).astype(np.float32), SR, subtype='PCM_24')
        # per-note aligned comparison on the matched signal
        pn = meta[case]['notes']
        res = {}
        for cls in ('normal', 'accent'):
            rows = []
            for i, n in enumerate(notes):
                if (n['acc'] if cls == 'accent' else not n['acc']) is False:
                    continue
                to, tp = n['on'], pn[i]['t']
                row = {}
                for nm, a, b in WINS:
                    row[nm] = (band_energy(pm, tp + a, tp + b) - band_energy(o, to + a, to + b)).tolist()
                rows.append(row)
            if rows:
                res[cls] = {nm: np.round(np.mean([r[nm] for r in rows], 0), 1).tolist() for nm, _, _ in WINS}
        allres[case] = dict(overall=dict(rms_exp=M.rms_db(o), rms_prod=M.rms_db(p), lufs_exp=M.lufs(o), lufs_prod=M.lufs(p), peak_exp=M.peak_db(o), peak_prod=M.peak_db(p)), per_note_prod_minus_exp_matched=res)
        # plot: long-term spectra and spectrograms
        fo, po = M.ltas(o); fp, pp = M.ltas(pm)
        fig, ax = plt.subplots(1, 3, figsize=(15, 3.6))
        ax[0].semilogx(fo[1:], 10 * np.log10(po[1:] + 1e-20), label='experiment'); ax[0].semilogx(fp[1:], 10 * np.log10(pp[1:] + 1e-20), label='production (RMS-matched)')
        ax[0].set_xlim(25, 20000); ax[0].set_ylim(-130, -40); ax[0].legend(); ax[0].set_title(case + ' long-term spectrum'); ax[0].set_xlabel('Hz')
        for a_, x, nm in ((ax[1], o, 'experiment'), (ax[2], pm, 'production matched')):
            a_.specgram(x, NFFT=4096, Fs=SR, noverlap=3584, vmin=-150, vmax=-50, cmap='magma'); a_.set_ylim(0, 3000); a_.set_title(nm); a_.set_xlabel('s')
        fig.tight_layout(); fig.savefig(f'{out}/plots/{case}.png', dpi=80); plt.close(fig)
        print(case, 'ok')
    json.dump(allres, open(f'{out}/report/per_note.json', 'w'), indent=1)


if __name__ == '__main__':
    main()
