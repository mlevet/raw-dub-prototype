#!/usr/bin/env python3
"""E6 experiments: Sub Lock under static, Metal, dynamic, pitch, attack and headroom conditions. Offline only.

  e6_run.py E2DIR E6DIR [suite ...]      suites: static headroom metal ramps pitch attack tpt  (default: all)

Locks compared: none | quad (exact one-cycle quadrature at each 32-sample control-grid tick, ramped like the lanes, N = 1024)
                      | corr (one-cycle causal correlation of the pre-lock signal).
Metrics are reported separately: fundamental amplitude (dB re A), phase (deg), phase continuity (largest change between windows one
cycle apart), transient artefact (peak of the 1 kHz high-passed lock difference, dB re A), peak headroom (peak/A), unwanted low
frequencies (energy below 0.6 f0 after the 20 Hz high-pass, dB re total). Targets are A (sine phase) AFTER the high-pass.
Evidence labels (DSP_SOURCE_RULE): [derived] by derivation shown in e6_lib.py, [tested] numerical test here, [pending] not established.
"""
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import e6_lib as L  # noqa: E402

SR = L.SR
PITCH = {'B0': 30.87, 'E1': 41.20, 'C2': 65.41}
NQ = 1024
FOCI = ['vps_full', 'vps_red', 'tpt']


def sim(P, A, lock, comp=True, focus='none'):
    return L.render(P, A, lock=lock, comp=comp, focus=focus, nquad=NQ)


def worst(o, A, sl):
    d, ph, ok = L.fund_track(o['y'], o['theta'], o['f0'], A)
    m = ok.copy()
    m[:sl.start] = False
    m[sl.stop:] = False
    return np.abs(d[m]).max(), np.abs(ph[m]).max(), d, ph, ok


# ---------------------------------------------------------------- static
def suite_static(A, ref_pk):
    print('=== STATIC: fundamental without the lock, and how big the correction is (analytic one-cycle; Babylon core b .07, g .4)')
    g = 0.4
    for foc in FOCI[:2]:
        f = np.linspace(0, 1, 101)
        v = L.vps_map(f, foc)
        D, _ = L.cycle_D(np.full_like(f, .07), np.full_like(f, g), np.zeros_like(f), v)
        db = 20 * np.log10(np.abs(D) / A + 1e-12)
        print(f'  {foc:9} v max {v.max():.2f}: H1 re A without lock: f=0 {db[0]:+.1f}, f=.25 {db[25]:+.1f}, .5 {db[50]:+.1f}, .75 {db[75]:+.1f}, 1 {db[100]:+.1f} dB; '
              f'worst {db.min():+.1f} dB; lock must add up to {np.abs(A - D).max() / A:.2f} A')
    vv = np.array([0.5, 0.75, 1.0, 1.25, 1.5, 1.75, 2.0, 2.5, 3.0, 4.0, 5.5])
    Dv, _ = L.cycle_D(np.full(len(vv), .07), np.full(len(vv), .4), np.zeros(len(vv)), vv)
    print('  H1 re A without lock vs v (formant peak at (2v-1) f0): ' + '  '.join(f'v={x}: {20 * np.log10(abs(d) / A + 1e-12):+.0f}' for x, d in zip(vv, Dv)) + ' dB')
    print('  (Babylon VPS sweep reported by you: about 26 dB between the first and weakest second; the figures above are the static endpoints.)')
    rs = np.random.default_rng(2)
    n = 6000
    b, gg, w, v = rs.uniform(0, 1.5, n), rs.uniform(0, 1, n), rs.uniform(0, 1, n), rs.uniform(.5, 5.5, n)
    Dt, _ = L.cycle_D(b, gg, w, v, N=8192)
    print('  [tested] coarse table over (b,g,w,v) 9x33x9x17, multilinear, vs exact (6000 random settings): residual after the lock |dB| p50 %.2f p99 %.1f max %.1f'
          % tuple(np.percentile(np.abs(20 * np.log10(np.abs(1 - (L.table_D(b, gg, w, v) - Dt) / A))), [50, 99, 100])))
    print('  => lock option (a) "precomputed table" is not viable over Weight x Grit x Fold x Focus (the fold alone oscillates ~7 times over its range).\n')


