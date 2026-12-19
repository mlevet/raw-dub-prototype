#!/usr/bin/env python3
"""Shared AccentDecay vs the experiment's separate time constants (Grit 100 ms, Metal 120, Fold 150, Focus 150): listening file = experiment, then the same phrase
with one shared AccentDecay of 90/120/150/200 ms (level-matched, 1 s apart), and the distance table."""
import json, os, sys
import numpy as np, soundfile as sf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import parity_v2 as V, parity_lib as P, parity_metrics as M
out = sys.argv[1]; SR = 44100
gap = np.zeros(SR)
for case, acc, decs in (('G3_accent_metal_fold', dict(AccentMetalFold=0.9), (90, 120, 150, 200)), ('G4_accent_vps_bite', dict(AccentFocus=1.0), (90, 120, 150, 200)), ('G1_round_core', dict(AccentFocus=0.06), (60, 100, 150, 200))):
    o = sf.read(f'{out}/orig/{case}.wav')[0]
    parts = [o]; row = []
    for dec in decs:
        spec, info = V.spec_v2(case, acc, float(dec), f'{case}_shared{dec}')
        y = V.render(spec, f'{out}/variants'); d = V.distance(o, y, info['notes']); row.append((dec, round(d['accent'], 2)))
        parts += [gap, M.match_rms(o, y)]
    z = np.concatenate(parts); z = z * 0.89 / np.abs(z).max()
    sf.write(f'{out}/listen2/decay__{case}__A_experiment__then_shared_{"_".join(map(str, decs))}ms.wav', z.astype(np.float32), SR, subtype='PCM_24')
    print(case, 'accent-note timbre distance (dB) by shared decay ms:', row)
