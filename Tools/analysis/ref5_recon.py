#!/usr/bin/env python3
"""Reconstruct reference bass patterns through the real RawDub engine (RawDubBassParity) and measure the renders with the same chain as the references.
   ref5_recon.py KEY [VARIANT]   -> references/recon/KEY__VARIANT.{json,wav,spec.json}"""
import sys, os, json, subprocess
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ref5_lib import *
import soundfile as sf
TOOL = os.path.expanduser('~/PycharmProjects/RawDubPrototype/build/RawDubBassParity_artefacts/Release/RawDubBassParity')
OUT = f'{W}/recon'
REL_MS = 55.0   # engine gate + release is about 55 ms longer than Length (same segmentation as the references)
BASE = dict(Weight=.3, Grit=.1, Fold=0, Focus=0, Metal=0, Instability=0, MetalRatio=2.76, Length=500., Tune=43.65, Glide=0, Drift=0, Settle=0, Speed=100.,
            AccentMetalFold=0, AccentFocus=0, AccentDecay=150.)

CFG = {
 'truth':   dict(tune=42.5, bpm=140.13, params={'A': dict(Weight=.258, Grit=.147, Focus=.098, Metal=.465, MetalRatio=1.0, Settle=0),
                                                'B': dict(Weight=.706, Grit=.071, Fold=.173, MetalRatio=4.0, Settle=0),
                                                'B_draw': dict(Weight=.706, Grit=.071, Fold=.173, MetalRatio=4.0, Settle=0),
                                                'A_settle': dict(Weight=.258, Grit=.147, Focus=.098, Metal=.465, MetalRatio=1.0, Settle=100, Speed=60)}),
 'heights': dict(tune=46.4, bpm=131.815, params={'A': dict(Weight=.743, Grit=.012, Metal=.551, MetalRatio=1.0), 'B': dict(Weight=.999, Grit=.214, MetalRatio=2.76)}),
 'warming': dict(tune=66.4, bpm=123.9, params={'A': dict(Weight=.955, Grit=.065)}),
 'kitachi': dict(tune=41.2, bpm=119.885, params={'A': dict(Weight=.222, Grit=.454, Length=150.)}),
 'highrise': dict(tune=37.3, bpm=134.21, params={'A': dict(Weight=.222, Grit=.454, Length=300.)}),
}


def spec_from_consensus(key, variant, maxsteps=64, repeats=2):
    c = json.load(open(f'{W}/analysis/{key}/consensus.json')); cfg = CFG[key]
    P = dict(BASE); P.update(cfg['params'][variant]); P['Tune'] = cfg['tune']
    step_ms = 60000 / c['bpm'] / c['spb']
    notes = []
    for n in c['notes']:
        if n['step'] >= maxsteps: continue
        if key == 'heights' and n['fstart'] < 75 and n['fend'] > 88:      # measured staircase C#2 -> E2 -> F#2 inside one decaying gate
            for k, (sm, ln) in enumerate(((7, 2.4), (10, 2.4), (12, 2.2))):
                sc = float(np.clip((ln * step_ms - REL_MS) / P['Length'], .25, 4.0))
                notes.append(dict(step=int(n['step']) + 2 * k, semi=sm, accent=False, scale=round(sc, 3)))
            continue
        semi = int(round(12 * np.log2(n['f0'] / cfg['tune'])))
        sc = float(np.clip((n['len'] * step_ms - REL_MS) / P['Length'], .25, 4.0))
        notes.append(dict(step=int(n['step']), semi=semi, accent=False, scale=round(sc, 3)))
    L = min(c['steps'], maxsteps)
    curves = None
    if variant == 'B_draw':          # per-note timbre by DRAW: cleaner Weight/Fold on the octave-up notes (measured ladders differ by pitch)
        hi = [n['step'] for n in c['notes'] if n['f0'] > 70]
        def pulse(base, alt, e=.002):
            pts = [[0, base]]
            for st in hi:
                a0, a1 = st / L, (st + 2) / L
                pts += [[max(a0 - e, pts[-1][0] + 1e-4), base], [a0, alt], [a1, alt], [a1 + e, base]]
            pts.append([1, base]); return pts
        curves = [dict(param='Weight', points=pulse(P['Weight'], .917)), dict(param='Fold', points=pulse(P['Fold'], 0.0))]
    secs = L * step_ms / 1000 * repeats + 1.0
    sp = dict(name=f'{key}__{variant}', bpm=cfg['bpm'], length=L, seconds=round(secs, 2), params=P, notes=notes)
    if curves: sp['curves'] = curves
    return sp


def render(spec):
    os.makedirs(OUT, exist_ok=True)
    p = f'{OUT}/{spec["name"]}.spec.json'; json.dump(spec, open(p, 'w'), indent=1)
    subprocess.run([TOOL, p, OUT], check=True, capture_output=True)
    y, sr = sf.read(f'{OUT}/{spec["name"]}.wav')
    return y[:, 0] if y.ndim > 1 else y, sr


if __name__ == '__main__':
    key = sys.argv[1]
    for v in (sys.argv[2:] or CFG[key]['params'].keys()):
        sp = spec_from_consensus(key, v)
        y, sr = render(sp)
        print(key, v, 'notes', len(sp['notes']), 'sr', sr, 'dur %.1f' % (len(y) / sr), 'peak %.2f' % abs(y).max())