# ---------------------------------------------------------------- headroom (analytic cycle)
def suite_headroom(A, ref_pk):
    print(f'=== HEADROOM (analytic one cycle, before the high-pass and envelope). A = {A:.3f} (Babylon core fundamental), reference core peak {ref_pk:.3f} = {20*np.log10(ref_pk/A):+.1f} dB re A')
    print('  Nominal level: a plain sine of amplitude A sits at -6 dBFS peak. "needs" = attenuation (dB) to keep the peak at -6 dBFS = max(0, peak/A in dB).')
    N = 2048
    th = 2 * np.pi * np.arange(N) / N - np.pi / 2
    f0 = 65.41
    kmax = int(0.45 * SR / f0)
    rows = {}
    for foc, Qt in (('vps_full', 0), ('vps_red', 0), ('tpt', 8.0), ('tpt', 3.0), ('tpt', 1.5)):
        res = {'off': [], 'on': [], 'rms_off': [], 'rms_on': []}
        for acc in (0.0, 0.15):
            for b in (0, .07, .5, .9, 1.5):
                for g in (0, .2, .4, .6, .8, 1):
                    for w in (0, .2, .5, 1):
                        for fc in (0, .25, .5, .75, 1):
                            gx = min(1.0, g + acc)
                            v = L.vps_map(fc, foc) if foc != 'tpt' else 0.5
                            D, y = L.cycle_D([b], [gx], [w], [v], N=N)
                            y = y[0]
                            if foc == 'tpt':
                                Y = np.fft.rfft(y)
                                m = L.tpt_m(fc)
                                kk = np.arange(len(Y))
                                H = np.zeros(len(Y), complex)
                                H[1:kmax] = L.tpt_response(m, kk[1:kmax] * f0, Q=Qt)
                                y = np.fft.irfft(Y * H, N)
                                D = 2 * (y * np.sin(th)).mean() + 2j * (y * np.cos(th)).mean()
                            else:
                                D = D[0]
                            lk = ((A - D).real) * np.sin(th) + ((A - D).imag) * np.cos(th)
                            res['off'].append(np.abs(y).max())
                            res['on'].append(np.abs(y + lk).max())
                            res['rms_off'].append(np.sqrt(np.mean(y ** 2)))
                            res['rms_on'].append(np.sqrt(np.mean((y + lk) ** 2)))
        r = {k: np.array(v) for k, v in res.items()}
        po, pn = 20 * np.log10(r['off'] / A), 20 * np.log10(r['on'] / A)
        print(f'  {foc + (f" Q={Qt}" if Qt else ""):14} peak/A dB, {len(po)} settings (with and without a +0.15 Grit accent):  no lock: median {np.median(po):+.1f} p95 {np.percentile(po, 95):+.1f} worst {po.max():+.1f}'
              f' | lock: median {np.median(pn):+.1f} p95 {np.percentile(pn, 95):+.1f} worst {pn.max():+.1f}  => needs {max(0, pn.max()):.1f} dB worst, {max(0, np.percentile(pn, 95)):.1f} dB for 95 %')
        okr = r['rms_off'] > 1e-6
        dr = 20 * np.log10(r['rms_on'][okr] / r['rms_off'][okr])
        print(f'            rms change from the lock: median {np.median(dr):+.1f} dB, range {dr.min():+.1f} .. {dr.max():+.1f} dB ({(~okr).sum()} settings where the shaper output is silent: the lock alone leaves a pure sub)')
    print()


# ---------------------------------------------------------------- Metal boundary
def metal_case(name, f0, A, **kw):
    n = int(1.1 * SR)
    P = L.const(n, f0=f0, g=0.4, **kw)
    out = {}
    for lock in ('none', 'quad', 'corr'):
        o = sim(P, A, lock)
        wst, wph, d, ph, ok = worst(o, A, slice(int(.5 * SR), int(1.0 * SR)))
        out[lock] = dict(db=wst, ph=wph, peak=20 * np.log10(np.abs(o['y'][int(.4 * SR):]).max() / A), sub=L.sub_share(o['y'], f0))
    return out


