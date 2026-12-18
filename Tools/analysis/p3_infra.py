#!/usr/bin/env python3
"""P3 / D3: infrasonic protection candidates, offline (e6_lib, corr lock, 8x). Candidate = the high-pass after the lock (the Sub Lock compensation uses the same filter's response at f0).
  p3_infra.py E2DIR
Sub = energy 2 Hz..0.6 f0 re the fundamental; <20 Hz = absolute (dB, amplitude re 1, fundamental 0.234); comp = gain the lock must inject at f0 (1/|H(f0)|)."""
import os, sys
import numpy as np
from scipy.signal import butter, sosfreqz
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import e6_lib as L
L.load_m5(sys.argv[1]); A, _ = L.A_ref(); SR = L.SR; N = int(1.9 * SR)
CAND = {'A  2nd order 20 Hz (now)': (2, 20), 'C1 4th order 20 Hz': (4, 20), 'C2 4th order 25 Hz': (4, 25), 'C3 2nd order 30 Hz': (2, 30), 'C4 4th order 30 Hz': (4, 30)}
SET = {'Edge (G6)': dict(I=0.2, w=0.04, sig=0.05, f=0.06), 'Metal preset': dict(I=1.0, w=0.15)}
print('%-22s %-13s %-4s %7s %8s %9s %8s %7s %9s' % ('candidate', 'setting', 'note', 'comp dB', 'sub dB', '<20Hz abs', 'H1 err', 'H2 dB', 'peak/A'))
ref = {}
for cn, (order, fc) in CAND.items():
    L.SOS_HP = butter(order, fc / (SR / 2), 'high', output='sos')
    for sn, st in SET.items():
        for nn, f0 in (('B0', 30.87), ('E1', 41.20), ('C2', 65.41)):
            y = L.render(L.const(N, f0=f0, g=0.4, b=0.07, R=1.41, **st), A, lock='corr', comp=True, focus='vps_full', os_=8, nquad=512)['y'] * 0.209
            seg = y[int(.5 * SR):int(1.6 * SR)]; w = np.kaiser(len(seg), 14.0)
            X = np.abs(np.fft.rfft(seg * w, 1 << 18)) * 2 / w.sum(); fr = np.fft.rfftfreq(1 << 18, 1 / SR); P = X ** 2
            amp = lambda f: X[np.abs(fr - f) < max(1.0, .04 * f0)].max()
            h1 = amp(f0); h2 = amp(2 * f0)
            _, hh = sosfreqz(L.SOS_HP, worN=[f0], fs=SR)
            sub = 10 * np.log10(P[(fr > 2) & (fr < .6 * f0)].sum() / h1 ** 2 + 1e-20); s20 = 10 * np.log10(P[(fr > 2) & (fr < 20)].sum() + 1e-20)
            key = (sn, nn); ref.setdefault(key, h2)
            print('%-22s %-13s %-4s %+7.2f %8.1f %9.1f %+8.3f %+7.2f %+9.2f' % (cn, sn, nn, -20 * np.log10(abs(hh[0])), sub, s20, 20 * np.log10(h1 / (0.209 * A)), 20 * np.log10(h2 / ref[key]), 20 * np.log10(np.abs(y).max() / (.209 * A))))
