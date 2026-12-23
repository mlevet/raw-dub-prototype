#!/usr/bin/env python3
"""Reference vs RawDub reconstruction: same-chain note anatomy, level-matched listening files.
   ref5_compare.py KEY VARIANT REF_T0 N_SECONDS [--f HZ ...]"""
import sys, os, json, argparse
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ref5_lib import *
import soundfile as sf

ap = argparse.ArgumentParser(); ap.add_argument('key'); ap.add_argument('variant'); ap.add_argument('t0', type=float); ap.add_argument('dur', type=float)
ap.add_argument('--f', type=float, nargs='*', default=[]); ap.add_argument('--tmin', type=float, default=40); ap.add_argument('--tmax', type=float, default=200)
a = ap.parse_args()
OUT = f'{W}/recon'; EX = f'{W}/excerpts'; os.makedirs(EX, exist_ok=True)
eng, esr = sf.read(f'{OUT}/{a.key}__{a.variant}.wav'); eng = eng[:, 0] if eng.ndim > 1 else eng
ref, sr = load(a.key, 'bass')
from scipy.signal import resample_poly
from math import gcd
g = gcd(sr, esr); eng48 = resample_poly(eng, sr // g, esr // g)
TT = np.array([10, 20, 40, 70, 100, 150, 250]) / 1000.0


def anatomy(y, sr, times, fm, L=int(.45 * sr)):
    P = int(.02 * sr); env = {k: [] for k in range(1, 5)}; brd = []
    for t in times:
        s = int(t * sr)
        if s - P < 0 or s + L > len(y): continue
        seg = y[s - P:s + L]
        for k in range(1, 5):
            env[k].append(envdb(bp(seg, sr, fm * k * .8, fm * k * 1.2, 3), sr, 8)[P:P + L])
        brd.append(envdb(lp(seg, sr, 220), sr, 6)[P:P + L])
    if not env[1]: return None
    m = {k: np.mean(env[k], 0) for k in env}; idx = (TT * sr).astype(int)
    ref1 = m[1].max()
    bm = np.mean(brd, 0)
    return dict(n=len(env[1]), H1=[m[1][i] - ref1 for i in idx], **{f'H{k}': [m[k][i] - m[1][i] for i in idx] for k in (2, 3, 4)},
                brd=[bm[i] - bm.max() for i in idx])


lo, e, rr, segs = segment_notes(eng48, sr)
etimes = [(a_ / sr, peak_freq(lo[a_ + int(.3 * (c - a_)):a_ + int(.85 * (c - a_))], sr)) for a_, c in segs if (c - a_) / sr > .08]
N = [n for n in json.load(open(f'{W}/analysis/{a.key}/notes_full.json'))['notes'] if a.tmin <= n['t'] < a.tmax and n['dur'] > .08]
print(f'== {a.key} {a.variant}: reference (stem) vs RawDub engine, same chain; t(ms) after note start: ' + ' '.join('%5d' % (x * 1000) for x in TT))
for fm in a.f:
    rt = [n['t'] for n in N if abs(np.log2(n['f0'] / fm)) < .04]
    et = [t for t, f in etimes if abs(np.log2(f / fm)) < .06]
    ra, ea = anatomy(ref, sr, rt[:80], fm), anatomy(eng48, sr, et[:80], fm)
    print(f'-- {fm:.1f} Hz: {len(rt)} reference notes, {len(et)} engine notes')
    for nm, d in (('ref', ra), ('eng', ea)):
        if d is None: print('   ', nm, 'none'); continue
        print(f'   {nm} H1 dB     ' + ' '.join('%5.1f' % x for x in d['H1']))
        print(f'   {nm} broadband ' + ' '.join('%5.1f' % x for x in d['brd']))
        for k in (2, 3, 4): print(f'   {nm} H{k} re H1  ' + ' '.join('%5.1f' % x for x in d[f'H{k}']))

# listening files: reference bass stem excerpt, original excerpt, drums, engine render, level matched on bass RMS
s0, s1 = int(a.t0 * sr), int((a.t0 + a.dur) * sr)
rb = ref[s0:s1]; rms = lambda x: np.sqrt(np.mean(x ** 2) + 1e-12)
ge = rms(rb) / rms(eng48[:int(a.dur * sr)])
ee = eng48[:int(a.dur * sr)] * ge
o, _ = load(a.key, 'orig', mono=False); d, _ = load(a.key, 'drums', mono=False)
tag = f'{a.key}_{int(a.t0)}s'
def w(name, x): sf.write(f'{EX}/{name}.wav', x, sr, subtype='PCM_16')
def fade(x):
    g = np.minimum(1, np.minimum(np.arange(len(x)), np.arange(len(x))[::-1]) / (.02 * sr))
    return x * (g[:, None] if x.ndim > 1 else g)
w(f'{tag}__1_original_mix', fade(o[s0:s1]))
w(f'{tag}__2_bass_stem', fade(rb))
w(f'{tag}__3_drums_stem', fade(d[s0:s1].mean(1)))
w(f'{tag}__4_rawdub_{a.variant}_bass_only_levelmatched', fade(ee))
gap = np.zeros(int(1.0 * sr))
w(f'{tag}__5_COMPARE_stem_then_rawdub_{a.variant}', np.r_[fade(rb), gap, fade(ee)])
mix = o[s0:s1].mean(1)
dm = d[s0:s1].mean(1)
w(f'{tag}__6_COMPARE_original_mix_then_rawdub_bass_plus_reference_drums_stem', np.r_[fade(mix), gap, fade(ee + dm)])
print('files in', EX)