def suite_metal(A, ref_pk):
    print('=== METAL failure boundaries: worst |dB| (and phase) of the output fundamental in the last 0.5 s, b .07, g .4, no Focus. Core only unless "fold".')
    Rs = (1.2, 1.41, 1.7, 2.3, 2.76, 3.5, 4.7, 6.3)
    Is = (0.5, 1.0, 1.5, 2.4, 3.5, 5.0)
    for pn, f0 in PITCH.items():
        tabs = {'quad': np.zeros((len(Rs), len(Is))), 'corr': np.zeros((len(Rs), len(Is))), 'none': np.zeros((len(Rs), len(Is)))}
        subs = np.zeros((len(Rs), len(Is)))
        pk = np.zeros((len(Rs), len(Is)))
        for i, R in enumerate(Rs):
            for j, I in enumerate(Is):
                res = [metal_case('', f0, A, R=R, I=I, w=w) for w in (0.0, 0.4)]
                for k in tabs:
                    tabs[k][i, j] = max(r[k]['db'] for r in res)
                subs[i, j] = max(r['corr']['sub'] for r in res)
                pk[i, j] = max(r['corr']['peak'] for r in res)
        print(f'  --- {pn} (f0 {f0} Hz): worst over fold 0 and 0.4.  rows R, columns I = {Is}')
        for k in ('none', 'quad', 'corr'):
            print(f'   {k:5}' + ''.join(f'  R={R:<4}' + ' '.join(f'{tabs[k][i, j]:6.1f}' for j in range(len(Is))) + '\n        ' for i, R in enumerate(Rs)).rstrip())
        ok = lambda t, lim: np.mean(t <= lim) * 100
        print(f'   share of grid within 0.5 / 1 / 3 dB:  quad {ok(tabs["quad"], .5):.0f}/{ok(tabs["quad"], 1):.0f}/{ok(tabs["quad"], 3):.0f} %   corr {ok(tabs["corr"], .5):.0f}/{ok(tabs["corr"], 1):.0f}/{ok(tabs["corr"], 3):.0f} %   none {ok(tabs["none"], .5):.0f}/{ok(tabs["none"], 1):.0f}/{ok(tabs["none"], 3):.0f} %')
        print(f'   sub-audio share after the high-pass (corr): median {np.median(subs):.0f} dB, worst {subs.max():.0f} dB;  peak/A with corr lock: median {np.median(pk):+.1f}, worst {pk.max():+.1f} dB')
    print('  (a one-cycle window cannot resolve a sideband closer than 1 f0 to the fundamental, so the "error" for R near 1 includes that leakage;')
    print('   the corr lock chases it, the quad lock ignores Metal and leaves it. [pending]: a perceptual verdict on which is preferable.)\n')

    print('=== INDUSTRIAL settings C5, C6, C7 and the C5 -> C6 continuum (worst |dB| / worst phase deg / peak re A dB / sub dB):')
    sets = [('C5  R1.41 I1 fold G6', dict(R=1.41, I=1.0, w=0.198)),
            ('C6  + sigma .4', dict(R=1.41, I=1.0, w=0.198, sig=0.4)),
            ('C7  R2.76 I2 G12 sigma 1', dict(R=2.76, I=2.0, w=0.466, sig=1.0))] + \
           [(f'C5+sigma {s}', dict(R=1.41, I=1.0, w=0.198, sig=s)) for s in (0.1, 0.2, 0.3)]
    for name, kw in sets:
        line = f'  {name:26}'
        for pn, f0 in PITCH.items():
            r = metal_case(name, f0, A, **kw)
            line += f' | {pn}: ' + ' '.join(f'{k}:{r[k]["db"]:.1f}/{r[k]["ph"]:.0f}' for k in ('none', 'quad', 'corr')) + f' pk {r["corr"]["peak"]:+.1f} sub {r["corr"]["sub"]:.0f}'
        print(line)
    print()


