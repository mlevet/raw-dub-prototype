"""Timing check of a transcription against the reference envelope: for each note, onset/offset on the rising/falling edges (3 ms envelope, 300 Hz low-pass, -12 dB) vs transcribed times; envelope correlation of the fitted F render with the reference. usage: timing_check.py kitachi|nomadix2"""
import sys, json, os, numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); key = sys.argv[1]; sys.argv = sys.argv[:1]
if key == 'nomadix2': import arch_nomadix2_run as M
elif key == 'truthg': import arch_truthg_run as M
else: M = None
from arch_fit import *
from scipy.signal import butter, sosfiltfilt
T = Target(key); OUTD = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison/measurements/fits')
sos = butter(4, 300, fs=SR, output='sos'); n3 = int(.003 * SR); e = np.sqrt(np.convolve(sosfiltfilt(sos, T.ref) ** 2, np.ones(n3) / n3, 'same')); db = lambda x: 20 * np.log10(x + 1e-12); TH = -12
notes = sorted(T.notes, key=lambda q: q['t']); rows = []
for i, q in enumerate(notes):
    t = q['t'] - PRE; dur = q['gate']; a = max(0, int(t * SR)); b = min(len(e) - 1, int((t + dur) * SR))
    if b - a < int(.03 * SR): continue
    pk = np.percentile(e[a:b], 90); th = pk * 10 ** (TH / 20); pre = e[max(0, a - int(.04 * SR)):a + 1]; gap = db(np.mean(pre)) < db(pk) - 9
    lo = max(0, a - int(.12 * SR)); hi = min(len(e) - 1, a + int(.15 * SR)); seg = e[lo:hi] > th; k = np.argmax(seg) if seg.any() else 0; on = (lo + k) / SR
    nxt = notes[i + 1]['t'] - PRE if i + 1 < len(notes) else None
    lo2 = int(max(on, t) * SR + .03 * SR); hi2 = min(len(e), int(((nxt if nxt else t + dur) + .15) * SR)); idx = np.where(e[lo2:hi2] > th)[0]
    if len(idx): r = idx[0]; 
    else: continue
    for j in idx[1:]:
        if j - r <= int(.012 * SR): r = j
        else: break
    end = (lo2 + r) / SR; rows.append((t, dur, on, end, gap))
R = np.array(rows, dtype=float); gap = R[:, 4] > 0
don = 1e3 * (R[:, 2] - R[:, 0]); dend = 1e3 * ((R[:, 3]) - (R[:, 0] + R[:, 1]))
print(key, 'notes checked', len(R), 'after a dip', int(gap.sum()))
print('onset (ref edge - transcribed), notes after a dip: median %+.0f ms, abs mean %.0f, share |d|>25 ms %.2f' % (np.median(don[gap]), np.mean(np.abs(don[gap])), np.mean(np.abs(don[gap]) > 25)))
print('offset (ref falling edge - transcribed end): median %+.0f ms, abs mean %.0f, share |d|>50 ms %.2f' % (np.median(dend), np.mean(np.abs(dend)), np.mean(np.abs(dend) > 50)))
print('per note (t, dur, onset diff ms, end diff ms, after dip):'); print(' '.join('(%.2f,%.2f,%+.0f,%+.0f,%d)' % (R[i, 0], R[i, 1], don[i], dend[i], gap[i]) for i in range(len(R))))
f = json.load(open(f'{OUTD}/{key}.json'))['P2_F']['params']; y = render('F', T, build_params('F', f), 'dbg_tc_F', os_=8)[:len(T.ref)]
def E(x): x = sosfiltfilt(sos, x); en = np.sqrt(np.convolve(x * x, np.ones(int(.01 * SR)) / int(.01 * SR), 'same')); return np.clip(20 * np.log10(en / en.max() + 1e-6), -40, 0)
print('F render vs ref envelope: corr %.3f, mean |dB diff| %.1f' % (np.corrcoef(E(T.ref), E(y))[0, 1], np.mean(np.abs(E(T.ref) - E(y)))))
