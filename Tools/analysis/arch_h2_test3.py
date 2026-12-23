"""Blind test 8: even-harmonic content of D reduced in steps (0, -6, -12 dB, removed) by a pitch-synchronous half-period filter, nothing else changed.
Four phrases, five candidates per file, one hidden duplicate for repeatability. Experimental [X]."""
import os, sys, json, shutil, copy
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from arch_fit import *
from arch_phrases import PhraseTarget, PHR
import soundfile as sf
BASE = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison'); FITS = f'{BASE}/measurements/fits'; SEED = 20270209; OUT = os.path.expanduser('~/Desktop/RawDub Blind Test 8c')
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
VAR = {'D0': 1.0, 'Dnoeven': 0.0, 'Dboost': 2.0}   # even harmonics: unchanged, removed, +6 dB
T4 = PhraseTarget(4); Tob = copy.deepcopy(T4)
seq = [(55.0, 0.0, .57), (110.0, .83, .36), (55.0, 1.67, .57), (82.4, 2.5, .36), (73.4, 3.33, .57), (110.0, 4.17, .36), (55.0, 5.0, 1.2)]
Tob.notes = [dict(t=PRE + t, gate=g, freq=f, legato=False, level=.85) for f, t, g in seq]
PH = [(4, T4, 'octave dialogue'), (4, Tob, 'octave phrase B'), (5, PhraseTarget(5), 'primitive heavyweight')]
shutil.rmtree(OUT, ignore_errors=True); os.makedirs(OUT); rng = np.random.default_rng(SEED); jobs = []; meas = {}
for pi, (pid, T, label) in enumerate(PH):
    n = int(T.dur * SR); PD = json.load(open(f'{FITS}/wide_phrase{pid}_D.json'))['params']; PG = json.load(open(f'{FITS}/wide_phrase{pid}_G.json'))['params']
    y0 = render('D', T, build_params('D', PD), f'h2b_D{pi}', os_=16)[:n]; yw = render('G', T, build_params('G', PG), f'h2b_G{pi}', os_=16)[:n]
    f0 = f0_curve(T, n, PHR[pid]['glide']); W = gate_w(T, n); V = {k: y0 + W * (even_reduce(y0, f0, g) - y0) for k, g in VAR.items()}; V['warm'] = V['D0'].copy(); pe = {k: pre_echo(v, T) for k, v in V.items()}; print(label, 'pre-onset peak re note peak (dB), gated:', {k: round(v, 1) for k, v in pe.items()}, '| ungated filter (test 8b):', {k: round(pre_echo(even_reduce(y0, f0, g), T), 1) for k, g in VAR.items()})
    meas[label] = {k: dict(h2=h_level(V[k], T, 2), h3=h_level(V[k], T, 3), h4=h_level(V[k], T, 4)) for k in V}
    rms = {a: active_rms(y) for a, y in V.items()}; tgt = float(np.exp(np.mean(np.log(list(rms.values())))))
    m = {a: V[a] * tgt / rms[a] for a in V}; pk = max(np.abs(v).max() for v in m.values()); trim = min(1.0, .891 / pk)
    base = [str(x) for x in rng.permutation(list(VAR))]
    for r in range(3): jobs.append(dict(label=label, pid=pid, T=T, order=['warm'] + base[r:] + base[:r], m=m, trim=trim, gains={a: float(20 * np.log10(tgt / rms[a])) for a in V}, rot=r))
ids = [int(i) for i in rng.permutation(len(jobs)) + 1]; key = {}; L = ['RawDub Blind Test 8c', '', 'Nine files, three phrases, three files per phrase. Each file holds FOUR candidates on the same notes and timing, separated by one second of silence.',
     'CANDIDATE 1 OF EVERY FILE IS A WARM-UP: do not judge it, it is there only so your ear is settled. Judge candidates 2, 3 and 4.',
     'Nothing in the names, metadata or this guide tells which candidate is which. Same level rule as before (average level of the sounding part); no limiter. Feel free to change the volume once per file.',
     'Per candidate 2-4, please give: melody clear / blurred, ok / not ok (with what bothers you), and what you hear (weight, richness, grain). Then rank 2-4 if you can; "equal" is a valid answer.',
     'The same three sounds come back in the three files of one phrase, in other positions.', '']
for fid, j in zip(ids, jobs):
    parts = []; starts = []; pos = 0.0
    for a in j['order']: v = fade(j['m'][a] * j['trim']); starts.append(pos); parts += [v, np.zeros(SR)]; pos += len(v) / SR + 1
    name = f'blind_test_8c_{fid}.wav'; wr(f'{OUT}/{name}', np.concatenate(parts[:-1]))
    key[str(fid)] = dict(dur=pos - 1, phrase=j['label'], rotation=j['rot'], order=j['order'], starts=[ts(t) for t in starts], gains_db=j['gains'], trim=float(j['trim']))
for fid in sorted(ids): j = jobs[ids.index(fid)]; L += [f'blind_test_8c_{fid}.wav  ({j["label"]}, {sum(len(x) for x in [j["m"]["D0"]]) / SR * 4 + 3:.0f} s)'] + [f'  Candidate {k + 1}  {key[str(fid)]["starts"][k]}' + ('   (warm-up)' if k == 0 else '') for k in range(4)] + ['']
open(f'{OUT}/INDEX.txt', 'w').write('\n'.join(L)); json.dump(dict(seed=SEED, variants={'D0': 'unchanged', 'Dnoeven': 'even harmonics removed', 'Dboost': 'even harmonics +6 dB', 'warm': 'same as D0 (warm-up, never scored)'}, measured_re_H1_dB=meas, files=key), open(f'{BASE}/answer_key/blind_test_8c_key.json', 'w'), indent=1)
for lab, mm in meas.items(): print(lab, {k: round(v['h2'], 1) for k, v in mm.items()}, {k: round(v['h3'], 1) for k, v in mm.items()})
print({k: [os.path.getsize(f'{OUT}/{k}')] for k in sorted(os.listdir(OUT))})
