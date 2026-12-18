#!/usr/bin/env python3
"""D7 (accent scope, pattern B) and D9 (smoothing a hard Focus step) comparison renders. Offline; Source/ untouched.
  e9d_d7_d9.py E2DIR OUTDIR DEMOSCRATCH
D7: pattern B (E9b) with the accent (a) cut with the note ("per note") or (b) carrying over (what E9 and E9b did), short (0.15 s) and long (0.60 s) decays;
    same fixed bass gain, hi-hat -4 dB drum mix. Files: D7_B_{pernote,carry}_{short,long}_{bass,mix}.wav, and D7_B_AB_{short,long}_mix.wav = [per note | carry-over], 0.8 s apart.
D9: a hard step in Focus, Fold and Metal at the accent onset on a held C2 note (G6 base), smoothed by a linear ramp of 0 / 0.5 / 1 / 2 ms before the 32-sample lane (0.73 ms).
    Click = peak of the 1 kHz high-passed output in the 60 ms around the step, dB re A; rise = 10 to 90% time of the 1-5 kHz band (5 ms window) after the step, ms.
"""
import os, sys
import numpy as np
import soundfile as sf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import e6_lib as L  # noqa: E402
import e9b_patterns as E  # noqa: E402
from e9b_patterns import PATTERNS, BASS_GAIN, SR, shots, drums  # noqa: E402
from scipy.signal import butter, sosfilt

e2, out, demo = sys.argv[1:4]
L.load_m5(e2); A, _ = L.A_ref()
os.makedirs(f'{out}/wav', exist_ok=True)
pat = PATTERNS['B_mechanical_syncopation']
sh = shots(demo)
gap = np.zeros(int(0.8 * SR))
res = {}
for tn, tau in E.TAUS.items():
    for mode, gate in (('pernote', True), ('carry', False)):
        P, env = E.build(pat, tau, gate)
        y = L.render(P, A, lock='corr', comp=True, focus='vps_full', os_=8, nquad=512)['y'] * env * BASS_GAIN
        dr = drums(sh, len(y), -4.0)
        mix = np.tanh(0.9 * (y + dr))
        sf.write(f'{out}/wav/D7_B_{mode}_{tn}_bass.wav', np.tanh(0.9 * y).astype(np.float32), SR, subtype='FLOAT')
        sf.write(f'{out}/wav/D7_B_{mode}_{tn}_mix.wav', mix.astype(np.float32), SR, subtype='FLOAT')
        res[(tn, mode)] = (y, mix)
    a, b = res[(tn, 'pernote')][1], res[(tn, 'carry')][1]
    sf.write(f'{out}/wav/D7_B_AB_{tn}_mix.wav', np.concatenate([a, gap, b]).astype(np.float32), SR, subtype='FLOAT')
    d = res[(tn, 'pernote')][0] - res[(tn, 'carry')][0]
    print(f'D7 {tn}: rms difference per-note vs carry-over {10 * np.log10(np.mean(d ** 2) / np.mean(res[(tn, "carry")][0] ** 2)):.1f} dB re the carry-over bass (all notes); '
          f'peak bass {20 * np.log10(np.abs(res[(tn, "pernote")][0]).max()):+.1f} / {20 * np.log10(np.abs(res[(tn, "carry")][0]).max()):+.1f} dBFS')

# ---- D9
hp = butter(4, 1000 / (SR / 2), 'high', output='sos')
def band(y):
    z = sosfilt(butter(4, [1000 / (SR / 2), 5000 / (SR / 2)], 'band', output='sos'), y); return np.abs(z)
n = int(1.4 * SR); t = np.arange(n) / SR; t0 = 0.6
print('\nD9 hard step at C2 (G6 base): click dB re A / 10-90% rise ms of the 1-5 kHz level, for extra smoothing 0 (lane only) / 0.5 / 1 / 2 ms')
wavs = []
for nm, key, a, b_ in (('Focus 0.06 -> 0.30', 'f', 0.06, 0.30), ('Focus 0.06 -> 0.80', 'f', 0.06, 0.80), ('Fold 0.04 -> 0.30', 'w', 0.04, 0.30), ('Metal 0.2 -> 1.2', 'I', 0.2, 1.2)):
    row = f'  {nm:20}'
    for sm in (0.0, 0.5, 1.0, 2.0):
        ramp = np.clip((t - t0) / max(sm * 1e-3, 1e-9), 0, 1) if sm > 0 else (t >= t0).astype(float)
        kw = dict(g=0.4, R=1.41, I=0.2, w=0.04, sig=0.05, f=0.06); kw[key] = a + (b_ - a) * ramp
        P = L.const(n, f0=65.41, **kw)
        y = L.render(P, A, lock='corr', comp=True, focus='vps_full', os_=8, nquad=512)['y']
        seg = slice(int((t0 - 0.03) * SR), int((t0 + 0.03) * SR))
        click = 20 * np.log10(np.abs(sosfilt(hp, y)[seg]).max() / A + 1e-12)
        bd = band(y)[int((t0 - 0.002) * SR):int((t0 + 0.08) * SR)]
        base, top = np.median(band(y)[int((t0 - 0.05) * SR):int((t0 - 0.002) * SR)]), np.percentile(bd, 99)
        lv = (bd - base) / max(top - base, 1e-9)
        i10, i90 = np.argmax(lv > 0.1), np.argmax(lv > 0.9)
        row += f' | {click:6.1f} / {max(i90 - i10, 0) / SR * 1000:5.1f}'
        if key == 'f' and b_ == 0.80:
            wavs.append(np.tanh(0.9 * y[int(0.45 * SR):int(0.95 * SR)] * BASS_GAIN))
    print(row)
sf.write(f'{out}/wav/D9_focus_step_0_0.5_1_2ms.wav', np.concatenate([np.concatenate([w, np.zeros(int(0.5 * SR))]) for w in wavs]).astype(np.float32), SR, subtype='FLOAT')
print('D9 file: D9_focus_step_0_0.5_1_2ms.wav = Focus 0.06 -> 0.80 hard step, extra smoothing 0 | 0.5 | 1 | 2 ms, 0.5 s apart')
