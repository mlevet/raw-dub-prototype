import json, os, sys
import numpy as np, soundfile as sf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import parity_v2 as V, parity_lib as P
out = sys.argv[1]
def run(case, acc, decay, name):
    orig = sf.read(f'{out}/orig/{case}.wav')[0]
    spec, info = V.spec_v2(case, acc, decay, name)
    y = V.render(spec, f'{out}/variants')
    d = V.distance(orig, y, info['notes'])
    print(f'{name:30s} normal {d["normal"]:.2f} accent {d["accent"]:.2f}')
for amt in (0.03, 0.0625, 0.1):
    run('G1_round_core', dict(AccentMetalFold=amt), 100.0, f'G1_MF{amt}_dec100')
    run('G1_round_core', dict(AccentFocus=amt), 100.0, f'G1_F{amt}_dec100')
run('G1_round_core', dict(AccentMetalFold=0.0625), 120.0, 'G1_MF.0625_dec120')
for amt in (0.8, 0.9):
    for dec in (110, 120, 130):
        run('G3_accent_metal_fold', dict(AccentMetalFold=amt), float(dec), f'G3_a{amt}_d{dec}')
for amt in (0.9, 1.0):
    for dec in (110, 120, 130):
        run('G4_accent_vps_bite', dict(AccentFocus=amt), float(dec), f'G4_a{amt}_d{dec}')