# ---------------------------------------------------------------- ramps
def suite_ramps(A, ref_pk):
    print('=== DYNAMIC RAMPS (full-range change starting at 0.5 s). Entries: worst |dB| / worst phase deg  (during the ramp and 100 ms after). comp = on.')
    n = int(1.8 * SR)
    defs = [('Weight 0->.9', 'b', 0.0, 0.9, 'none'), ('Grit .05->1', 'g', 0.05, 1.0, 'none'), ('Fold 0->1', 'w', 0.0, 1.0, 'none'),
            ('VPS full f0->1', 'f', 0.0, 1.0, 'vps_full'), ('VPS red. f0->1', 'f', 0.0, 1.0, 'vps_red'), ('TPT f0->1', 'f', 0.0, 1.0, 'tpt')]
    times = (1.0, 0.1, 0.01, 0.00073)
    for pn in ('B0', 'C2'):
        f0 = PITCH[pn]
        print(f'  --- {pn}   columns: ramp time {times} s ; each cell none | quad | corr')
        for name, key, a, b, foc in defs:
            cells = []
            for dur in times:
                kw = {key: L.ramp(n, a, b, 0.5, dur)}
                if key != 'g':
                    kw.setdefault('g', 0.4)
                P = L.const(n, f0=f0, **kw)
                c = []
                for lock in ('none', 'quad', 'corr'):
                    o = sim(P, A, lock, focus=foc)
                    wd, wp, *_ = worst(o, A, slice(int(.5 * SR), int((0.5 + dur + 0.1) * SR)))
                    c.append(f'{wd:5.1f}/{wp:3.0f}')
                cells.append(' | '.join(c))
            print(f'   {name:15}' + '   ||   '.join(cells))
    print('  step artefact (lock difference above 1 kHz, dB re A) for the 0.73 ms ramp, quad lock, B0:')
    line = '   '
    for name, key, a, b, foc in defs:
        kw = {key: L.ramp(n, a, b, 0.5, 0.00073)}
        if key != 'g':
            kw.setdefault('g', 0.4)
        P = L.const(n, f0=PITCH['B0'], **kw)
        o0, o1 = sim(P, A, 'none', focus=foc), sim(P, A, 'quad', focus=foc)
        s = slice(int(.45 * SR), int(.7 * SR))
        line += f'{name}: {L.hf_peak((o1["y"] - o0["y"])[s], A):.0f}   '
    print(line)
    print()


# ---------------------------------------------------------------- pitch
def suite_pitch(A, ref_pk):
    print('=== PITCH changes: glide (octave in 100 ms) and slow wander; with and without high-pass phase compensation.')
    n = int(1.8 * SR)
    print('  entries: worst |dB| / worst phase deg / largest phase change per cycle (deg)')
    for pn, f_lo in (('B0->B1', 30.87), ('E1->E2', 41.20), ('C2->C3', 65.41)):
        for direction in ('up', 'down'):
            a, b = (f_lo, 2 * f_lo) if direction == 'up' else (2 * f_lo, f_lo)
            line = f'  {pn} {direction:4}'
            P = L.const(n, f0=L.ramp(n, a, b, 0.5, 0.1))
            for comp in (False, True):
                for lock in ('quad', 'corr'):
                    o = sim(P, A, lock, comp=comp)
                    wd, wp, d, ph, ok = worst(o, A, slice(int(.45 * SR), int(.9 * SR)))
                    Lc = int(SR / a)
                    line += f' | comp={int(comp)} {lock}: {wd:4.2f}/{wp:4.1f}/{L.phase_jump(ph, ok, Lc):4.1f}'
            print(line)
    for pn, f0 in (('B0', 30.87), ('C2', 65.41)):
        for rate in (0.5, 5.0):
            t = np.arange(n) / SR
            P = L.const(n, f0=f0 * 2 ** (20 / 1200 * np.sin(2 * np.pi * rate * t)))
            line = f'  wander +-20 cents {rate} Hz {pn}'
            for comp in (False, True):
                for lock in ('quad', 'corr'):
                    o = sim(P, A, lock, comp=comp)
                    wd, wp, d, ph, ok = worst(o, A, slice(int(.5 * SR), int(1.7 * SR)))
                    line += f' | comp={int(comp)} {lock}: {wd:4.2f}/{wp:4.1f}'
            print(line)
    print('  (uncompensated rows are measured against A after the high-pass, so they show the known high-pass response: -0.7 dB / 58 deg at B0.)\n')


# ---------------------------------------------------------------- attacks
def note_env(n, t0, t1, att=0.003, rel=0.1):
    e = np.zeros(n)
    i0, i1 = int(t0 * SR), int(t1 * SR)
    e[i0:i1] = 1
    na, nr = int(att * SR), int(rel * SR)
    e[i0:i0 + na] = 0.5 - 0.5 * np.cos(np.pi * np.arange(na) / na)
    e[i1 - nr:i1] *= 0.5 + 0.5 * np.cos(np.pi * np.arange(nr) / nr)
    return e


