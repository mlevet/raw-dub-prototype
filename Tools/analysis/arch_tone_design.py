"""Tone design in the lab (Bass V3 step 1). (1) taper Tone u -> Hz and the exact correspondence with the lab's lp_post_hz (2) behaviour of the 4th-order low-pass when Tone MOVES (live sweep, lane step): the lab/production-style biquad pair with coefficients updated once per 32-sample tick vs per sample vs a TPT state-variable pair (3) the switch to Open. Offline, numpy only. Local only."""
import os, sys, json, math, numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); sys.argv = sys.argv[:1]
from arch_fit import *
from arch_phrases import PhraseTarget
from scipy.signal import butter, sosfilt
BASE = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison'); db = lambda x: 20 * np.log10(np.abs(x) + 1e-12)
# ---- (1) taper
F_LO, F_HI, U_OPEN = 80.0, 12800.0, 0.98
def tone_hz(u): return None if u >= U_OPEN else F_LO * (F_HI / F_LO) ** (u / U_OPEN)
def tone_u(f): return U_OPEN * math.log(f / F_LO) / math.log(F_HI / F_LO)
print('taper: 80 Hz at u=0, 12.8 kHz just below u=%.2f, Open above' % U_OPEN)
for f in (90, 130, 190.9, 400, 800, 1600, 3200, 6400, 12800): print('  %7.1f Hz  u = %.3f' % (f, tone_u(f)))
# ---- the open render (Wreck) and the lab's own filtered renders
T = PhraseTarget(3); n = int(T.dur * SR); W = dict(Weight=.216, Grit=.4, Metal=.8454, Fold=.466, Instability=1.0, MetalRatio=2.76, dec_db_s=0, rel_ms=160, glide=70, Glide=70)
op = render('A', T, build_params('A', W), 'td_open', os_=16)[:n]
class BQ:  # lab / production Biquad (bilinear Butterworth section), transposed direct form II
    def __init__(s): s.z1 = s.z2 = 0.0; s.set(1000.0)
    def set(s, f, q=0.54119610014619698, fs=SR):
        K = math.tan(math.pi * min(f, .45 * fs) / fs); r2 = 1 / q; a0 = 1 + r2 * K + K * K; s.b0 = K * K / a0; s.b1 = 2 * K * K / a0; s.b2 = s.b0; s.a1 = 2 * (K * K - 1) / a0; s.a2 = (1 - r2 * K + K * K) / a0
    def tick(s, x): y = s.b0 * x + s.z1; s.z1 = s.b1 * x - s.a1 * y + s.z2; s.z2 = s.b2 * x - s.a2 * y; return y
def run_bq(x, fc_of_sample, every):
    a, b = BQ(), BQ(); y = np.empty(len(x)); fcur = None
    for i in range(len(x)):
        if i % every == 0:
            f = fc_of_sample[i]
            if f != fcur: fcur = f; a.set(f, .54119610014619698); b.set(f, 1.3065629648763766)
        y[i] = b.tick(a.tick(x[i]))
    return y
def run_svf(x, fc_of_sample, every):  # TPT state-variable low-pass pair (Butterworth Q values), coefficients per `every` samples
    out = np.empty(len(x)); s = [[0.0, 0.0], [0.0, 0.0]]; Q = [1 / 1.0823922002923940, 1 / 2.6131259297527530]  # k = 1/Q = 2*0.5412.. -> use k = 2 cos(pi/8)*... computed below
    ks = [2 * math.sin(math.pi / 8), 2 * math.sin(3 * math.pi / 8)]; g = 0; fcur = None
    for i in range(len(x)):
        if i % every == 0 and fc_of_sample[i] != fcur:
            fcur = fc_of_sample[i]; g = math.tan(math.pi * min(fcur, .45 * SR) / SR)
        v = x[i]
        for st in range(2):
            k = ks[st]; a1 = 1 / (1 + g * (g + k)); ic1, ic2 = s[st]; v3 = v - ic2; v1 = a1 * (ic1 + g * v3); v2 = ic2 + g * v1; s[st][0] = 2 * v1 - ic1; s[st][1] = 2 * v2 - ic2; v = v2
        out[i] = v
    return out
# ---- (1b) static equivalence with the lab (lp_post_hz = 130)
lab130 = render('A', T, build_params('A', {**W, 'lp_post_hz': 130.0}), 'td_130', os_=16)[:n]
# the lab filters the voice output BEFORE the envelope; the render here is after, so compare through the lab itself: static filter in python on the open render is only a check of the biquad pair on the same signal
ref = run_bq(op.astype(float), np.full(n, 130.0), 32); print('\n(1b) python biquad pair at 130 Hz on the open render vs the lab render with lp_post_hz = 130: max |diff| %.1f dB re peak (envelope/lock order differs slightly, so not zero: informational)' % db(np.abs(ref - lab130).max() / np.abs(lab130).max()))
# ---- (2) moving Tone
t0 = 2.0; i0 = int(t0 * SR); x = op.astype(float); res = {}
def fc_sweep(dur, f1=130.0, f2=12800.0):
    f = np.full(n, f1); L = int(dur * SR); u = np.clip((np.arange(n) - i0) / L, 0, 1); return f1 * (f2 / f1) ** u
