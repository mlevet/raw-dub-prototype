"""Spectrum-aware fitting of the seven architectures to a reference stem (Protocol 1: timbre only, common envelope; Protocol 2: timbre + own envelope/register behaviour).
Objective (all terms in dB, after matching the active RMS of the render to the reference): third-octave long-term spectrum 25 Hz-2 kHz (absolute, excess penalised 1.6x),
250-1000 Hz band re 25-65 Hz band, per-note harmonic ladders H2..H8 (floor -50 dB, stem-unreliable harmonics weighted 0.3), early/late band evolution per note, per-note
fundamental level spread, onset transient shape, amplitude trajectory. One parameter set per phrase; no per-note fitting."""
import os, sys, json, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from scipy.signal import welch
from scipy.optimize import minimize
from lab_study import notes_from, ref_excerpt, literal, env_db, env_error, PRE, SR, W
from lab_lib import run_lab, DEFAULTS
from arch_lib import run_arch
from ref5_lib import harmonics, lp, envdb

EDGES = [25 * 2 ** (i / 3) for i in range(0, 16)] + [1000.0, 2000.0]     # 25 ... ~1000 (third octaves) then 1-2 kHz
EDGES = sorted(set(round(e, 2) for e in EDGES))
FLOOR_ABS = 60.0


def active_rms(y, floor=-40):
    m = np.abs(y) > np.abs(y).max() * 10 ** (floor / 20); return np.sqrt(np.mean(y[m] ** 2)) if m.any() else 1e-9


def ltas(y):
    f, p = welch(y, SR, nperseg=1 << 15); out = []
    for a, b in zip(EDGES[:-1], EDGES[1:]): out.append(10 * np.log10(p[(f >= a) & (f < b)].sum() + 1e-20))
    return np.array(out)


def band(y, a, b):
    f, p = welch(y, SR, nperseg=1 << 15); return 10 * np.log10(p[(f >= a) & (f < b)].sum() + 1e-20)


def seg_bands(seg):
    if len(seg) < int(.03 * SR): return None
    s = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), 1 << 16)) ** 2; fr = np.fft.rfftfreq(1 << 16, 1 / SR)
    return [10 * np.log10(s[(fr >= a) & (fr < b)].sum() + 1e-20) for a, b in ((25, 65), (65, 250), (250, 1000))]


def note_feats(y, nw):
    out = []
    for n in nw:
        t, d, f0 = n['t'], n['dur'], n['f0']
        a, b = int((t + .3 * d) * SR), int((t + .85 * d) * SR)
        if b - a < int(.05 * SR) or b > len(y): out.append(None); continue
        seg = y[a:b]; h = np.maximum(harmonics(seg, SR, f0, 8), -FLOOR_ABS)
        s = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), 1 << 17)); fr = np.fft.rfftfreq(1 << 17, 1 / SR)
        h1 = 20 * np.log10(s[(fr > f0 * .97) & (fr < f0 * 1.03)].max() / len(seg) * 4 + 1e-12)
        e = seg_bands(y[int((t + .01) * SR):int((t + .13) * SR)]); l = seg_bands(y[int((t + .55 * d) * SR):int((t + .9 * d) * SR)])
        ev = None if (e is None or l is None) else np.array(e[1:]) - np.array(l[1:])
        on = env_db(y[max(0, int((t - .02) * SR)):int((t + .1) * SR)], 6)
        if len(on) > 20:
            step = int(.01 * SR); on = on[::step][:12]; on = on - on[-1]
        else: on = None
        out.append(dict(h=h, h1=h1, ev=ev, on=on))
    return out


