"""Blind test 8: even-harmonic content of D reduced in steps (0, -6, -12 dB, removed) by a pitch-synchronous half-period filter, nothing else changed.
Four phrases, five candidates per file, one hidden duplicate for repeatability. Experimental [X]."""
import os, sys, json, shutil, copy
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from arch_fit import *
from arch_phrases import PhraseTarget, PHR
import soundfile as sf
BASE = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison'); FITS = f'{BASE}/measurements/fits'; SEED = 20270309; OUT = os.path.expanduser('~/Desktop/RawDub Blind Test 12')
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
COUPLES = [('C', 4), ('D', 4), ('C', 5), ('D', 5)]
shutil.rmtree(OUT, ignore_errors=True); os.makedirs(OUT); rng = np.random.default_rng(SEED); key = {}; jobs = []
for ci, (a, pid) in enumerate(COUPLES):
    T = PhraseTarget(pid); n = int(T.dur * SR); P = json.load(open(f'{FITS}/bound_phrase{pid}_{a}.json'))['params']; V = {}
    for lock in (0.0, 1.0): Q = dict(P); Q['lockMix'] = lock; V['on' if lock else 'off'] = render(a, T, build_params(a, Q), f'c12_{a}{pid}_{int(lock)}', os_=16)[:n]
    pf = json.load(open(f'{FITS}/phrase{pid}.json')); V['warm'] = render('F', T, build_params('F', pf['F']['params']), f'c12_F{pid}', os_=16)[:n]
    rms = {k: active_rms(y) for k, y in V.items()}; tgt = float(np.exp(np.mean(np.log(list(rms.values())))))
    m_ = {k: V[k] * tgt / rms[k] for k in V}; pk = max(np.abs(v).max() for v in m_.values()); trim = min(1.0, .891 / pk)
    jobs.append(dict(arch=a, pid=pid, label=PHR[pid]['name'].replace('_', ' '), m=m_, trim=trim, gains={k: float(20 * np.log10(tgt / rms[k])) for k in V}))
# balanced order: the lock-on sound comes first in exactly two of the four files
first_on = [True, True, False, False]; rng.shuffle(first_on); ids = [int(i) for i in rng.permutation(4) + 1]
L = ['RawDub Blind Test 12', '', 'Four short files, one phrase each. Each file holds THREE sounds on the same notes and timing, separated by one second of silence.',
     'SOUND 1 OF EVERY FILE IS A WARM-UP: do not judge it. Compare sounds 2 and 3.',
     'Nothing in the names, metadata or this guide tells which sound is which. Same level rule as before (average level of the sounding part); no limiter. Please keep the same listening level (and the same headphones or speakers) for all four files, and tell me which.',
     'For each file: first describe what you hear in each of sounds 2 and 3 in your own words. Then say which is heavier, which is more defined, and which has more character. "Equal" is a valid answer.', '']
for fid, j, fo in zip(ids, jobs, first_on):
    order = ['warm'] + (['on', 'off'] if fo else ['off', 'on']); parts = []; starts = []; pos = 0.0
    for k in order: v = fade(j['m'][k] * j['trim']); starts.append(pos); parts += [v, np.zeros(SR)]; pos += len(v) / SR + 1
    wr(f'{OUT}/blind_test_12_{fid}.wav', np.concatenate(parts[:-1]))
    key[str(fid)] = dict(arch=j['arch'], phrase=j['label'], order=order, starts=[ts(t) for t in starts], gains_db=j['gains'], trim=float(j['trim']), dur=pos - 1)
for fid in sorted(ids):
    k = key[str(fid)]; L += [f'blind_test_12_{fid}.wav  ({k["phrase"]}, {k["dur"]:.0f} s)'] + [f'  Sound {i + 1}  {k["starts"][i]}' + ('   (warm-up)' if i == 0 else '') for i in range(3)] + ['']
open(f'{OUT}/INDEX.txt', 'w').write('\n'.join(L)); json.dump(dict(seed=SEED, note='off = lockMix 0, on = lockMix 1 (V2 fundamental lock, target 1.1186); warm = F additive; fits = bounded fits of test 11', files=key), open(f'{BASE}/answer_key/blind_test_12_key.json', 'w'), indent=1)
for fid in sorted(ids): k = key[str(fid)]; print(fid, k['phrase'], 'dur %.0f s' % k['dur'], 'trim %.2f' % k['trim'], {a: round(b, 1) for a, b in k['gains_db'].items()})