def fc_step(f1, f2): f = np.full(n, f1); f[i0:] = f2; return f
hf = butter(4, 2500, 'high', fs=SR, output='sos')
def hf_burst(y, ref_y, a, b): return float(db(np.sqrt(np.mean(sosfilt(hf, y[a:b]) ** 2) + 1e-20)))
cases = {'step 6400 -> 130 Hz': fc_step(6400.0, 130.0), 'step 130 -> 6400 Hz': fc_step(130.0, 6400.0), 'sweep 130 -> 12.8k in 0.25 s': fc_sweep(.25), 'sweep 130 -> 12.8k in 2 s': fc_sweep(2.0), 'sweep 12.8k -> 130 in 0.25 s': fc_sweep(.25, 12800.0, 130.0)}
print('\n(2) Tone moves. Metric: level (dB) of the part above 2.5 kHz in the 40 ms after the change, per method; "ideal" = per-sample coefficient update of the same biquad pair. Lower = fewer artifacts when closing; the transient must not exceed the ideal by much.')
w = slice(i0, i0 + int(.04 * SR)); 
for name, fc in cases.items():
    yi = run_bq(x[i0 - 2000:i0 + 22000], fc[i0 - 2000:i0 + 22000], 1); y32 = run_bq(x[i0 - 2000:i0 + 22000], fc[i0 - 2000:i0 + 22000], 32); ys = run_svf(x[i0 - 2000:i0 + 22000], fc[i0 - 2000:i0 + 22000], 32); a_ = 2000; b_ = 2000 + int(.04 * SR)
    seg = lambda y: float(db(np.sqrt(np.mean(sosfilt(hf, y)[a_:b_] ** 2) + 1e-20)))
    dev32 = float(db(np.abs(y32 - yi).max() / (np.abs(yi).max() + 1e-12))); devs = float(db(np.abs(ys - yi).max() / (np.abs(yi).max() + 1e-12))); pk = lambda y: float(db(np.abs(y).max()))
    res[name] = dict(hf_ideal=seg(yi), hf_bq32=seg(y32), hf_svf32=seg(ys), dev_bq32_vs_ideal=dev32, dev_svf_vs_ideal=devs, peak_ideal=pk(yi), peak_bq32=pk(y32), peak_svf=pk(ys))
    r = res[name]; print('  %-32s HF 40 ms: ideal %6.1f | biquad/32 %6.1f | TPT/32 %6.1f dB ; max deviation vs ideal: biquad/32 %6.1f, TPT/32 %6.1f dB re peak ; peak %5.1f / %5.1f / %5.1f dB' % (name, r['hf_ideal'], r['hf_bq32'], r['hf_svf32'], r['dev_bq32_vs_ideal'], r['dev_svf_vs_ideal'], r['peak_ideal'], r['peak_bq32'], r['peak_svf']))
# ---- (3) Open switch: LP at 12.8 kHz (highest position) vs bypass
y128 = run_bq(x, np.full(n, 12800.0), 32); d = y128 - x; print('\n(3) Open switch: highest filtered position (12.8 kHz) vs bypass on the Wreck render: difference %.1f dB re signal RMS, peak step %.1f dB re peak' % (db(np.sqrt(np.mean(d ** 2)) / np.sqrt(np.mean(x ** 2))), db(np.abs(d).max() / np.abs(x).max())))
# bypass step: the largest sample-to-sample jump of the difference at a switch instant
print('    largest sample-to-sample change of that difference: %.1f dB re peak (a hard switch would add at most this step)' % db(np.abs(np.diff(d)).max() / np.abs(x).max()))
# cost
import time; t = time.perf_counter(); s_ = 0.0
for _ in range(200000): K = math.tan(math.pi * 1234.5 / SR); r2 = 1 / .54; a0 = 1 + r2 * K + K * K; s_ += a0
print('\n(4) cost of one coefficient update (tan + 8 flops) in python: %.2f us (C++ about 0.05 us); once per 32 samples for two biquads that share K = negligible' % ((time.perf_counter() - t) / 200000 * 1e6))
json.dump(dict(taper=dict(f_lo=F_LO, f_hi=F_HI, u_open=U_OPEN), moving=res), open(f'{BASE}/measurements/tone_design.json', 'w'), indent=1, default=float)
