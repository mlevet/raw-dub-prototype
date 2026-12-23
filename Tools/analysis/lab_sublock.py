"""Sub Lock study (lab voice, production DSP otherwise). Conditions: lock (production), reduced lock (lockMix .5), unlocked (lockMix 0), and compensation exponent
alpha 1 / .5 / 0 (alpha scales the analytic 25 Hz high-pass compensation inside the lock target). All numbers are gain-matched where stated."""
import os, sys, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from lab_lib import *
from ref5_lib import lp, harmonics
from scipy.signal import welch

PITCH = dict(B0=30.87, E1=41.20, F1=43.65, G1=49.0, A1=55.0, C2=65.41, E2=82.41, G2=98.0)
COND = [('lock 1.0 (production)', dict()), ('lock 0.5', dict(lockMix=.5)), ('unlocked', dict(lockMix=0)),
        ('comp a=.5', dict(compAlpha=.5)), ('comp a=0', dict(compAlpha=0.0)), ('unlocked, comp 0', dict(lockMix=0, compAlpha=0.0))]
TIMB = {'sine-ish W.9 G.05': dict(Weight=.9, Grit=.05), 'ladder W.22 G.45': dict(Weight=.222, Grit=.454), 'W.5 G.9': dict(Weight=.5, Grit=.9), 'W.7 G.1 Fold.17': dict(Weight=.7, Grit=.1, Fold=.173, MetalRatio=4.0)}


def one(f, G, gate=.9, secs=1.3):
    y, e = run_lab([dict(t=.1, gate=gate, freq=f, level=.85)], secs, dict(DEFAULTS, **G), 'sl')
    return y


def metrics(y, f):
    a, b = int(.45 * SR), int(.95 * SR); seg = y[a:b]
    h = harmonics(seg, SR, f, 6)
    s = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), 1 << 18)); fr = np.fft.rfftfreq(1 << 18, 1 / SR)
    h1 = s[(fr > f * .97) & (fr < f * 1.03)].max()
    ref = 1.0
    sub20 = 20 * np.log10(np.sqrt(np.sum(s[fr < 20] ** 2)) / np.sqrt(np.sum(s[(fr > 20) & (fr < 400)] ** 2)) + 1e-12)
    return dict(h1=20 * np.log10(h1 + 1e-12), harm=h[1:], rms=20 * np.log10(np.sqrt(np.mean(seg ** 2)) + 1e-12), peak=20 * np.log10(np.abs(y).max() + 1e-12), sub20=sub20)


out = {}
print('== S1 level across the registers B0..G2 at fixed timbre (W.222 G.454): spread of H1 and RMS (dB), peak, sub-20 Hz re 20-400 Hz (dB)')
for cname, cg in COND:
    rows = {p: metrics(one(f, dict(TIMB['ladder W.22 G.45'], **cg)), f) for p, f in PITCH.items()}
    h1 = np.array([r['h1'] for r in rows.values()]); rms = np.array([r['rms'] for r in rows.values()])
    print('  %-22s H1 range %5.1f dB (sd %.1f) | RMS range %5.1f dB | worst peak %5.1f dBFS | sub20 worst %6.1f dB | H1 by pitch: %s' % (cname, np.ptp(h1), h1.std(), np.ptp(rms), max(r['peak'] for r in rows.values()), max(r['sub20'] for r in rows.values()), ' '.join('%s%+.1f' % (p, v - h1[0]) for p, v in zip(rows, h1))))
    out[cname] = dict(h1=h1.tolist(), rms=rms.tolist())

print('== S2 timbre change at fixed pitch (E1, F1, C2, G2): H1 level and RMS change when the timbre sliders move, per condition (dB re the first timbre; spread = max-min over the four timbres)')
for cname, cg in COND:
    parts = []
    for pn in ('E1', 'F1', 'C2', 'G2'):
        h1 = []; rms = []
        for tn, tg in TIMB.items():
            m = metrics(one(PITCH[pn], dict(tg, **cg)), PITCH[pn]); h1.append(m['h1']); rms.append(m['rms'])
        parts.append('%s H1 %4.1f / RMS %4.1f' % (pn, np.ptp(h1), np.ptp(rms)))
    print('  %-22s ' % cname + ' | '.join(parts))

