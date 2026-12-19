#!/usr/bin/env python3
"""Time-domain probes of the production Bass V2 (engine renders): amplitude envelope shape, pitch envelope (Settle/Speed), glide, accent transient, retrigger."""
import json, sys, numpy as np
from scipy.signal import hilbert, butter, sosfiltfilt, stft
import vers_lib as V
SR = V.SR
out = {}


def env_db(y, win=0.002):
    n = int(win * SR); m = len(y) // n
    e = np.sqrt((y[:m * n].reshape(m, n) ** 2).mean(1)); return 20 * np.log10(e + 1e-12), win


def freq_track(y, f0, t0=0.0, t1=0.6):
    sos = butter(2, [f0 * 0.6, f0 * 1.6], 'band', fs=SR, output='sos'); z = hilbert(sosfiltfilt(sos, y))
    ph = np.unwrap(np.angle(z)); f = np.gradient(ph) * SR / (2 * np.pi)
    return f


print('--- amplitude envelope (F1, plain): Length -> ms to 90% of peak, hold end (-1 dB from peak) , ms from there to -20 dB, to -40 dB')
for L in (50, 100, 200, 400, 1000):
    y = V.render(V.note_spec('env', dict(Length=float(L)), secs=1.6))
    e, w = env_db(y); pk = e.max(); i90 = int(np.argmax(e > pk - 1.0)); hold_end = len(e) - 1 - int(np.argmax(e[::-1] > pk - 1.0))
    t20 = hold_end + int(np.argmax(e[hold_end:] < pk - 20)); t40 = hold_end + int(np.argmax(e[hold_end:] < pk - 40))
    print(f'  Length {L:5d}: reaches -1 dB at {i90 * w * 1000:5.1f} ms, last above -1 dB at {hold_end * w * 1000:6.1f} ms, -20 dB at +{(t20 - hold_end) * w * 1000:5.1f} ms, -40 dB at +{(t40 - hold_end) * w * 1000:5.1f} ms')
    out[f'env_{L}'] = dict(attack_ms=i90 * w * 1000, last_ms=hold_end * w * 1000, t20_ms=(t20 - hold_end) * w * 1000)
print('--- pitch envelope (Settle cents, Speed ms): measured offset from F1 (43.65 Hz) in cents at 20/60/120/250/600 ms')
for st, sp in ((100, 100), (100, 500), (-100, 100), (100, 20), (60, 250)):
    y = V.render(V.note_spec('pit', dict(Length=1500.0, Settle=float(st), Speed=float(sp)), secs=1.6)); f = freq_track(y, 43.65)
    c = lambda t: 1200 * np.log2(max(f[int(t * SR)], 1) / 43.65)
    print(f'  Settle {st:5d} Speed {sp:3d}: ', [round(c(t)) for t in (0.02, 0.06, 0.12, 0.25, 0.6)])
print('--- glide (legato, two notes F1 -> C2, Glide ms): frequency at 0/30/60/120/250 ms after the second onset (target 65.41)')
for gl in (0, 40, 120, 300):
    sp = V.note_spec('gl', dict(Length=600.0, Glide=float(gl)), secs=1.6); sp['bpm'] = 120.0; sp['length'] = 16
    sp['notes'] = [dict(step=0, semi=0, accent=False, scale=1.0), dict(step=4, semi=7, accent=False, scale=1.0)]; sp['legato'] = True
    y = V.render(sp); f = freq_track(y, 50); t1 = 4 * 0.125
    print(f'  Glide {gl:3d}: ', [round(float(f[int((t1 + t) * SR)]), 1) for t in (0.0, 0.03, 0.06, 0.12, 0.25)])
print('--- drift (cents) range at Drift 50: std of the pitch over 1.5 s')
y = V.render(V.note_spec('dr', dict(Length=1800.0, Drift=50.0), secs=2.0)); f = freq_track(y, 43.65); seg = f[int(0.3 * SR):int(1.8 * SR)]; print('  pitch std (cents):', round(float(1200 * np.log2(seg / 43.65).std()), 1), ' range', round(float(1200 * np.log2(seg.max() / seg.min())), 1))
print('--- accent transient (clean base, AccentMetalFold 1, R 2.76 / 1.41 / 2, decay 60 ms): spectral centroid (Hz, 0..4 kHz) at 5/20/60/150/400 ms')
for R_, amf, afo in ((2.76, 1.0, 0.0), (1.41, 1.0, 0.0), (2.0, 1.0, 0.0), (1.0, 0.0, 1.0)):
    y = V.render(V.note_spec('ac', dict(Length=800.0, MetalRatio=R_, AccentMetalFold=amf, AccentFocus=afo, AccentDecay=60.0, Grit=0.2, Weight=0.216), accent=True, secs=1.2))
    f_, t_, Z = stft(y, SR, nperseg=1024, noverlap=1024 - 256, nfft=8192); P = np.abs(Z) ** 2; m = (f_ > 20) & (f_ < 4000)
    cen = (f_[m, None] * P[m]).sum(0) / P[m].sum(0)
    print(f'  R {R_} MF {amf} F {afo}: ', [round(float(cen[np.argmin(abs(t_ - t))])) for t in (0.005, 0.02, 0.06, 0.15, 0.4)])
print('--- retrigger: two notes 2 steps apart, Length 1000: level dip at the second onset (dB re steady)')
sp = V.note_spec('rt', dict(Length=1000.0), secs=1.0); sp['bpm'] = 120.0; sp['notes'] = [dict(step=0, semi=0, accent=False, scale=1.0), dict(step=2, semi=0, accent=False, scale=1.0)]
y = V.render(sp); e, w = env_db(y); t = 0.25
print('  min level within 12 ms around the retrigger:', round(float(e[int((t - 0.004) / w):int((t + 0.012) / w)].min() - e[int(0.2 / w)]), 1), 'dB re the sounding level before')