def suite_attack(A, ref_pk):
    print('=== ATTACKS, Settle, legato retrigger, choke (core, g .4; Settle: g +0.3 and +0.5 semitone, tau 30 ms).')
    n = int(2.0 * SR)
    t = np.arange(n) / SR
    for pn in ('B0', 'C2'):
        f0 = PITCH[pn]
        P = L.const(n, f0=f0 * 2 ** (0.5 / 12 * np.exp(-np.clip(t - 0.3, 0, None) / 0.03) * (t >= 0.3)), g=0.4 + 0.3 * np.exp(-np.clip(t - 0.3, 0, None) / 0.03) * (t >= 0.3))
        env = note_env(n, 0.3, 1.4)
        res = {}
        for lock in ('none', 'quad', 'corr'):
            o = sim(P, A, lock)
            d, ph, ok = L.fund_track(o['y'], o['theta'], o['f0'], A)
            res[lock] = (o, d, ph, ok)
        line = f'  {pn} note with Settle:'
        for lock in ('quad', 'corr'):
            o, d, ph, ok = res[lock]
            s0 = int((0.3 + 0.003) * SR)
            seg = np.abs(d[s0:int(1.2 * SR)])
            bad = np.where(seg > 1.0)[0]
            tt = (bad.max() / SR * 1000) if len(bad) else 0.0
            cyc = SR / f0
            line += f' | {lock}: last time |err| > 1 dB = {tt:.0f} ms after attack end ({tt / 1000 * f0:.1f} cycles), worst {np.abs(d[s0:int(1.2*SR)]).max():.1f} dB'
        print(line)
        # envelope preservation: rms envelope with lock vs without, after the amplitude envelope
        sm = int(0.01 * SR)
        rmsf = lambda x: np.sqrt(np.convolve((x * env) ** 2, np.ones(sm) / sm, 'same'))
        r0, r1 = rmsf(res['none'][0]['y']), rmsf(res['quad'][0]['y'])
        m = env > 0.05
        dd = 20 * np.log10(r1[m] / r0[m])
        print(f'     amplitude envelope preserved? level change from the lock in the sounding part: median {np.median(dd):+.1f} dB, spread (p5..p95) {np.percentile(dd, 5):+.1f}..{np.percentile(dd, 95):+.1f} dB')
    # legato retrigger E1 -> C2 with Grit accent, continuous phase
    f_a, f_b = PITCH['E1'], PITCH['C2']
    P = L.const(n, f0=np.where(t < 0.8, f_a, f_b), g=np.where(t < 0.8, 0.4, 0.7))
    for lock in ('quad', 'corr'):
        o = sim(P, A, lock)
        d, ph, ok = L.fund_track(o['y'], o['theta'], o['f0'], A)
        s = slice(int(.7 * SR), int(1.1 * SR))
        ms = ok.copy()
        ms[:s.start] = False
        ms[s.stop:] = False
        print(f'  legato E1->C2 + accent step {lock}: worst {np.abs(d[ms]).max():.1f} dB / {np.abs(ph[ms]).max():.0f} deg, phase change per cycle {L.phase_jump(ph, ok, int(SR / f_a)):.1f} deg')
    # 8 ms choke then new note (new carrier phase not reset: phase continuous by construction); measure the new note's H1 lead-in
    env2 = np.ones(n)
    c0 = int(0.8 * SR)
    ch = int(0.008 * SR)
    env2[c0 - ch:c0] = 0.5 + 0.5 * np.cos(np.pi * np.arange(ch) / ch)
    env2[c0:c0 + ch] = 0.5 - 0.5 * np.cos(np.pi * np.arange(ch) / ch)
    print('  8 ms choke / retrigger: envelope applied after the lock and the high-pass, so the lock never sees it; peak of the rendered note stays within 0.1 dB of the unchoked render:')
    o = sim(L.const(n, f0=f_b), A, 'quad')
    print(f'     peak with envelope {20 * np.log10(np.abs(o["y"] * env2).max() / A):+.2f} dB re A vs without {20 * np.log10(np.abs(o["y"]).max() / A):+.2f}')
    print()


