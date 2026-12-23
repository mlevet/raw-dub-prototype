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
def ana(y, T):
    r = dict(h1=[], ph=[], h2=[], h3=[], h4=[], h5=[], ov=[], rise=[], pre=[])
    for i, nt in enumerate(T.notes):
        if nt['gate'] < .25: continue
        f0 = nt['freq']; t0 = nt['t'] - PRE; a = int((t0 + .12) * SR); b = int((t0 + nt['gate']) * SR); seg = y[a:b]; t = (np.arange(a, b) / SR) - t0
        def comp(k): z = np.sum(seg * np.exp(-2j * np.pi * k * f0 * t) * np.hanning(len(seg))) / (np.hanning(len(seg)).sum() / 2); return z
        z1 = comp(1); r['h1'].append(20 * np.log10(abs(z1) + 1e-12)); r['ph'].append(np.angle(z1))
        for k in (2, 3, 4, 5): r[f'h{k}'].append(20 * np.log10(abs(comp(k)) + 1e-12) - r['h1'][-1])
        k_ = int(.004 * SR); e = np.sqrt(np.convolve(y ** 2, np.ones(k_) / k_, 'same')); a0 = int(t0 * SR); pk = e[a0:a0 + int(.15 * SR)].max(); sus = np.median(e[a:b]); r['ov'].append(20 * np.log10(pk / sus)); r['rise'].append(1e3 * np.argmax(e[a0:a0 + int(.2 * SR)] >= .9 * pk) / SR)
        if a0 > int(.03 * SR): r['pre'].append(20 * np.log10(np.abs(y[a0 - int(.025 * SR):a0]).max() / np.abs(y[a0:a0 + int(.3 * SR)]).max() + 1e-9))
    ph = np.array(r['ph']); circ = float(np.degrees(np.sqrt(-2 * np.log(max(1e-9, abs(np.mean(np.exp(1j * ph))))))))
    return dict(h1=float(np.mean(r['h1'])), h1_spread=float(np.std(r['h1'])), ph_mean=float(np.degrees(np.angle(np.mean(np.exp(1j * ph))))), ph_spread=circ, h2=float(np.mean(r['h2'])), h3=float(np.mean(r['h3'])), h4=float(np.mean(r['h4'])), h5=float(np.mean(r['h5'])),
                overshoot=float(np.mean(r['ov'])), rise_ms=float(np.mean(r['rise'])), pre_db=float(np.mean(r['pre'])) if r['pre'] else float('nan'), peak=float(20 * np.log10(np.abs(y).max())), rms=float(20 * np.log10(active_rms(y))))
R = {}
print('H1 = fundamental level (dBFS, steady part); spread = std across notes; phase = H1 phase re note onset (deg, circular spread); H2-H5 re H1 (dB); overshoot/rise = onset; pre = energy 25 ms before onset re peak; peak/rms dBFS')
for pid in (4, 5, 2):
    T = PhraseTarget(pid); n = int(T.dur * SR); R[pid] = {}
    print('\n', PHR[pid]['name'])
    for a in 'CDG':
        P = json.load(open(f'{FITS}/bound_phrase{pid}_{a}.json'))['params']; R[pid][a] = {}
        for lock in (0.0, 1.0):
            Q = dict(P); Q['lockMix'] = lock; y = render(a, T, build_params(a, Q), f'lm_{a}{pid}_{int(lock)}', os_=16)[:n]; m = ana(y, T); R[pid][a][int(lock)] = m
            print(f'  {a} lock {int(lock)}  H1 {m["h1"]:6.1f} (sd {m["h1_spread"]:.1f})  phase {m["ph_mean"]:6.1f} (sd {m["ph_spread"]:5.1f})  H2 {m["h2"]:6.1f} H3 {m["h3"]:6.1f} H4 {m["h4"]:6.1f} H5 {m["h5"]:6.1f}  over {m["overshoot"]:4.1f} rise {m["rise_ms"]:4.0f}ms pre {m["pre_db"]:6.1f}  peak {m["peak"]:5.1f} rms {m["rms"]:5.1f}')
json.dump(R, open(f'{BASE}/measurements/lock_effect.json', 'w'), indent=1)