print('== S3 harmonic ladder (H2..H4 re H1) at the same slider values, W.222 G.454, per condition and pitch: does the lock change the timbre across registers?')
for cname, cg in COND[:3] + COND[4:5]:
    print('  %-22s ' % cname + ' | '.join('%s %s' % (p, ' '.join('%5.1f' % v for v in metrics(one(PITCH[p], dict(TIMB['ladder W.22 G.45'], **cg)), PITCH[p])['harm'][:3])) for p in ('B0', 'F1', 'C2', 'G2')))

print('== S4 attack and retrigger (F1): 10-90 % rise (ms), click ratio at a same-pitch retrigger 150 ms later, and at a fifth up legato (Glide 0)')
def amp(y):
    from scipy.signal import hilbert
    e = np.abs(hilbert(lp(y, SR, 220))); k = int(.0025 * SR); return np.convolve(e, np.ones(k) / k, 'same')
for cname, cg in COND:
    y = one(PITCH['F1'], dict(TIMB['ladder W.22 G.45'], **cg)); e = amp(y); pl = np.median(e[int(.5 * SR):int(.9 * SR)]); seg = e[int(.1 * SR):int(.6 * SR)] / pl
    rise = (np.argmax(seg > .9) - np.argmax(seg > .1)) / SR * 1000
    G = dict(DEFAULTS, **dict(TIMB['ladder W.22 G.45'], **cg))
    y2, _ = run_lab([dict(t=.1, gate=.3, freq=43.65), dict(t=.25, gate=.3, freq=43.65)], 1.0, G, 'sl2'); d = np.abs(np.diff(y2)); a = int(.25 * SR); c1 = d[a - 130:a + 130].max() / d[a - 3500:a - 1300].max()
    y3, _ = run_lab([dict(t=.1, gate=.5, freq=43.65), dict(t=.4, gate=.5, freq=65.41, legato=True)], 1.2, G, 'sl3'); d = np.abs(np.diff(y3)); a = int(.4 * SR); c2 = d[a - 130:a + 130].max() / d[a - 3500:a - 1300].max()
    print('  %-22s rise %3.0f ms | retrigger click %.2f | legato fifth click %.2f' % (cname, rise, c1, c2))

print('== S5 dynamic response: Grit swept 0.05 -> 0.95 during one 1.2 s E1 note (Weight .3). Max deviation of the H1 band and of total RMS (50 ms windows) from their means')
for cname, cg in COND:
    G = dict(DEFAULTS, Weight=.3, **cg)
    y, _ = run_lab([dict(t=.1, gate=1.2, freq=41.2, level=.85, extra={})], 1.6, dict(G, Grit=.05), 'sl4')
    # sweep emulated by concatenating 8 notes? use per-note override of G with legato notes to move Grit stepwise
    notes = [dict(t=.1 + .15 * i, gate=.15, freq=41.2, level=.85, legato=True, extra=dict(G=.05 + .9 * i / 7)) for i in range(8)]
    y, _ = run_lab(notes, 1.6, G, 'sl5'); rms = []; h1 = []
    for i in range(8):
        a = int((.1 + .15 * i + .07) * SR); seg = y[a:a + int(.07 * SR)]; rms.append(20 * np.log10(np.sqrt(np.mean(seg ** 2)) + 1e-12))
        s = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), 1 << 16)); fr = np.fft.rfftfreq(1 << 16, 1 / SR); h1.append(20 * np.log10(s[(fr > 38) & (fr < 45)].max() + 1e-12))
    print('  %-22s RMS range over the sweep %4.1f dB | H1 band range %4.1f dB' % (cname, np.ptp(rms), np.ptp(h1)))
