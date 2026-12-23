"""Wrapper for Tools/RawDubArchLab.cpp (architectures C-G) and for the Bass V2 lab (A, B); parameter spaces used by the fitting."""
import os, sys, subprocess, tempfile
import numpy as np, soundfile as sf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from lab_lib import ROOT, SR, run_lab, DEFAULTS
ARCHLAB = os.path.expanduser('~/PycharmProjects/RawDubPrototype/build/lab/RawDubArchLab')
ARCH_ID = {'C': 3, 'D': 4, 'E': 5, 'F': 6, 'G': 7}
TMP = f'{ROOT}/lab/tmp'


def run_arch(letter, notes, seconds, P, name, os_=8):
    os.makedirs(TMP, exist_ok=True)
    L = [f'sr {SR}', f'seconds {seconds}', f'arch {ARCH_ID[letter]}', f'os {os_}'] + [f'{k} {v}' for k, v in P.items()]
    for n in sorted(notes, key=lambda n: n['t']):
        L.append(f"note {n['t']:.6f} {n['gate']:.6f} {n['freq']:.5f} level={n.get('level', .85)} legato={int(bool(n.get('legato', False)))}")
    sp = f'{TMP}/{name}.arch.txt'; open(sp, 'w').write('\n'.join(L) + '\n'); wav = f'{TMP}/{name}.arch.wav'
    r = subprocess.run([ARCHLAB, sp, wav], check=True, capture_output=True, text=True)
    y, sr = sf.read(wav)
    return y[:, 0], y[:, 1], r.stderr.strip()
