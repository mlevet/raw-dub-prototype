#!/usr/bin/env python3
"""P3: parity of the production BassVoice (via RawDubRender) with the offline prototype, and the D3 infrasonic measurement.
  p3_parity_d3.py E2DIR RENDER_BIN OUTDIR
Production settings are the NORMALISED sliders; the offline model gets the same settings through the same tapers (read from Source/BassV2Tables.h).
Parity: H1 line (dB), H2..H6 (dB), 1-5 kHz band share (dB). D3: energy 2 Hz..0.6 f0 re the fundamental, absolute energy below 20 Hz re full scale."""
import os, re, subprocess, sys
import numpy as np, soundfile as sf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import e6_lib as L

e2, binp, out = sys.argv[1:4]
os.makedirs(out, exist_ok=True)
from scipy.signal import butter
L.load_m5(e2); A, _ = L.A_ref(); SR = 44100
L.SOS_HP = butter(4, 25 / (SR / 2), 'high', output='sos')   # D3 (approved): the production high-pass, 4th order 25 Hz
src = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../Source/BassV2Tables.h')).read()
def tab(n):
    m = re.search(r'k%sTaper\[33\] = \{([^}]*)\}' % n, src); return np.array([float(x.strip().rstrip('f')) for x in m.group(1).split(',')])
T = {k: tab(k) for k in ('Fold', 'Focus', 'Metal', 'Instab')}
tp = lambda k, u: float(np.interp(u * 32, np.arange(33), T[k]))
GAIN = 0.209 * 10 ** (6 / 20)                                         # Normal step: voiceGain * 0.85 (E9 gain + the approved 6 dB)

SET = {
    'default':  dict(),
    'edge':     dict(metal=0.026, fold=0.208, instability=0.362, focus=0.534),
    'heavy':    dict(weight=0.5, grit=0.6),
    'metal':    dict(metal=0.61, fold=0.67, instability=0.3),
    'vps+fold': dict(focus=0.6, fold=0.4),
    'metal I=0': dict(metal=0.61, fold=0.67),
    'all high': dict(weight=1.0, grit=1.0, focus=1.0, fold=1.0, metal=1.0, instability=1.0),
}
NOTES = {'B0': 30.87, 'E1': 41.20, 'C2': 65.41, 'C5': 523.25, 'C7': 2093.0}
DEF = dict(weight=0.216, grit=0.4, focus=0.0, fold=0.0, metal=0.0, instability=0.0)

def prod(name, st, f0):
    wav = f'{out}/{name}_{int(f0)}.wav'
    args = [binp, 'bass', wav, '--bpm', '15', '--pattern', 'x', '--loops', '1', '--tail', '1.2', 'tune=%g' % f0, 'volume=1', 'length=1900'] + [f'{k}={v}' for k, v in st.items()]
    subprocess.run(args, check=True, capture_output=True)
    y, sr = sf.read(wav); y = y.mean(1) if y.ndim > 1 else y
    return y

def lines(y, f0, a=0.5, b=1.6):
    seg = y[int(a * SR):int(b * SR)]; w = np.kaiser(len(seg), 14.0)
    X = np.abs(np.fft.rfft(seg * w, 1 << 18)) * 2 / w.sum(); fr = np.fft.rfftfreq(1 << 18, 1 / SR)
    amp = lambda f: X[(np.abs(fr - f) < max(1.0, 0.04 * f0))].max() if f < SR / 2 - 200 else 0.0
    P = (X ** 2)
    return [amp(f0 * h) for h in range(1, 7)], 10 * np.log10(P[(fr > 1000) & (fr < 5000)].sum() / P[fr > 20].sum() + 1e-20), X, fr

rows = []
print('%-9s %-5s %7s %7s %7s | %8s %8s %9s | %s' % ('setting', 'note', 'H1 dB', 'maxHd', 'band dB', 'sub<.6f0', 'sub<20Hz', 'peak/A', 'verdict'))
for sn, st in SET.items():
    for nn, f0 in NOTES.items():
        if sn != 'all high' and nn in ('C5', 'C7') and sn not in ('default', 'metal', 'vps+fold'): continue
        full = dict(DEF); full.update(st)
        y = prod(sn.replace(' ', '_').replace('+', '_'), st, f0)
        yo = L.render(L.const(int(1.9 * SR) + 1, f0=f0, b=1.5 * full['weight'] ** 2, g=full['grit'], w=tp('Fold', full['fold']), f=tp('Focus', full['focus']),
                              I=tp('Metal', full['metal']), sig=tp('Instab', full['instability']), R=1.41), A, lock='corr', comp=True, focus='vps_full', os_=8, nquad=512)['y'] * GAIN
        lp, bp, X, fr = lines(y[:int(1.9 * SR)], f0); lo, bo, _, _ = lines(yo, f0)
        h1 = 20 * np.log10(lp[0] / lo[0]); hd = max([abs(20 * np.log10(max(a, 1e-12) / max(b, 1e-12))) for a, b in zip(lp[1:4], lo[1:4]) if b > 1e-5 * lo[0]] + [0.0])
        P = X ** 2; fund = lp[0] ** 2
        sub = 10 * np.log10(P[(fr > 2) & (fr < 0.6 * f0)].sum() / fund + 1e-20)
        sub20 = 10 * np.log10(P[(fr > 2) & (fr < 20)].sum() + 1e-20)      # absolute: re full scale (amplitude spectrum squared)
        band = (fr > 2) & (fr < 0.6 * f0); fpk = fr[band][np.argmax(X[band])]
        pk = 20 * np.log10(np.abs(y).max() / (GAIN * A))
        ok = abs(h1) < 0.1 and hd < 1.0 and abs(bp - bo) < 1.5
        mod = sn in ('default', 'edge', 'heavy', 'vps+fold') and nn in ('B0', 'E1', 'C2')
        print('%-9s %-5s %+7.3f %7.2f %+7.2f | %8.1f %8.1f %+9.2f | peak sub line %5.1f Hz (%.2f f0) | %s%s' % (sn, nn, h1, hd, bp - bo, sub, sub20, pk, fpk, fpk / f0, 'parity ok' if ok else 'PARITY?', '  [moderate: D3 criterion %s]' % ('met' if sub <= -20 else 'NOT met') if mod else ''))