class Target:
    def __init__(self, key, tag='A'):
        self.key = key; self.L, self.tune, self.notes, self.cerr = notes_from(key, tag); self.ex, self.dur = ref_excerpt(key, self.L)
        n = int(self.dur * SR); self.ref = self.ex['bass'][:n]; self.orig = self.ex['orig'][:n].mean(1) if self.ex['orig'].ndim == 2 else self.ex['orig'][:n]
        nw = [dict(t=x['t'] - PRE, dur=ln['dur'], f0=x['freq']) for x, ln in zip(self.notes, self.L['notes'])]
        self.nw = [q for q in nw if q['dur'] >= .15 and q['t'] >= 0 and q['t'] + q['dur'] < self.dur - .02]
        self.rms = active_rms(self.ref); self.lt = ltas(self.ref); self.ref_nf = note_feats(self.ref, self.nw)
        self.rel_up = band(self.ref, 250, 1000) - band(self.ref, 25, 65)
        # stem reliability per harmonic: stem vs original mix (below 1 kHz the mix contains other instruments; stem much lower or higher than mix = unreliable)
        onf = note_feats(self.orig, self.nw); self.hw = np.ones(8)
        for k in range(1, 8):
            d = [a['h'][k] - b['h'][k] for a, b in zip(self.ref_nf, onf) if a is not None and b is not None and a['h'][k] > -FLOOR_ABS + 3]
            if len(d) >= 3 and abs(np.median(d)) > 6: self.hw[k] = .3
        self.lt_ref_mask = self.lt > self.lt.max() - FLOOR_ABS

    def score(self, y, detail=False):
        n = len(self.ref); y = y[:n]
        if len(y) < n: y = np.pad(y, (0, n - len(y)))
        if np.abs(y).max() < 1e-6: return (99.0, {}) if detail else 99.0
        g = self.rms / active_rms(y); y = y * g; P = {}
        lt = ltas(y); m = np.maximum(self.lt, self.lt.max() - FLOOR_ABS); e = np.maximum(lt, self.lt.max() - FLOOR_ABS) - m
        e = np.where(e > 0, 1.6 * e, e); P['ltas'] = float(np.sqrt(np.mean(e ** 2)))
        up = band(y, 250, 1000) - band(y, 25, 65); P['up_rel'] = float(max(0.0, up - self.rel_up) + .4 * abs(up - self.rel_up)); P['up_rel_dB'] = float(up - self.rel_up)
        yf = note_feats(y, self.nw); lad = []; fund = []; evo = []; ons = []
        for a, b in zip(self.ref_nf, yf):
            if a is None or b is None: continue
            d = (b['h'] - a['h'])[1:]; d = np.where(d > 0, 1.4 * d, d); w = self.hw[1:] * np.where(a['h'][1:] > -45, 1.0, .35); lad.append(np.sum(w * d ** 2) / np.sum(w))
            fund.append(b['h1'] - a['h1'])
            if a['ev'] is not None and b['ev'] is not None: evo.append(np.mean((b['ev'] - a['ev']) ** 2))
            if a['on'] is not None and b['on'] is not None and len(a['on']) == len(b['on']): ons.append(np.mean(np.clip(b['on'] - a['on'], -40, 40) ** 2))
        fund = np.array(fund)
        P['ladder'] = float(np.sqrt(np.mean(lad))) if lad else 20.0
        P['fund'] = float(np.sqrt(np.mean((fund - np.mean(fund)) ** 2))) if len(fund) else 5.0     # spread of the fundamental level between notes vs reference
        P['evo'] = float(np.sqrt(np.mean(evo))) if evo else 6.0
        P['onset'] = float(np.sqrt(np.mean(ons))) if ons else 6.0
        P['env'] = float(env_error(self.ref, y)); P['gain_db'] = float(20 * np.log10(g))
        wts = dict(ltas=2.0, up_rel=1.5, ladder=1.5, fund=.7, evo=1.0, onset=1.0, env=1.5)
        tot = float(np.sqrt(sum(wts[k] * P[k] ** 2 for k in wts) / sum(wts.values())))
        return (tot, P) if detail else tot


# ------------------------------------------------------------------ parameter spaces: name -> (lo, hi, log?)
ENVP = dict(dec_db_s=(0, 24, False), rel_ms=(40, 200, True))
SPACE = {
 'A': dict(Weight=(0, 1, False), Grit=(0, 1, False), Fold=(0, 1, False), Focus=(0, 1, False), Metal=(0, 1, False), MetalRatio=(.5, 5, True)),
 'B': dict(Weight=(0, 1, False), Grit=(0, 1, False), Fold=(0, 1, False), Focus=(0, 1, False), Metal=(0, 1, False), MetalRatio=(.5, 5, True), pdW=(-.8, .8, False), pdG=(-.8, .8, False), lp_post_hz=(100, 3000, True), **ENVP),
 'C': dict(cut=(60, 3000, True), ktrack=(0, 1, False), res=(0, .8, False), famt=(0, 3, False), fdec=(20, 500, True), mixC=(0, 1, False), **ENVP),
 'D': dict(cut=(60, 3000, True), ktrack=(0, 1, False), res=(0, .8, False), famt=(0, 3, False), fdec=(20, 500, True), sawMix=(0, 1, False), pw=(.05, .5, False), pwAmt=(0, .3, False), **ENVP),
 'E': dict(idx0=(0, 8, False), idxS=(0, 4, False), idxDec=(10, 600, True), idxKT=(0, 1.2, False), **ENVP),
 'F': dict(tilt=(0, 40, False), evenG=(-30, 6, False), hiDecay=(0, 40, False), hiDelay=(0, 200, False), ro_hz=(100, 3000, True), ro_k=(0, 1, False), **ENVP),
 'G': dict(layDb=(-40, 0, False), layMix=(0, 1, False), cut=(100, 3000, True), ktrack=(0, 1, False), famt=(0, 3, False), fdec=(20, 500, True), hpRatio=(1, 3, False), lay_dec=(0, 30, False), **ENVP),
}
E_RATIOS = [1.0, 2.0, 3.0, 4.0, 1.41421356, 2.76]
ENV_KEYS = ('dec_db_s', 'rel_ms')


