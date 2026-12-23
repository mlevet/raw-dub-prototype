"""Blind test 8: even-harmonic content of D reduced in steps (0, -6, -12 dB, removed) by a pitch-synchronous half-period filter, nothing else changed.
Four phrases, five candidates per file, one hidden duplicate for repeatability. Experimental [X]."""
import os, sys, json, shutil, copy
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from arch_fit import *
from arch_phrases import PhraseTarget, PHR
import soundfile as sf
BASE = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison'); FITS = f'{BASE}/measurements/fits'; SEED = 20270223; OUT = os.path.expanduser('~/Desktop/RawDub Blind Test 10')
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
def seqnotes(base, seq):
    T = copy.deepcopy(base); T.notes = [dict(t=PRE + t, gate=g, freq=f, legato=False, level=.85) for f, t, g in seq]; return T
T4 = PhraseTarget(4)
TOB = seqnotes(T4, [(55.0, 0.0, .57), (110.0, .83, .36), (55.0, 1.67, .57), (82.4, 2.5, .36), (73.4, 3.33, .57), (110.0, 4.17, .36), (55.0, 5.0, 1.2)])
TW = seqnotes(T4, [(55.0, 0.0, .57), (164.8, .83, .36), (55.0, 1.67, .57), (164.8, 2.5, .36), (49.0, 3.33, .57), (146.8, 4.17, .36), (55.0, 5.0, 1.2)])
TF = seqnotes(T4, [(55.0, 0.0, .57), (82.4, .83, .36), (55.0, 1.67, .57), (82.4, 2.5, .36), (123.5, 3.33, .57), (82.4, 4.17, .36), (55.0, 5.0, 1.2)])
PH = [(TOB, 'octaves'), (TF, 'fifths'), (TW, 'twelfths')]
KNOB = {'Gsq': 0.0, 'Gmix': 0.3, 'Gsaw': 1.0}     # even-harmonic gain of the saw: 0 = square (odd only), 1 = saw
PD = json.load(open(f'{FITS}/wide_phrase4_D.json'))['params']
shutil.rmtree(OUT, ignore_errors=True); os.makedirs(OUT); rng = np.random.default_rng(SEED); jobs = []; meas = {}
for pi, (T, label) in enumerate(PH):
    n = int(T.dur * SR); V = {}
    for k, g in KNOB.items(): P = dict(PD); P.update(evenGain=g, pwAmt=0.0, lockMix=1.0); V[k] = render('D', T, build_params('D', P), f'k10_{pi}_{k}', os_=16)[:n]
    V['warm'] = V['Gmix'].copy()
    meas[label] = {k: dict(h2=h_level(V[k], T, 2), h3=h_level(V[k], T, 3), h4=h_level(V[k], T, 4)) for k in V}; print(label, {k: (round(v['h2'], 1), round(v['h3'], 1)) for k, v in meas[label].items()}, '(H2, H3 re H1)')
    rms = {a: active_rms(y) for a, y in V.items()}; tgt = float(np.exp(np.mean(np.log(list(rms.values())))))
    m_ = {a: V[a] * tgt / rms[a] for a in V}; pk = max(np.abs(v).max() for v in m_.values()); trim = min(1.0, .891 / pk)
    base = [str(x) for x in rng.permutation(list(KNOB))]
    for r in range(3): jobs.append(dict(label=label, order=['warm'] + base[r:] + base[:r], m=m_, trim=trim, gains={a: float(20 * np.log10(tgt / rms[a])) for a in V}, rot=r))
ids = [int(i) for i in rng.permutation(len(jobs)) + 1]; key = {}
L = ['RawDub Blind Test 10', '', 'Nine files, three phrases, three files per phrase. Each file holds FOUR candidates on the same notes and timing, separated by one second of silence.',
     'CANDIDATE 1 OF EVERY FILE IS A WARM-UP: do not judge it, it is there only so your ear is settled. Judge candidates 2, 3 and 4.',
     'Nothing in the names, metadata or this guide tells which candidate is which. Same level rule as before (average level of the sounding part); no limiter. Feel free to change the volume once per file, and say if you listened at a low or a high volume.',
     'Per candidate 2-4, please give: melody clear / blurred, ok / not ok (with what bothers you), and what you hear (weight, richness, brightness, grain). Heavy and bright are both qualities: describe, do not only rank. Say which you prefer, or "equal".',
     'The same three sounds come back in the three files of one phrase, in other positions.', '']
for fid, j in zip(ids, jobs):
    parts = []; starts = []; pos = 0.0
    for a in j['order']: v = fade(j['m'][a] * j['trim']); starts.append(pos); parts += [v, np.zeros(SR)]; pos += len(v) / SR + 1
    wr(f'{OUT}/blind_test_10_{fid}.wav', np.concatenate(parts[:-1]))
    key[str(fid)] = dict(dur=pos - 1, phrase=j['label'], rotation=j['rot'], order=j['order'], starts=[ts(t) for t in starts], gains_db=j['gains'], trim=float(j['trim']))
for fid in sorted(ids):
    k = key[str(fid)]; L += [f'blind_test_10_{fid}.wav  ({k["phrase"]}, {k["dur"]:.0f} s)'] + [f'  Candidate {i + 1}  {k["starts"][i]}' + ('   (warm-up)' if i == 0 else '') for i in range(4)] + ['']
open(f'{OUT}/INDEX.txt', 'w').write('\n'.join(L)); json.dump(dict(seed=SEED, variants={'Gsq': 'evenGain 0 (square, odd only)', 'Gmix': 'evenGain 0.3', 'Gsaw': 'evenGain 1 (saw)', 'warm': 'same as Gmix (warm-up, never scored)'}, base_D_params=PD, lockMix=1.0, measured_re_H1_dB=meas, files=key), open(f'{BASE}/answer_key/blind_test_10_key.json', 'w'), indent=1)
print(sorted(os.listdir(OUT)))
