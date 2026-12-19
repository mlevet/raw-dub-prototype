import json, os, sys
import numpy as np, soundfile as sf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import parity_v2 as V, parity_lib as P
out = sys.argv[1]
meta = json.load(open(f'{out}/meta.json'))
def run(case, acc, decay, name):
    orig = sf.read(f'{out}/orig/{case}.wav')[0]
    spec, info = V.spec_v2(case, acc, decay, name)
    y = V.render(spec, f'{out}/variants')
    d = V.distance(orig, y, info['notes'])
    print(f'{name:34s} normal {d["normal"]:.2f} accent {d["accent"]:.2f}')
case='G1_round_core'; orig = sf.read(f'{out}/orig/{case}.wav')[0]
print('reference: prior engine render with drawn Grit curve', V.distance(orig, sf.read(f'{out}/prod/{case}.wav')[0], meta[case]['notes']))
for nm, acc in (('G1_MF.125', dict(AccentMetalFold=0.125)), ('G1_MF.06', dict(AccentMetalFold=0.0625)), ('G1_F.125', dict(AccentFocus=0.125)), ('G1_F.06', dict(AccentFocus=0.0625)), ('G1_MF.25', dict(AccentMetalFold=0.25))):
    run(case, acc, 150.0, nm)
for dec in (90, 100, 120, 135, 150, 200):
    run('G3_accent_metal_fold', dict(AccentMetalFold=0.9), float(dec), f'G3_dec{dec}')
for dec in (90, 100, 120, 150, 200):
    run('G4_accent_vps_bite', dict(AccentFocus=1.0), float(dec), f'G4_dec{dec}')
for amt in (0.8, 1.0):
    run('G3_accent_metal_fold', dict(AccentMetalFold=amt), 135.0, f'G3_amt{amt}_dec135')