def to_phys(space, u):
    return {k: (lo * (hi / lo) ** x if lg else lo + (hi - lo) * x) for (k, (lo, hi, lg)), x in zip(space.items(), u)}


def to_unit(space, p):
    out = []
    for k, (lo, hi, lg) in space.items(): v = p.get(k, lo); out.append((np.log(v / lo) / np.log(hi / lo)) if lg else (v - lo) / (hi - lo))
    return np.clip(out, 0, 1)


def build_params(arch, p, extra=None):
    """physical dict -> renderer parameter dict (+ extra overrides: envelope, lock, gain)"""
    q = dict(p); 
    if arch == 'F':
        s = q.pop('tilt'); 
        for k in range(2, 9): q[f'a{k}'] = -s * np.log2(k)
    if extra: q.update(extra)
    return q


def render(arch, T, P, name, notes=None, dur=None, lock=None, os_=8):
    notes = notes or T.notes; dur = dur or T.dur; a = int(PRE * SR)
    if arch in ('A', 'B'):
        G = dict(DEFAULTS); G.update({k: v for k, v in P.items() if k not in ('dec_db_s', 'rel_ms', 'glide')})
        if lock is not None: G['lockMix'] = lock
        if 'dec_db_s' in P or 'rel_ms' in P: G.update(env=2, atk_ms=3, dec_db_s=P.get('dec_db_s', 0), rel_ms=P.get('rel_ms', 100), relift=0.0)
        y, e = run_lab(notes, PRE + dur + .15, G, name); return y[a:]
    Pq = dict(P)
    if lock is not None: Pq['lockMix'] = lock
    nn = [dict(n, level=.85) for n in notes]
    Pq.pop('Glide', None)
    y, e, _ = run_arch(arch, nn, PRE + dur + .15, Pq, name, os_)
    return y[a:]


def fit(arch, T, protocol=2, env_fixed=None, seed=0, n_rand=90, nm_iters=110, extra=None, start=None, log=print, ratio=None, tag='', n_starts=3):
    """returns (best physical params, score, parts)"""
    space = dict(SPACE[arch])
    if protocol == 1 or env_fixed is not None:
        for k in ENV_KEYS: space.pop(k, None)
    fixed = dict(env_fixed or {}); fixed.update(extra or {})
    if arch == 'E': fixed['ratio'] = ratio if ratio is not None else 1.0
    name = f'fit_{T.key}_{arch}{tag}'
    rng = np.random.default_rng(seed); cache = {}
    def f(u):
        u = np.clip(u, 0, 1); key = tuple(np.round(u, 4))
        if key in cache: return cache[key]
        p = to_phys(space, u); q = build_params(arch, {**p, **fixed})
        try: y = render(arch, T, q, name)
        except Exception as ex: return 99.0
        v = T.score(y) + 0.05 * float(np.sum((u - np.clip(u, .001, .999)) ** 2)); cache[key] = v; return v
    cand = []
    if start is not None: cand.append(np.array(to_unit(space, start)))
    cand.append(np.full(len(space), .5))
    for _ in range(n_rand): cand.append(rng.random(len(space)))
    vals = [(f(u), i) for i, u in enumerate(cand)]; vals.sort()
    starts = []
    for v, i in vals:
        if all(np.linalg.norm(cand[i] - s) > .35 for s in starts): starts.append(cand[i])
        if len(starts) >= n_starts: break
    best = (1e9, None)
    for s in starts:
        r = minimize(f, s, method='Nelder-Mead', options=dict(maxiter=nm_iters, xatol=2e-3, fatol=2e-3, initial_simplex=np.vstack([s] + [np.clip(s + .12 * np.eye(len(s))[j], 0, 1) for j in range(len(s))])))
        if r.fun < best[0]: best = (r.fun, np.clip(r.x, 0, 1))
    p = to_phys(space, best[1]); full = {**p, **fixed}
    y = render(arch, T, build_params(arch, full), name); tot, parts = T.score(y, True)
    return full, tot, parts
