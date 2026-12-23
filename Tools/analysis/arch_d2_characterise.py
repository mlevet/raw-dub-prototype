"""D2: what F has that A lacks. Per reference (truthg, prowling, tnt): stem vs A vs F renders (matched wavs from the fits). Per note (gate >= 0.15 s): harmonic ladder H2..H6 re H1 in a 100-220 ms window after onset, onset click (>400 Hz RMS first 30 ms re same band 100-220 ms and re total), low-end share, crest factor, level wobble. Local only."""
import os, sys, json, numpy as np, soundfile as sf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); sys.argv = sys.argv[:1]
import importlib
from arch_fit import *
from scipy.signal import butter, sosfiltfilt
B = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison')
def setup(key):
    if key == 'prowling': import arch_prowling_run
    elif key == 'tnt': import arch_tnt_run
    elif key == 'truthg': import arch_truthg_run
    return Target(key)
rd = lambda p: (lambda y: y if y.ndim == 1 else y[:, 0])(sf.read(p)[0])
db = lambda x: 20 * np.log10(x + 1e-12)
hp = butter(4, 400, 'high', fs=SR, output='sos'); N = 1 << 15; fr = np.fft.rfftfreq(N, 1 / SR)
def harm(y, f0, a, b):
    x = y[int(a * SR):int(b * SR)]; S = np.abs(np.fft.rfft(x * np.hanning(len(x)), N)); out = []
    for k in range(1, 7):
        m = (fr > k * f0 * .94) & (fr < k * f0 * 1.06); out.append(S[m].max() if m.any() else 1e-9)
    return db(np.array(out)) - db(out[0])
def measure(y, T, L):
    H = []; clk = []; clkt = []; low = []
    yh = sosfiltfilt(hp, y); sl = lambda z, a, b: np.sqrt(np.mean(z[int(a * SR):int(b * SR)] ** 2) + 1e-14)
    for q in T.notes:
        t = q['t'] - 1; g = q['gate']
        if g < .15 or t + .22 > L / SR or t < 0: continue
        H.append(harm(y, q['freq'], t + .10, t + min(.22, g)))
        clk.append(db(sl(yh, t, t + .03)) - db(sl(yh, t + .10, t + .22))); clkt.append(db(sl(yh, t, t + .03)) - db(sl(y, t + .10, t + .22)))
        x = y[int((t + .1) * SR):int((t + .22) * SR)]; S = np.abs(np.fft.rfft(x * np.hanning(len(x)), N)) ** 2; low.append(10 * np.log10(S[(fr < 65)].sum() / S.sum()))
    H = np.array(H); act = np.abs(y) > 10 ** (-40 / 20) * np.abs(y).max()
    return dict(n=len(H), ladder=np.median(H, 0)[1:].tolist(), click_rel_hf=float(np.median(clk)), click_re_body=float(np.median(clkt)), low65=float(np.median(low)), crest=float(db(np.abs(y).max()) - db(np.sqrt(np.mean(y[act] ** 2)))))
rows = {}
for key in ('truthg', 'prowling', 'tnt'):
    T = setup(key); L = len(T.ref); V = {'stem': T.ref}
    for a in 'AF': V[a] = rd(f'{B}/individual_renders/{key}_{a}_matched.wav')[:L]
    rows[key] = {k: measure(v, T, L) for k, v in V.items()}
    print(key, 'notes used', rows[key]['stem']['n'])
    for k, m in rows[key].items(): print('  %-4s ladder H2..H6 re H1 (dB): %s | HF click re HF sustain %+.1f, re body %+.1f dB | share <65 Hz %.1f dB | crest %.1f dB' % (k, ' '.join('%+5.1f' % v for v in m['ladder']), m['click_rel_hf'], m['click_re_body'], m['low65'], m['crest']))
json.dump(rows, open(f'{B}/measurements/d2_characterisation.json', 'w'), indent=1, default=float)