# ---------------------------------------------------------------- TPT time-varying safety (FILT-TIMEVAR-001)
def suite_tpt(A, ref_pk):
    print('=== TPT time-varying safety (Sheet FILT-TIMEVAR-001: test sweeps, extremes, automation rates). Q = 8, f0 = B0 and C2, core g .8 + fold .3.')
    n = int(1.6 * SR)
    t = np.arange(n) / SR
    for pn in ('B0', 'C2'):
        f0 = PITCH[pn]
        for name, f in (('static m=1 (fc = f0)', np.zeros(n)), ('slow sweep 1 Hz', 0.5 + 0.5 * np.sin(2 * np.pi * 1 * t)),
                        ('fast sweep 50 Hz', 0.5 + 0.5 * np.sin(2 * np.pi * 50 * t)), ('sweep at the control grid (689 Hz)', 0.5 + 0.5 * np.sin(2 * np.pi * (SR / 64) * t)),
                        ('square steps every 20 ms', (np.floor(t / 0.02) % 2).astype(float))):
            P = L.const(n, f0=f0, f=f, g=0.8, w=0.3)
            o0, o1, o2 = sim(P, A, 'none', focus='tpt'), sim(P, A, 'quad', focus='tpt'), sim(P, A, 'corr', focus='tpt')
            fin = all(np.isfinite(o['y']).all() for o in (o0, o1, o2))
            print(f'  {pn} {name:36} finite {fin}; peak re A: none {20 * np.log10(np.abs(o0["y"]).max() / A):+.1f}, quad {20 * np.log10(np.abs(o1["y"]).max() / A):+.1f}, corr {20 * np.log10(np.abs(o2["y"]).max() / A):+.1f} dB;'
                  f' fund. worst |dB| quad {worst(o1, A, slice(int(.3 * SR), n - int(.1 * SR)))[0]:.1f} corr {worst(o2, A, slice(int(.3 * SR), n - int(.1 * SR)))[0]:.1f}')
    print()


def suite_tptlim(A, ref_pk):
    print('=== TPT: does a restricted cutoff range / lower Q make the lock reliable? worst |dB| of the output fundamental over a 1 Hz sweep and 20 ms square steps (B0 | C2), quad / corr')
    n = int(1.6 * SR)
    t = np.arange(n) / SR
    sig = {'1 Hz sweep': 0.5 + 0.5 * np.sin(2 * np.pi * t), '20 ms steps': (np.floor(t / 0.02) % 2).astype(float)}
    for Qv in (8.0, 3.0):
        for mmin in (1.0, 2.0, 3.0, 6.0):
            L.Q_TPT, L.M_MIN = Qv, mmin
            line = f'  Q={Qv:<3} m_min={mmin:<3}'
            for name, f in sig.items():
                for pn in ('B0', 'C2'):
                    P = L.const(n, f0=PITCH[pn], f=f, g=0.8, w=0.3)
                    r = [worst(sim(P, A, k, focus='tpt'), A, slice(int(.3 * SR), n - int(.1 * SR)))[0] for k in ('quad', 'corr')]
                    line += f' | {name} {pn}: {r[0]:5.1f}/{r[1]:4.1f}'
            print(line)
    L.Q_TPT, L.M_MIN = 8.0, 1.0
    print()


def suite_cold(A, ref_pk):
    print('=== COLD START: the voice starts at the note-on (carrier phase 0, no warm-up). |dB| of the output fundamental at window centres 0.5, 1, 1.5, 2, 3, 4 cycles after the start')
    n = int(0.6 * SR)
    for pn in ('B0', 'C2'):
        P = L.const(n, f0=PITCH[pn])
        for lock in ('none', 'quad', 'corr'):
            o = sim(P, A, lock)
            d, ph, ok = L.fund_track(o['y'], o['theta'], o['f0'], A)
            Lc = SR / PITCH[pn]
            idx = [int(c * Lc) for c in (0.5, 1, 1.5, 2, 3, 4)]
            print(f'  {pn} {lock:5}: ' + ' '.join(f'{abs(d[i]):6.2f}' for i in idx) + '  dB   (the high-pass also starts cold; its settling is part of this)')
    print()


SUITES = dict(tptlim=suite_tptlim, cold=suite_cold, static=suite_static, headroom=suite_headroom, metal=suite_metal, ramps=suite_ramps, pitch=suite_pitch, attack=suite_attack, tpt=suite_tpt)


def main():
    e2, e6 = sys.argv[1], sys.argv[2]
    want = sys.argv[3:] or list(SUITES)
    L.load_m5(e2)
    L.build_table(f'{e6}/table.npy')
    A, pk = L.A_ref()
    print(f'A = {A:.4f}; reference core peak {pk:.4f}; sample rate {SR}, 4x oversampled shaper, quad N = {NQ}, grid {L.GRID}\n')
    for s in want:
        SUITES[s](A, pk)


if __name__ == '__main__':
    main()
