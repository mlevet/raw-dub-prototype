"""Helpers for the envelope / register-timbre / Sub Lock lab (Tools/RawDubBassLab.cpp) and its comparison with the production engine."""
import os, sys, json, subprocess
import numpy as np, soundfile as sf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
ROOT = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/references')
LAB = os.path.expanduser('~/PycharmProjects/RawDubPrototype/build/lab/RawDubBassLab')
ENG = os.path.expanduser('~/PycharmProjects/RawDubPrototype/build/RawDubBassParity_artefacts/Release/RawDubBassParity')
SR = 44100
DEFAULTS = dict(Weight=.216, Grit=.4, Fold=0, Focus=0, Metal=0, Instability=0, MetalRatio=1.41, Length=2000., Tune=43.65, Glide=0, Drift=0, Settle=0, Speed=100.,
                AccentMetalFold=0, AccentFocus=0, AccentDecay=150.)


def lab_score(notes, seconds, G):
    """notes: list of dict(t, gate, freq, level=1, legato=False, accent=False, extra={}); G: globals."""
    L = [f'sr {SR}', f'seconds {seconds}']
    for k, v in G.items(): L.append(f'{k} {v}')
    for n in sorted(notes, key=lambda n: n['t']):
        ex = ' '.join(f'{k}={v}' for k, v in n.get('extra', {}).items())
        L.append(f"note {n['t']:.6f} {n['gate']:.6f} {n['freq']:.5f} {n.get('level', .85)} legato={int(n.get('legato', False))} accent={int(n.get('accent', False))} {ex}")
    return '\n'.join(L) + '\n'


def run_lab(notes, seconds, G, name, d=None):
    d = d or f'{ROOT}/lab/tmp'; os.makedirs(d, exist_ok=True)
    sp = f'{d}/{name}.score.txt'; open(sp, 'w').write(lab_score(notes, seconds, G))
    wav = f'{d}/{name}.wav'
    subprocess.run([LAB, sp, wav], check=True)
    y, sr = sf.read(wav)
    return y[:, 0], y[:, 1]          # audio, envelope


def run_engine(spec, d=None):
    d = d or f'{ROOT}/lab/tmp'; os.makedirs(d, exist_ok=True)
    p = f'{d}/{spec["name"]}.spec.json'; json.dump(spec, open(p, 'w'))
    subprocess.run([ENG, p, d], check=True, capture_output=True)
    y, sr = sf.read(f'{d}/{spec["name"]}.wav')
    return y[:, 0] if y.ndim > 1 else y
