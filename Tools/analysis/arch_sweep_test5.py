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
FILT = ('cut', 'ktrack', 'res', 'famt', 'fdec', 'dec_db_s', 'rel_ms')
def common(Pf, wave):  # filter/envelope params from Pf, waveform gains from wave, fundamental locked
    Q = {k: Pf[k] for k in FILT}; Q.update(wave3=1, lockMix=1.0, **wave); return Q
def cwave(PC): return dict(triG=1 - PC['mixC'], sq3G=0.8 * PC['mixC'], evG=0.0)
def dwave(PD): return dict(triG=0.0, sq3G=-0.5, evG=PD.get('evenGain', 0.1))
def feats(y, T):
    m = ana(y, T); act = np.abs(y) > 10 ** (-40 / 20) * np.abs(y).max(); sp = np.abs(np.fft.rfft(y[act] * np.hanning(act.sum()))) ** 2; f = np.fft.rfftfreq(act.sum(), 1 / SR); b = (f > 40) & (f < 2000)
    return dict(H2=m['h2'], H3=m['h3'], H5=m['h5'], centroid=float((f[b] * sp[b]).sum() / sp[b].sum()), crest=float(20 * np.log10(np.abs(y).max() / np.sqrt(np.mean(y[act] ** 2)))), rise_ms=m['rise_ms'], overshoot=m['overshoot'])
def lerp(a, b, t, log=False): return float(a * (b / a) ** t) if log else float(a + (b - a) * t)
def filt_at(PC, PD, t):
    q = {k: lerp(PC[k], PD[k], t) for k in ('ktrack', 'res', 'famt', 'dec_db_s', 'rel_ms')}; q['cut'] = lerp(PC['cut'], PD['cut'], t, True); q['fdec'] = lerp(PC['fdec'], PD['fdec'], t, True); return q
def wave_at(PC, PD, t, matched):
    wc = cwave(PC); wd = dwave(PD)
    if matched: wd = dict(triG=0.0, sq3G=0.5, evG=-wd['evG'])      # D with global polarity flipped so that the square keeps the sign of C's
    return {k: lerp(wc[k], wd[k], t) for k in wc}
SEED = 20270420; OUT = os.path.expanduser('~/Desktop/RawDub Blind Test 17')
def fade(y, ms=8):
    n = int(ms * 1e-3 * SR); y = y.copy(); r = np.linspace(0, 1, n); y[:n] *= r; y[-n:] *= r[::-1]; return y
def ts(s_): return '%d:%05.2f' % (s_ // 60, s_ % 60)
def wr(p, y): os.makedirs(os.path.dirname(p), exist_ok=True); sf.write(p, y.astype(np.float32), SR, subtype='PCM_24')
pid = 5; T = PhraseTarget(pid); n = int(T.dur * SR); PC = json.load(open(f'{FITS}/bound_phrase{pid}_C.json'))['params']; PD = json.load(open(f'{FITS}/bound_phrase{pid}_D.json'))['params']
rd = lambda P, w, nm: render('D', T, build_params('D', common(P, w)), nm, os_=16)[:n]
P0 = dict(PC, fdec=PD['fdec'])   # sweep fixed at 20 ms, res/famt/ktrack/decay from C; only wave and cutoff vary
V = {'CwCc': rd(P0, cwave(PC), 'c17_a'),                       # C wave, C cutoff (98.7 Hz)
     'CwDc': rd(dict(P0, cut=PD['cut']), cwave(PC), 'c17_b'),   # C wave, D cutoff (127.4 Hz)
     'DwCc': rd(P0, dwave(PD), 'c17_c'),                       # D wave (square + even 0.1), C cutoff
     'DwDc': rd(dict(P0, cut=PD['cut']), dwave(PD), 'c17_d')}  # D wave, D cutoff
pf = json.load(open(f'{FITS}/phrase{pid}.json')); V['warm'] = render('F', T, build_params('F', pf['F']['params']), 'c17_F', os_=16)[:n]
rms = {k: active_rms(y) for k, y in V.items()}; tgt = float(np.exp(np.mean(np.log(list(rms.values())))))
m_ = {k: V[k] * tgt / rms[k] for k in V}; pk = max(np.abs(v).max() for v in m_.values()); trim = min(1.0, .891 / pk)
rng = np.random.default_rng(SEED); base = [str(x) for x in rng.permutation(['CwCc', 'CwDc', 'DwCc', 'DwDc'])]; ids = [int(i) for i in rng.permutation(2) + 1]; key = {}
L = ['RawDub Blind Test 17', '', 'Two short files, same phrase. Each file holds FIVE sounds on the same notes and timing, separated by one second of silence. The second file plays the four sounds in the reverse order.',
     'SOUND 1 OF EACH FILE IS A WARM-UP: do not judge it. Compare sounds 2 to 5.',
     'Nothing in the names, metadata or this guide tells which sound is which. Same level rule as before (average level of the sounding part); no limiter. Please keep the same listening level and the same headphones or speakers for both files, and tell me which.',
     'For each file: first describe what you hear in each of sounds 2 to 5 in your own words (energy, presence, weight, brightness, grain, attack). Then group the ones that sound alike, and say which has the most energy. "Equal" is a valid answer.', '']
for fid, order4 in zip(ids, (base, base[::-1])):
    order = ['warm'] + order4; parts = []; starts = []; pos = 0.0
    for k in order: v = fade(m_[k] * trim); starts.append(pos); parts += [v, np.zeros(SR)]; pos += len(v) / SR + 1
    wr(f'{OUT}/blind_test_17_{fid}.wav', np.concatenate(parts[:-1])); key[str(fid)] = dict(order=order, starts=[ts(t) for t in starts], dur=pos - 1)
    L += [f'blind_test_17_{fid}.wav  (primitive heavyweight, {pos - 1:.0f} s)'] + [f'  Sound {i + 1}  {key[str(fid)]["starts"][i]}' + ('   (warm-up)' if i == 0 else '') for i in range(5)] + ['']
open(f'{OUT}/INDEX.txt', 'w').write('\n'.join(L)); json.dump(dict(seed=SEED, note='all fundamental-locked; 2x2: wave (C or D) x filter cutoff (C 98.7 Hz or D 127.4 Hz); sweep 20 ms and all other filter settings identical (those of C); warm = F additive', trim=float(trim), gains_db={k: float(20 * np.log10(tgt / rms[k])) for k in V}, files=key), open(f'{BASE}/answer_key/blind_test_17_key.json', 'w'), indent=1)
for k in V: mm = feats(m_[k] * trim, T); print(k, 'gain %+.1f' % (20 * np.log10(tgt / rms[k])), {a: round(b, 1) for a, b in mm.items()}, 'peak %.1f' % (20 * np.log10(np.abs(m_[k] * trim).max())))
print(sorted(os.listdir(OUT)))
