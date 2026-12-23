"""Blind test 8: even-harmonic content of D reduced in steps (0, -6, -12 dB, removed) by a pitch-synchronous half-period filter, nothing else changed.
Four phrases, five candidates per file, one hidden duplicate for repeatability. Experimental [X]."""
import os, sys, json, shutil, copy
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from arch_fit import *
from arch_phrases import PhraseTarget, PHR
import soundfile as sf
from scipy.signal import butter, sosfilt
BASE = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison'); FITS = f'{BASE}/measurements/fits'; SEED = 20270302; OUT = os.path.expanduser('~/Desktop/RawDub Blind Test 11')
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
CAND = ['A', 'C', 'D', 'G']; PIDS = [2, 4, 5]
def bands(y):
    act = np.abs(y) > 10 ** (-40 / 20) * np.abs(y).max(); out = {}
    for lo, hi in ((15, 28), (28, 45), (45, 100), (100, 1000)):
        b = sosfilt(butter(4, [lo, hi], 'band', fs=SR, output='sos'), y); out[f'{lo}-{hi}'] = float(20 * np.log10(np.sqrt(np.mean(b[act] ** 2)) + 1e-12))
    return out
shutil.rmtree(OUT, ignore_errors=True); os.makedirs(OUT); rng = np.random.default_rng(SEED); jobs = []; info = {}
for pid in PIDS:
    T = PhraseTarget(pid); n = int(T.dur * SR); V = {}
    pf = json.load(open(f'{FITS}/phrase{pid}.json'))
    V['A'] = render('A', T, build_params('A', pf['A']['params']), f'c11A{pid}', os_=16)[:n]
    for a in 'CDG': V[a] = render(a, T, build_params(a, json.load(open(f'{FITS}/bound_phrase{pid}_{a}.json'))['params']), f'c11{a}{pid}', os_=16)[:n]
    V['warm'] = render('F', T, build_params('F', pf['F']['params']), f'c11F{pid}', os_=16)[:n]
    rms = {a: active_rms(y) for a, y in V.items()}; tgt = float(np.exp(np.mean(np.log(list(rms.values())))))
    m_ = {a: V[a] * tgt / rms[a] for a in V}; pk = max(np.abs(v).max() for v in m_.values()); trim = min(1.0, .891 / pk)
    info[pid] = {a: dict(gain_db=float(20 * np.log10(tgt / rms[a])), peak_dbfs=float(20 * np.log10(np.abs(m_[a] * trim).max())), bands_dbfs=bands(m_[a] * trim)) for a in V}
    print(PHR[pid]['name'], 'trim %.2f' % trim); [print('  ', a, 'gain %+5.1f  peak %5.1f  bands %s' % (info[pid][a]['gain_db'], info[pid][a]['peak_dbfs'], {k: round(v, 1) for k, v in info[pid][a]['bands_dbfs'].items()})) for a in V]
    base = [str(x) for x in rng.permutation(CAND)]
    for r in range(4): jobs.append(dict(pid=pid, label=PHR[pid]['name'].replace('_', ' '), order=['warm'] + base[r:] + base[:r], m=m_, trim=trim, rot=r))
ids = [int(i) for i in rng.permutation(len(jobs)) + 1]; key = {}
L = ['RawDub Blind Test 11', '', 'Twelve files, three phrases, four files per phrase. Each file holds FIVE candidates on the same notes and timing, separated by one second of silence.',
     'CANDIDATE 1 OF EVERY FILE IS A WARM-UP: do not judge it, it is there only so your ear is settled. Judge candidates 2 to 5.',
     'Nothing in the names, metadata or this guide tells which candidate is which. Same level rule as before (average level of the sounding part); no limiter. Feel free to change the volume once per file, and say whether you listened at a low or a high volume.',
     'Per candidate 2-5, please give: melody clear / blurred, ok / not ok (with what bothers you), and what you hear (weight, richness, brightness, grain, character). Heavy and bright are both qualities: describe, do not only rank. Say which you prefer, or "equal".',
     'The same four sounds come back in the four files of one phrase, in other positions.', '']
for fid, j in zip(ids, jobs):
    parts = []; starts = []; pos = 0.0
    for a in j['order']: v = fade(j['m'][a] * j['trim']); starts.append(pos); parts += [v, np.zeros(SR)]; pos += len(v) / SR + 1
    wr(f'{OUT}/blind_test_11_{fid}.wav', np.concatenate(parts[:-1]))
    key[str(fid)] = dict(dur=pos - 1, phrase=j['label'], rotation=j['rot'], order=j['order'], starts=[ts(t) for t in starts], trim=float(j['trim']))
for fid in sorted(ids):
    k = key[str(fid)]; L += [f'blind_test_11_{fid}.wav  ({k["phrase"]}, {k["dur"]:.0f} s)'] + [f'  Candidate {i + 1}  {k["starts"][i]}' + ('   (warm-up)' if i == 0 else '') for i in range(5)] + ['']
open(f'{OUT}/INDEX.txt', 'w').write('\n'.join(L)); json.dump(dict(seed=SEED, variants={'A': 'Bass V2 current (phrase fit)', 'C': 'C bounded fit', 'D': 'D with evenGain 0.1, locked fundamental, bounded fit', 'G': 'G bounded fit', 'warm': 'F additive (warm-up, never scored)'}, measured=info, files=key), open(f'{BASE}/answer_key/blind_test_11_key.json', 'w'), indent=1)
print(len(os.listdir(OUT)))
