#!/usr/bin/env python3
"""Accent restoration check (after the BassVoice change): the seven cases rendered by the real engine with the accent KNOBS only (no drawn curves),
timbre distance to the experiment per note (band energies relative to the window total, so level - accent step +2.6 dB, gain -2 dB - drops out),
plus the Grit-rule and shared-decay variants.   parity_v2.py OUTDIR [tag]"""
import json, os, subprocess, sys
import numpy as np, soundfile as sf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import parity_lib as P, parity_run as R, parity_metrics as M
SR = 44100
EDGES = [20, 150, 400, 1000, 3000, 8000, 20000]
WINS = [(0.0, 0.06), (0.06, 0.2), (0.2, 0.5)]
FLOOR = -60.0                                            # dB re window total: below this a band is the noise floor (inaudible), not timbre

# engine settings of each case (all by existing controls)
ACC = {
    'G1_round_core':        dict(AccentMetalFold=0.125),
    'G3_accent_metal_fold': dict(AccentMetalFold=0.9),
    'G4_accent_vps_bite':   dict(AccentFocus=1.0),
    'G6_steady_hint':       dict(AccentMetalFold=0.125),
    'C5_G14_phrase':        dict(AccentMetalFold=0.125),
    'C6_G15_phrase':        dict(AccentMetalFold=0.125),
    'C7_G16_phrase':        dict(AccentMetalFold=0.125),
}
EXPDEC = {'G3_accent_metal_fold': 135.0, 'G4_accent_vps_bite': 150.0}


def spec_v2(case, acc, decay=150.0, name=None):
    spec, info = P.make_spec(name or case, P.CASES[case], with_grit_curve=False)
    for k in ('AccentMetalFold', 'AccentFocus'):
        spec['params'][k] = 0.0
    spec['params'].update(acc); spec['params']['AccentDecay'] = decay
    for n, pn in zip(spec['notes'], info['notes']):
        n['accent'] = bool(pn['acc'])
    spec.pop('curves', None)
    return spec, info


def render(spec, d):
    os.makedirs(d, exist_ok=True)
    json.dump(spec, open(f'{d}/{spec["name"]}.json', 'w'))
    subprocess.run([R.TOOL, f'{d}/{spec["name"]}.json', d], check=True, capture_output=True)
    y = sf.read(f'{d}/{spec["name"]}.wav')[0][:, 0]
    sf.write(f'{d}/{spec["name"]}.wav', y.astype(np.float32), SR, subtype='FLOAT')
    return y


def shape(x, t0, t1):
    a, b = int(t0 * SR), int(t1 * SR)
    sp = np.abs(np.fft.rfft(x[a:b] * np.hanning(b - a), 1 << 15)) ** 2
    fr = np.fft.rfftfreq(1 << 15, 1 / SR)
    e = np.array([sp[(fr >= lo) & (fr < hi)].sum() for lo, hi in zip(EDGES[:-1], EDGES[1:])])
    return 10 * np.log10(e / e.sum() + 1e-14)


def distance(orig, y, pn, accents_only=None):
    """mean |band shape difference| (dB) over audible bands and the three windows, per note class."""
    notes = P.phrase()
    out = {}
    for cls in ('normal', 'accent'):
        d = []
        for i, n in enumerate(notes):
            if (cls == 'accent') != bool(n['acc']):
                continue
            for a, b in WINS:
                so, sp = shape(orig, n['on'] + a, n['on'] + b), shape(y, pn[i]['t'] + a, pn[i]['t'] + b)
                m = (so > FLOOR) | (sp > FLOOR)
                m[0] = m[0] and True
                d.append(np.abs(np.clip(sp, FLOOR, None) - np.clip(so, FLOOR, None))[m])
        out[cls] = float(np.mean(np.concatenate(d))) if d else float('nan')
    return out


def main():
    out = sys.argv[1]; tag = sys.argv[2] if len(sys.argv) > 2 else 'v2'
    meta = json.load(open(f'{out}/meta.json'))
    rows = {}
    for case in P.CASES:
        orig = sf.read(f'{out}/orig/{case}.wav')[0]
        before = sf.read(f'{out}/prod/{case}.wav')[0]
        info_notes = meta[case]['notes']
        spec, info = spec_v2(case, ACC[case])
        y = render(spec, f'{out}/{tag}')
        rows[case] = dict(before=distance(orig, before, info_notes), after=distance(orig, y, info['notes']))
        print(f'{case:22s} before {rows[case]["before"]} after {rows[case]["after"]}')
    json.dump(rows, open(f'{out}/{tag}_distance.json', 'w'), indent=1)


if __name__ == '__main__':
    main()
