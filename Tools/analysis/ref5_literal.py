#!/usr/bin/env python3
"""Literal transcription of one reference excerpt (no consensus, no humanisation): every segmented note of the window,
fundamental checked against the sub-octave, onset snapped to the 16th grid (residual kept), duration, level and envelope measures.
   ref5_literal.py KEY BPM T0 [--steps 64] -> analysis/KEY/literal.json"""
import sys, os, json, argparse, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ref5_lib import *

ap = argparse.ArgumentParser(); ap.add_argument('key'); ap.add_argument('bpm', type=float); ap.add_argument('t0', type=float)
ap.add_argument('--steps', type=int, default=64); ap.add_argument('--fc', type=float, default=130); ap.add_argument('--quiet', action='store_true'); ap.add_argument('--sub', type=int, default=2, help='grid divisions per 16th (2 = 32nd notes)')
a = ap.parse_args()
b, sr = load(a.key, 'bass')
step = 60 / a.bpm / 4
# segment a padded region, then keep notes whose onset is inside the window
pad = 1.0
s0 = int(max(0, a.t0 - pad) * sr); s1 = int(min(len(b) / sr, a.t0 + a.steps * step + pad) * sr)
seg = b[s0:s1]
lo, e, ref, segs = segment_notes(seg, sr, fc=a.fc)
ref_all = np.percentile(envdb(lp(b, sr, a.fc), sr, 14), 98)     # same level reference as the whole-track analysis
e_fast = envdb(lp(seg, sr, 200), sr, 5)
notes = []
for (x, y) in segs:
    t = (s0 + x) / sr
    n = y - x
    if n / sr < .045: continue
    mid0, mid1 = x + int(.3 * n), x + int(.85 * n)
    if mid1 - mid0 < int(.05 * sr): mid0, mid1 = x, y
    ms = lo[mid0:mid1]
    # candidate fundamental: strongest peak; take the sub-octave when it is within 12 dB of it
    N_ = len(ms); nf = 1 << int(np.ceil(np.log2(N_ * 8))); S = np.abs(np.fft.rfft(ms * np.hanning(N_), nf)); F = np.fft.rfftfreq(nf, 1 / sr)
    fp = peak_freq(ms, sr, 25, 220); fh = fp
    pk = lambda g: 20 * np.log10(S[(F > g * .94) & (F < g * 1.06)].max() + 1e-9)
    if fp / 2 >= 27 and pk(fp / 2) > pk(fp) - 12: fp = peak_freq(ms, sr, fp / 2 * .94, fp / 2 * 1.06)
    # envelope measures on the fast envelope
    ef = e_fast[x:y]; pkv = ef.max(); ip = int(np.argmax(ef))
    pre = e_fast[max(0, x - int(.06 * sr)):x + ip]
    i10 = np.where(pre < pkv - 20)[0]; i90 = np.where(pre < pkv - 1)[0]
    att = (i90[-1] - i10[-1]) / sr * 1000 if len(i10) and len(i90) and i90[-1] > i10[-1] else float('nan')
    seg_dec = ef[int(.25 * n):int(.9 * n)]
    slope = float(np.polyfit(np.arange(len(seg_dec)) / sr, seg_dec, 1)[0]) if len(seg_dec) > int(.05 * sr) and n / sr > .3 else float('nan')
    notes.append(dict(t=t, dur=n / sr, f0=float(fp), f_peak=float(fh), lvl=float(np.median(e[mid0:mid1]) - (ref_all - ref + 0)), att_ms=att, slope_db_s=slope))
