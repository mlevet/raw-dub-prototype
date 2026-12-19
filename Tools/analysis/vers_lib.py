"""Musical versatility audit of Bass V2: helpers. Everything is rendered by the real engine (RawDubBassParity); nothing here post-processes the audio."""
import json, os, subprocess, sys
import numpy as np, soundfile as sf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import parity_run as R
SR = 44100
ROOT = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/Versatility')
DEF = dict(Weight=0.216, Grit=0.4, Fold=0.0, Focus=0.0, Metal=0.0, Instability=0.0, MetalRatio=1.41, Length=2000.0, Tune=43.65, Glide=0.0, Drift=0.0, Settle=0.0, Speed=100.0,
           AccentMetalFold=0.0, AccentFocus=0.0, AccentDecay=150.0)
PITCH = {'B0': -6, 'E1': -1, 'F1': 0, 'C2': 7}          # semitones from Tune 43.65 (F1): 30.87, 41.20, 43.65, 65.41 Hz
HZ = {k: 43.65 * 2 ** (v / 12) for k, v in PITCH.items()}


def render(spec, d=None, legato=None):
    d = d or f'{ROOT}/tmp'
    os.makedirs(d, exist_ok=True)
    p = f'{d}/{spec["name"]}.spec.json'
    json.dump(spec, open(p, 'w'))
    subprocess.run([R.TOOL, p, d], check=True, capture_output=True)
    return sf.read(f'{d}/{spec["name"]}.wav')[0][:, 0]


def note_spec(name, params, semi=0, secs=1.6, scale=1.0, accent=False, extra=None):
    P = dict(DEF); P.update(params)
    sp = dict(name=name, bpm=60.0, length=16, seconds=secs, params=P, notes=[dict(step=0, semi=semi, accent=accent, scale=scale)])
    if extra: sp.update(extra)
    return sp


def ladder(y, f0, t0=0.4, dur=0.9, n=16):
    a, b = int(t0 * SR), int((t0 + dur) * SR)
    seg = y[a:b] * np.hanning(b - a); nf = 1 << 17
    sp = np.abs(np.fft.rfft(seg, nf)) ** 2; fr = np.fft.rfftfreq(nf, 1 / SR)
    P = np.array([sp[(fr > k * f0 * 0.97) & (fr < k * f0 * 1.03)].max() + 1e-30 for k in range(1, n + 1)])
    return P


def features(y, f0, t0=0.4, dur=0.9):
    P = ladder(y, f0, t0, dur)
    k = np.arange(1, len(P) + 1)
    D = 10 * np.log10(P[1:].sum() / P[0])                       # harmonic energy re the fundamental ("dirtiness")
    ev, od = P[1::2].sum(), P[2::2].sum()                        # H2,H4.. vs H3,H5..
    return dict(D=float(D), EO=float(10 * np.log10(ev / od)), centroid_h=float((k * P).sum() / P.sum()), H=[float(10 * np.log10(p / P[0])) for p in P[:12]])
