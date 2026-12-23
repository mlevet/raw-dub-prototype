"""Blind test 8: even-harmonic content of D reduced in steps (0, -6, -12 dB, removed) by a pitch-synchronous half-period filter, nothing else changed.
Four phrases, five candidates per file, one hidden duplicate for repeatability. Experimental [X]."""
import os, sys, json, shutil, copy
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from arch_fit import *
from arch_phrases import PhraseTarget, PHR
import soundfile as sf
BASE = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison'); FITS = f'{BASE}/measurements/fits'; SEED = 20270216; OUT = os.path.expanduser('~/Desktop/RawDub Blind Test 9')
def fade(y, ms=8):
    n = int(ms * 1e-3 * SR); y = y.copy(); r = np.linspace(0, 1, n); y[:n] *= r; y[-n:] *= r[::-1]; return y
def ts(s): return '%d:%05.2f' % (s // 60, s % 60)
def wr(p, y): os.makedirs(os.path.dirname(p), exist_ok=True); sf.write(p, y.astype(np.float32), SR, subtype='PCM_24')
def f0_curve(T, n, glide_ms):
    f = np.zeros(n); notes = T.notes
    for i, nt in enumerate(notes):
        a = int((nt['t'] - PRE) * SR); b = int((notes[i + 1]['t'] - PRE) * SR) if i + 1 < len(notes) else n; f[max(0, a):b] = nt['freq']
    f[f == 0] = notes[0]['freq']
    if glide_ms: k = int(glide_ms * 1e-3 * SR); f = np.convolve(np.pad(f, (k, k), mode='edge'), np.ones(k) / k, 'same')[k:-k]
    return f
def cubic(y, pos):
    i = np.floor(pos).astype(int); t = pos - i; ii = np.clip(np.stack([i - 1, i, i + 1, i + 2]), 0, len(y) - 1); p0, p1, p2, p3 = y[ii[0]], y[ii[1]], y[ii[2]], y[ii[3]]
    return p1 + .5 * t * (p2 - p0 + t * (2 * p0 - 5 * p1 + 4 * p2 - p3 + t * (3 * (p1 - p2) + p3 - p0)))
def even_reduce(y, f0, g):
    """y' = y - (1-g) * e,  e = (y(t) + y(t + T/2)) / 2 holds the even harmonics of a periodic signal; g = remaining gain of the even harmonics"""
    if g == 1: return y
    idx = np.arange(len(y)); e = .5 * (y + cubic(y, idx + SR / (2 * f0))); return y - (1 - g) * e
def h_level(y, T, k):  # mean level of harmonic k re H1 over the steady part of notes >= .3 s
    out = []
    for nt in T.notes:
        if nt['gate'] < .3: continue
        a = int((nt['t'] - PRE + .12) * SR); b = int((nt['t'] - PRE + nt['gate']) * SR); s = y[a:b]; w = np.hanning(len(s)); N = 1 << int(np.ceil(np.log2(len(s))) + 2); S = np.abs(np.fft.rfft(s * w, N)); fr = np.fft.rfftfreq(N, 1 / SR)
        L = lambda f: 20 * np.log10(S[np.abs(fr - f) < .03 * f].max() + 1e-12); out.append(L(k * nt['freq']) - L(nt['freq']))
    return float(np.mean(out))
def gate_w(T, n):
    t = np.arange(n) / SR; w = np.zeros(n)
    for nt in T.notes:
        t0 = nt['t'] - PRE; P = 1.0 / nt['freq']; w = np.maximum(w, np.interp(t, [t0 - 1, t0 + 1.5 * P, t0 + 3 * P, t0 + nt['gate'] - .5 * P, t0 + nt['gate'] + .05], [0, 0, 1, 1, 0]))
    return w
def pre_echo(y, T):  # energy in the 25 ms before each onset relative to the note's peak (dB), mean over notes
    out = []
    for nt in T.notes:
        a = int((nt['t'] - PRE) * SR)
        if a < int(.03 * SR): continue
        pre = y[max(0, a - int(.025 * SR)):a]; pk = np.abs(y[a:a + int(.3 * SR)]).max(); out.append(20 * np.log10(np.abs(pre).max() / pk + 1e-9))
    return float(np.mean(out))
def mult_reduce(y, f0, g, m):
    """remove (g=0) or scale the harmonics that are multiples of m: e = mean over k of y(t + kT/m) holds harmonics m, 2m, 3m ... of a periodic signal"""
    idx = np.arange(len(y)); e = sum(cubic(y, idx + k * SR / (m * f0)) for k in range(m)) / m; return y - (1 - g) * e
def knob_params(PD, m, lock=1.0):
    P = dict(PD); P.update(evenGain=m, pwAmt=0.0, lockMix=lock); return P
def h1_abs(y, T):  # mean absolute level of H1 over notes >= .3 s (dB)
    out = []
    for nt in T.notes:
        if nt['gate'] < .3: continue
        a = int((nt['t'] - PRE + .12) * SR); b = int((nt['t'] - PRE + nt['gate']) * SR); s_ = y[a:b]; w = np.hanning(len(s_)); N = 1 << int(np.ceil(np.log2(len(s_))) + 2); S = np.abs(np.fft.rfft(s_ * w, N)) / (w.sum() / 2); fr = np.fft.rfftfreq(N, 1 / SR)
        out.append(20 * np.log10(S[np.abs(fr - nt['freq']) < .03 * nt['freq']].max() + 1e-12))
    return float(np.mean(out))
if __name__ == '__main__':
    T4 = PhraseTarget(4); Tob = copy.deepcopy(T4)
    seq = [(55.0, 0.0, .57), (110.0, .83, .36), (55.0, 1.67, .57), (82.4, 2.5, .36), (73.4, 3.33, .57), (110.0, 4.17, .36), (55.0, 5.0, 1.2)]
    Tob.notes = [dict(t=PRE + t, gate=g, freq=f, legato=False, level=.85) for f, t, g in seq]; n = int(Tob.dur * SR)
    PD = json.load(open(f'{FITS}/wide_phrase4_D.json'))['params']
    print('D wide fit params', {k: round(v, 2) for k, v in PD.items()})
    for lock in (0.0, 1.0):
        print('lock', lock)
        for m in (0.0, .25, .5, 1.0, 2.0):
            y = render('D', Tob, build_params('D', knob_params(PD, m, lock)), f'knob_{m}_{lock}', os_=16)[:n]
            print(f'  evenGain {m:4.2f}  H1 {h1_abs(y, Tob):6.1f} dBFS  H2-H1 {h_level(y, Tob, 2):6.1f}  H3-H1 {h_level(y, Tob, 3):6.1f}  H4-H1 {h_level(y, Tob, 4):6.1f}  peak {20*np.log10(np.abs(y).max()):5.1f} dBFS  rms {20*np.log10(active_rms(y)):.1f}')