# split notes that change pitch without a dip (legato steps): plateaus of the median-filtered instantaneous frequency
from scipy.signal import medfilt
def split_legato(q):
    if q['dur'] < .2: return [q]
    a_ = int((q['t'] - .03) * sr); b_ = int((q['t'] + q['dur'] + .03) * sr)
    f, amp, _ = inst_freq(b[a_:b_], sr, q['f0'] * .72, q['f0'] * 1.5, 8)
    k = int(.05 * sr) | 1
    fm = medfilt(f[::16], max(3, k // 16 | 1)); tt = np.arange(len(fm)) * 16 / sr + q['t'] - .03
    sem = np.round(12 * np.log2(np.clip(fm, 20, 400) / q['f0']))
    sel = (tt > q['t'] + .09) & (tt < q['t'] + q['dur'] - .02)
    if sel.sum() < 10: return [q]
    tt, sem = tt[sel], sem[sel]
    runs = []; st = 0
    for i in range(1, len(sem) + 1):
        if i == len(sem) or sem[i] != sem[st]:
            runs.append([tt[st], tt[i - 1], sem[st]]); st = i
    runs = [r for r in runs if r[1] - r[0] >= .09] or runs
    mer = [runs[0]]
    for r in runs[1:]:
        if abs(r[2] - mer[-1][2]) < 2: mer[-1][1] = r[1]
        else: mer.append(r)
    runs = mer
    if len({r[2] for r in runs}) < 2: return [q]
    out_ = []
    for i, r in enumerate(runs):
        t_start = q['t'] if i == 0 else r[0]
        t_end = q['t'] + q['dur'] if i == len(runs) - 1 else runs[i + 1][0]
        nq = dict(q); nq['t'] = float(t_start); nq['dur'] = float(t_end - t_start); nq['f0'] = float(q['f0'] * 2 ** (r[2] / 12)); nq['legato'] = i > 0
        out_.append(nq)
    return out_
_n = []
for q in notes: _n += split_legato(q)
notes = _n
# grid
on = np.array([q['t'] for q in notes if a.t0 - .02 <= q['t'] < a.t0 + a.steps * step])
ph = np.angle(np.exp(2j * np.pi * on / step).mean()) / (2 * np.pi) * step
g0 = (ph % step)
start = g0 + math.floor((a.t0 - g0) / step) * step
if start > a.t0 + step / 2: start -= step
out = []
for q in notes:
    x = (q['t'] - start) / step
    k = round(x * a.sub) / a.sub if x > -.25 or True else x
    carry = k < 0 and (q['t'] + q['dur'] - start) > .05 and k >= -a.sub * 16 / a.sub
    if 0 <= k < a.steps or carry:
        q = dict(q); q['carry'] = bool(carry); q.setdefault('legato', False); q['step'] = k; q['resid_ms'] = (x - k) * step * 1000; q['len_steps'] = q['dur'] / step
        out.append(q)
# merge notes that landed on the same step (keep the longer)
dd = {}
for q in out:
    if q['step'] not in dd or q['dur'] > dd[q['step']]['dur']: dd[q['step']] = q
out = [dd[k] for k in sorted(dd)]
res = np.array([q['resid_ms'] for q in out])
os.makedirs(f'{W}/analysis/{a.key}', exist_ok=True)
json.dump(dict(key=a.key, bpm=a.bpm, start=start, steps=a.steps, step_s=step, notes=out), open(f'{W}/analysis/{a.key}/literal.json', 'w'), indent=1)
print(f'{a.key}: {a.bpm} BPM, window {start:.3f}-{start + a.steps * step:.3f} s ({a.steps} steps = {a.steps * step:.2f} s), {len(out)} notes, grid residual median {np.median(res):+.0f} ms, 10-90% {np.percentile(res,10):+.0f}..{np.percentile(res,90):+.0f}')
if not a.quiet:
    print('step  dur(st)  f0     (f_peak)  lvl   att(ms) slope(dB/s)  resid')
    for q in out:
        print('%5.1f %s %6.2f  %6.1f  (%6.1f) %5.1f  %6.0f  %7.1f   %+4.0f' % (q['step'], 'L' if q['legato'] else ' ', q['len_steps'], q['f0'], q['f_peak'], q['lvl'], q['att_ms'], q['slope_db_s'], q['resid_ms']))
