#!/usr/bin/env python3
"""Parity audit step 5: G3/G4 with the accent push DRAWN as curves at the experiment's full depth (reachability check)."""
import json, os, subprocess, sys
import numpy as np, soundfile as sf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import parity_lib as P, parity_run as R, parity_compare as C, parity_metrics as M
out = sys.argv[1]
os.makedirs(f'{out}/drawn', exist_ok=True)
meta = json.load(open(f'{out}/meta.json')); notes = P.phrase()
for case in ('G3_accent_metal_fold', 'G4_accent_vps_bite'):
    name = case + '_drawn'
    spec, info = P.make_spec_curves(name, P.CASES[case])
    json.dump(spec, open(f'{out}/drawn/{name}.json', 'w'), indent=1)
    subprocess.run([R.TOOL, f'{out}/drawn/{name}.json', f'{out}/drawn'], check=True, capture_output=True)
    os.replace(f'{out}/drawn/{name}.json', f'{out}/drawn/{name}.project.json') if False else None
    y = sf.read(f'{out}/drawn/{name}.wav')[0][:, 0]; sf.write(f'{out}/drawn/{name}.wav', y.astype(np.float32), 44100, subtype='FLOAT')
    o = sf.read(f'{out}/orig/{case}.wav')[0]; p = sf.read(f'{out}/prod/{case}.wav')[0]
    pm = M.match_rms(o, y)
    pn = info['notes']
    print(case, 'rms exp %.1f accent-knobs %.1f drawn %.1f' % (M.rms_db(o), M.rms_db(p), M.rms_db(y)))
    for i in (5, 8, 11):
        for nm, a, b in C.WINS[:2]:
            e = C.band_energy(o, notes[i]['on'] + a, notes[i]['on'] + b)
            k = C.band_energy(M.match_rms(o, p), pn[i]['t'] + a, pn[i]['t'] + b)
            d = C.band_energy(pm, pn[i]['t'] + a, pn[i]['t'] + b)
            print(f'  note {i} {nm}: knobs-exp {np.round((k - e)[:5], 1)}  drawn-exp {np.round((d - e)[:5], 1)}')
    k = 0.89 / max(np.abs(o).max(), np.abs(pm).max())
    sf.write(f'{out}/listen/{case}__A_experiment__B_production_drawn_curves__matched.wav', (np.concatenate([o, np.zeros(44100), pm]) * k).astype(np.float32), 44100, subtype='PCM_24')
