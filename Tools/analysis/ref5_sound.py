#!/usr/bin/env python3
"""Per-pitch averaged note anatomy (amplitude, pitch and harmonic evolution),
inharmonic fraction, floor between notes, stereo.   ref5_sound.py KEY [--t0 --t1] [--min 8]"""
import sys, os, json, argparse
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ref5_lib import *
import matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt

ap = argparse.ArgumentParser(); ap.add_argument('key'); ap.add_argument('--t0', type=float, default=0)
ap.add_argument('--t1', type=float, default=1e9); ap.add_argument('--min', type=int, default=8)
ap.add_argument('--tag', default='')
a = ap.parse_args()
J = json.load(open(f'{W}/analysis/{a.key}/notes_full.json'))
notes = [n for n in J['notes'] if a.t0 <= n['t'] < a.t1 and n['dur'] > .08]
b, sr = load(a.key, 'bass'); o, _ = load(a.key, 'orig')
bs, _ = load(a.key, 'bass', mono=False)
# cluster by rounded semitone of f0
cl = {}
for n in notes:
    m = int(round(69 + 12 * np.log2(n['f0'] / 440)))
    cl.setdefault(m, []).append(n)
TT = np.array([0, 10, 20, 40, 70, 100, 150, 250, 400]) / 1000.0
fig, axs = plt.subplots(2, 1, figsize=(13, 8))
print(f'== {a.key}  ({a.t0:.0f}-{min(a.t1, len(b)/sr):.0f}s)  pitch clusters with >= {a.min} notes')
for m, ns in sorted(cl.items()):
    if len(ns) < a.min: continue
    fm = np.median([n['f0'] for n in ns]); dm = np.median([n['dur'] for n in ns])
    sel = [n for n in ns if abs(n['dur'] - dm) < .2 * dm]
    if len(sel) < 4: sel = ns
    f_env = {k: [] for k in range(1, 6)}; fr = []; inh = []; flo = []; brd = []
    L = int(.7 * sr); P = int(.03 * sr)
    for n in sel[:60]:
        s = int(n['t'] * sr)
        if s - P < 0 or s + L > len(b): continue
        seg = b[s - P:s + L]
        for k in range(1, 6):
            e = envdb(bp(seg, sr, fm * k * .8, fm * k * 1.2, 3), sr, 8)
            f_env[k].append(e[P:P + L])
        brd.append(envdb(lp(seg, sr, 220), sr, 6)[P:P + L])
        f, amp, _ = inst_freq(seg, sr, fm * .6, fm * 1.8, 10)
        fr.append(f[P:P + L])
        # inharmonic fraction mid-note
        mid = b[s + int(.3 * n['dur'] * sr):s + int(.85 * n['dur'] * sr)]
        if len(mid) > int(.05 * sr):
            N = len(mid); nf = 1 << int(np.ceil(np.log2(N * 4)))
            S = np.abs(np.fft.rfft(mid * np.hanning(N), nf)) ** 2; F = np.fft.rfftfreq(nf, 1 / sr)
            fo = n['f0']; band = (F > 25) & (F < 500)
            harm = np.zeros_like(F, bool)
            for k in range(1, 12): harm |= abs(F - k * fo) < max(.06 * fo, 3 * sr / N)
            inh.append(10 * np.log10(S[band & ~harm].sum() / S[band].sum() + 1e-12))
    if not f_env[1]: continue
    mean = {k: np.mean(f_env[k], 0) for k in f_env}
    ref = mean[1].max(); t = np.arange(L) / sr
    fmean = np.median(fr, 0)
    nm = note_name(fm)[0]
    idx = (TT * sr).astype(int)
    print(f'-- {nm} (f0 median {fm:.1f} Hz), {len(ns)} notes, {len(sel)} of median duration {dm*1000:.0f} ms (used up to 60)')
    print('   t(ms)      ' + ' '.join('%6d' % (x * 1000) for x in TT))
    print('   H1 dB      ' + ' '.join('%6.1f' % (mean[1][i] - ref) for i in idx))
    for k in (2, 3, 4, 5):
        print(f'   H{k} re H1   ' + ' '.join('%6.1f' % (mean[k][i] - mean[1][i]) for i in idx))
    print('   f0 Hz      ' + ' '.join('%6.1f' % fmean[i] for i in idx))
    bm = np.mean(brd, 0); pkb = bm.max(); ip = int(np.argmax(bm))
    i20 = np.where(bm[:ip] < pkb - 20)[0]; i3 = np.where(bm[:ip] < pkb - 3)[0]
    rise = (i3[-1] - i20[-1]) / sr * 1000 if len(i20) and len(i3) else float('nan')
    print('   broadband (<220 Hz, 6 ms) envelope: -20->-3 dB rise %.0f ms, peak at %.0f ms, level at 100/250/400 ms: %.1f %.1f %.1f dB re peak (period %.0f ms)' % (rise, ip / sr * 1000, bm[int(.1*sr)] - pkb, bm[int(.25*sr)] - pkb, bm[int(.4*sr)] - pkb, 1000 / fm))
    print('   inharmonic fraction of 25-500 Hz power mid-note: median %.1f dB' % np.median(inh))
    axs[0].plot(t * 1000, mean[1] - ref, label=f'{nm} H1'); axs[0].plot(t * 1000, mean[2] - ref, '--', lw=.8)
    axs[1].plot(t * 1000, fmean, label=nm)
axs[0].set_title(f'{a.key}: average H1 (solid) and H2 (dashed) envelope per pitch, aligned on note start (dB)'); axs[0].set_ylim(-40, 3); axs[0].legend(fontsize=7)
axs[1].set_title('median instantaneous f0 (Hz) after note start'); axs[1].set_xlabel('ms after note start'); axs[1].legend(fontsize=7)
for ax in axs: ax.set_xlim(-30, 700); ax.axvline(0, c='k', lw=.4)
plt.tight_layout(); plt.savefig(f'{W}/plots/{a.key}_anatomy{a.tag}.png', dpi=60)
# floor between notes and stereo
ts = np.array([n['t'] for n in notes]); de = np.array([n['dur'] for n in notes])
lo = lp(b, sr, 130); e = envdb(lo, sr, 14); refl = np.percentile(e, 98)
gaps = []
for i in range(len(ts) - 1):
    g0, g1 = ts[i] + de[i] + .08, ts[i + 1] - .02
    if g1 - g0 > .08: gaps.append(np.median(e[int(g0 * sr):int(g1 * sr)]) - refl)
if gaps: print('floor in gaps >100 ms (stem low band, dB re peak): median %.1f, 10th pct %.1f, n=%d' % (np.median(gaps), np.percentile(gaps, 10), len(gaps)))
for nmx, y in (('bass stem', bs), ('original', load(a.key, 'orig', mono=False)[0])):
    s0, s1 = int(a.t0 * sr), int(min(a.t1, a.t0 + 60, len(y) / sr) * sr)
    for lo_, hi_ in ((25, 150), (150, 600)):
        L_ = bp(y[s0:s1, 0], sr, lo_, hi_); R_ = bp(y[s0:s1, 1], sr, lo_, hi_)
        M = (L_ + R_) / 2; S_ = (L_ - R_) / 2
        c = np.corrcoef(L_, R_)[0, 1]
        print(f'stereo {nmx} {lo_}-{hi_} Hz: L/R corr {c:.3f}, side/mid {20*np.log10(np.sqrt((S_**2).mean())/np.sqrt((M**2).mean())+1e-12):.1f} dB')
