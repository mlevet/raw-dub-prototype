"""E6 library: offline bass voice model with an internal Sub Lock, and separate fundamental/phase/transient/headroom/LF metrics.

Nothing here is production code. Conventions (assessment 6.2/6.3, Sheet claims named where used):
  carrier angle  theta = 2 pi phi - pi/2  (one place: x = sin(theta) at neutral; VPS uses x = -cos(2 pi g(phi)) = sin(2 pi g - pi/2))
  fundamental of a signal Y:  Y_1 = Im{ D e^{j theta} } = a1 sin(theta) + b1 cos(theta),  D = a1 + j b1,
                              a1 = 2<Y sin(theta)>, b1 = 2<Y cos(theta)> over one cycle      [derived; first Fourier coefficient, DFT-CONV-001]
  core           s = tanh(k (x + b)),  k = M5(g)  (E2 mapping)
  fold           y = (1 - m) s + m sin(G s),  w in [0,1]: G = pi/2 + (24 - pi/2) w,  m = min(1, 8 w)
  Metal          x = sin(2 pi g_v(phi_w) - pi/2 + I sin(2 pi R phi_u + sigma n))   phi_u unwrapped; n = noise rms 1, lowpass 1.5 kHz (modulator only)
  Focus VPS      g_v: SYN-VPS-001 at d = 1/2: 2 v phi (phi < 1/2), v + 2 (1 - v)(phi - 1/2) otherwise. For v > 1 the phase map is NON-monotone
                 (declared: allowed, as in the E3 spectra).  mapping 'vps_full': v = .5 + 5 f ; 'vps_red': v = .5 + 1.5 f^2
  Focus TPT      FILT-TPT-001 update order, R = 1/(2Q), Q = 8, fc = m f0, m = 20^(1 - f), after the shaper, at the base rate
  Sub Lock       adds Im{ (D_T - D_F) e^{j theta} } before the fixed high-pass.  D_F from a table over (b, g, w, v)  ('table', needs no state; knows
                 nothing about Metal/Instability) or from a one-cycle causal correlation of the pre-lock signal ('corr').
                 TPT: table D_F is multiplied by the closed-form filter response (derived: H = 1 / (1 - t^2 + j 2R t), t = tan(pi f0/fs)/g).
  High-pass      2nd-order Butterworth 20 Hz, then the amplitude envelope. D_T = A  (uncompensated) or A / H_hp(f0(t)) (compensated).
  Oversampling   4x around the shaper, decimated with resample_poly. No hidden limiter anywhere.
"""
import os

import numpy as np
from scipy.signal import butter, resample_poly, sosfilt, sosfreqz

SR = 44100
OS = 4
HP_FC = 20.0
SOS_HP = butter(2, HP_FC / (SR / 2), 'high', output='sos')
Q_TPT = 8.0

_m5 = None
TABLE = None


def load_m5(e2dir):
    global _m5
    _m5 = np.load(f'{e2dir}/mapM5.npy')


def g2k(g):
    return np.interp(g, _m5[0], _m5[1])


def fold_gm(w):
    w = np.asarray(w, float)
    return np.pi / 2 + (24 - np.pi / 2) * w, np.minimum(1.0, 8 * w)


def vps_map(f, kind):
    f = np.asarray(f, float)
    return 0.5 + 5.0 * f if kind == 'vps_full' else 0.5 + 1.5 * f ** 2


M_MIN = 1.0


def tpt_m(f):
    return np.maximum(20.0 ** (1 - np.asarray(f, float)), M_MIN)


def gv(phi_w, v):
    return np.where(phi_w < 0.5, 2 * v * phi_w, v + 2 * (1 - v) * (phi_w - 0.5))


def shaper(x, b, k, w):
    s = np.tanh(k * (x + b))
    G, m = fold_gm(w)
    return np.where(m > 0, (1 - m) * s + m * np.sin(G * s), s)


# ---------------------------------------------------------------- table (a1, b1) over (b, g, w, v)
AX_B = np.array([0, .07, .15, .3, .5, .7, .9, 1.2, 1.5])
AX_G = np.linspace(0, 1, 33)
AX_W = np.array([0, .05, .1, .2, .35, .5, .7, .85, 1.0])
AX_V = np.array([.5, .55, .6, .7, .8, 1, 1.25, 1.5, 1.75, 2, 2.5, 3, 3.5, 4, 4.5, 5, 5.5])


def cycle_D(b, g, w, v, N=2048):
    """D = a1 + j b1 of the memoryless shaped cycle, broadcastable arrays (1-D)."""
    b, g, w, v = (np.atleast_1d(np.asarray(a, float))[:, None] for a in (b, g, w, v))
    phi = (np.arange(N) / N)[None, :]
    th = 2 * np.pi * phi - np.pi / 2
    x = np.sin(2 * np.pi * gv(phi, v) - np.pi / 2)
    y = shaper(x, b, g2k(g), w)
    a1 = 2 * (y * np.sin(th)).mean(1)
    b1 = 2 * (y * np.cos(th)).mean(1)
    return a1 + 1j * b1, y


def build_table(path=None):
    global TABLE
    if path and os.path.exists(path):
        TABLE = np.load(path)
        return
    B, Gg, W, V = np.meshgrid(AX_B, AX_G, AX_W, AX_V, indexing='ij')
    flat = [a.ravel() for a in (B, Gg, W, V)]
    D = np.empty(len(flat[0]), complex)
    for i in range(0, len(D), 600):
        D[i:i + 600] = cycle_D(*(a[i:i + 600] for a in flat))[0]
    TABLE = D.reshape(B.shape)
    if path:
        np.save(path, TABLE)


def table_D(b, g, w, v):
    """multilinear interpolation of the table at per-sample parameters (1-D arrays)."""
    idx = [np.interp(a, ax, np.arange(len(ax))) for a, ax in zip((b, g, w, v), (AX_B, AX_G, AX_W, AX_V))]
    lo = [np.minimum(np.floor(i).astype(int), len(ax) - 2) for i, ax in zip(idx, (AX_B, AX_G, AX_W, AX_V))]
    fr = [i - l for i, l in zip(idx, lo)]
    out = 0
    for corner in range(16):
        wgt = 1.0
        ii = []
        for d in range(4):
            bit = (corner >> d) & 1
            ii.append(lo[d] + bit)
            wgt = wgt * (fr[d] if bit else 1 - fr[d])
        out = out + wgt * TABLE[ii[0], ii[1], ii[2], ii[3]]
    return out


def hp_response(f0):
    _, h = sosfreqz(SOS_HP, worN=np.atleast_1d(f0).astype(float), fs=SR)
    return h


def tpt_response(m, f0, Q=None):
    Q = Q_TPT if Q is None else Q
    g = np.tan(np.pi * np.minimum(m * f0, 0.45 * SR) / SR)
    t = np.tan(np.pi * f0 / SR) / g
    return 1.0 / (1 - t ** 2 + 1j * (1 / Q) * t)


def A_ref():
    """reference fundamental amplitude: the Babylon core (b .07, k 2.03), no fold, no focus."""
    g = float(np.interp(2.03, _m5[1], _m5[0]))
    D, y = cycle_D([0.07], [g], [0.0], [0.5])
    return float(abs(D[0])), float(np.abs(y).max())


# ---------------------------------------------------------------- voice
def _noise(n, rs, os_=OS):
    """Instability noise: generated at the BASE rate (rms 1, lowpass 1.5 kHz) and interpolated, so every oversampling factor sees the same signal."""
    nb = n // os_ + 2
    z = sosfilt(butter(2, 1500 / (SR / 2), output='sos'), rs.standard_normal(nb))
    z = z / z.std()
    return np.interp(np.arange(n) / os_, np.arange(nb), z)


GRID = 32          # ControlGrid.h: controlGridSize


def lanes(P, keys=('b', 'g', 'w', 'f', 'I', 'sig'), grid=None):
    """emulate ControlGrid lanes: targets sampled at grid points, per-sample linear ramp from the previous target (one period late)."""
    n = len(P['f0'])
    gr = GRID if grid is None else grid
    i = np.arange(n)
    if gr == 0:                                  # ideal: every parameter exactly per sample, no lane
        return dict(P), i // GRID, np.zeros(n)
    k, fr = i // gr, (i % gr) / gr
    out = dict(P)
    for key in keys:
        T = P[key][::gr]
        prev = T[np.maximum(k - 1, 0)]
        out[key] = prev + (T[np.minimum(k, len(T) - 1)] - prev) * fr
    return out, k, fr


def quad_grid_D(Pl, k, fr, v_sr, N):
    """exact one-cycle D (N samples per cycle) at each grid target, ramped like the lanes."""
    idx = np.arange(0, len(v_sr), GRID)
    Dg = cycle_D(Pl_t(Pl, 'b', idx), Pl_t(Pl, 'g', idx), Pl_t(Pl, 'w', idx), v_sr[idx], N=N)[0]
    prev = Dg[np.maximum(k - 1, 0)]
    return prev + (Dg[np.minimum(k, len(Dg) - 1)] - prev) * fr


def Pl_t(Pl, key, idx):
    # lane value that equals the target at a grid point: the target of period k is reached at the END of period k, so
    # the grid-target values are the raw parameter values at the grid points (stored by lanes() in Pl['_raw'])
    return Pl['_raw'][key][idx]


N_QUAD = 512


def render(P, A, lock='none', comp=True, focus='none', os_=OS, seed=1, nquad=None, grid=None, xlp=None):
    """P: dict of arrays (length n at SR): f0, b, g, w, f, I, R, sig. Returns dict(y, pre, lock, theta)."""
    n = len(P['f0'])
    raw = P
    P, kk_, fr_ = lanes(P, grid=grid)
    P['_raw'] = raw
    up = lambda a: np.interp(np.arange(n * os_) / os_, np.arange(n), a)
    f0o = up(P['f0'])
    phi_u = np.cumsum(f0o / (SR * os_))
    phi_w = phi_u % 1.0
    v = np.full(n * os_, 0.5)
    v_sr = np.full(n, 0.5)
    if focus.startswith('vps'):
        v_sr = vps_map(P['f'], focus)
        v = up(v_sr)
    nz = _noise(n * os_, np.random.default_rng(seed), os_) if np.any(P['sig'] > 0) else 0.0
    Io, Ro, so = up(P['I']), float(P['R'][0]), up(P['sig'])      # R is constant within a note
    arg = 2 * np.pi * gv(phi_w, v) - np.pi / 2 + Io * np.sin(2 * np.pi * Ro * phi_u + so * nz)
    xs = np.sin(arg)
    if xlp:                                     # E9 test: 2nd-order lowpass on the phase-mapped carrier before the shaper (xlp = cutoff / f0)
        xs = sosfilt(butter(2, min(xlp * float(f0o[0]), 0.45 * SR * os_) / (SR * os_ / 2), output='sos'), xs)
    y = shaper(xs, up(P['b']), g2k(up(P['g'])), up(P['w']))
    Y = resample_poly(y, 1, os_)[:n]
    theta = 2 * np.pi * phi_u[::os_][:n] - np.pi / 2
    f0 = P['f0']
    H_t = 1.0
    if focus == 'tpt':
        m = tpt_m(P['f'])
        gg = np.tan(np.pi * np.minimum(m * f0, 0.45 * SR) / SR)
        kk = 1.0 / Q_TPT
        out = np.empty(n)
        s1 = s2 = 0.0
        for i in range(n):                      # FILT-TPT-001 update order
            g_ = gg[i]
            d = 1.0 / (1 + kk * g_ + g_ * g_)
            hp = (Y[i] - (kk + g_) * s1 - s2) * d
            bp = g_ * hp + s1
            s1 = g_ * hp + bp
            lp = g_ * bp + s2
            s2 = g_ * bp + lp
            out[i] = lp
        Y = out
        H_t = tpt_response(m, f0)
    lk = np.zeros(n)
    if lock != 'none':
        if lock == 'quad':
            vr = vps_map(raw['f'], focus) if focus.startswith('vps') else np.full(n, 0.5)
            D_F = quad_grid_D(P, kk_, fr_, vr, nquad or N_QUAD) * H_t
        elif lock == 'table':
            D_F = table_D(P['b'], P['g'], P['w'], v_sr) * H_t
        else:                                  # causal one-cycle correlation of the pre-lock signal
            z = 2 * Y * (np.sin(theta) + 1j * np.cos(theta))
            c = np.concatenate([[0], np.cumsum(z)])
            L = np.maximum(2, np.round(SR / f0).astype(int))
            i = np.arange(1, n + 1)
            D_F = (c[i] - c[np.maximum(i - L, 0)]) / L
        D_T = A / hp_response(f0) if comp else A + 0j
        D_L = D_T - D_F
        lk = D_L.real * np.sin(theta) + D_L.imag * np.cos(theta)
    out = sosfilt(SOS_HP, Y + lk)
    return dict(y=out, pre=Y, lock=lk, theta=theta, f0=f0)


# ---------------------------------------------------------------- metrics (separate)
def fund_track(y, theta, f0, A):
    """centred one-cycle demodulation. Returns (amp_dB re A, phase_deg re the target sin(theta), valid mask)."""
    n = len(y)
    z = 2 * y * (np.sin(theta) + 1j * np.cos(theta))
    c = np.concatenate([[0], np.cumsum(z)])
    L = np.maximum(2, np.round(SR / f0).astype(int))
    i = np.arange(n)
    lo, hi = i - L // 2, i - L // 2 + L
    ok = (lo >= 0) & (hi <= n)
    D = np.zeros(n, complex)
    D[ok] = (c[hi[ok]] - c[lo[ok]]) / L[ok]
    return 20 * np.log10(np.abs(D) / A + 1e-12), np.degrees(np.angle(D)), ok


def phase_jump(ph, ok, L):
    """largest change of the phase error between windows one cycle apart (continuity), degrees."""
    d = np.abs(np.angle(np.exp(1j * np.radians(ph[L:])) / np.exp(1j * np.radians(ph[:-L])), deg=True))
    m = ok[L:] & ok[:-L]
    return d[m].max() if m.any() else np.nan


def sub_share(y, f0, a=0.3):
    x = y[int(a * SR):]
    n = 1 << 17
    X = np.abs(np.fft.rfft(x[:n] * np.hanning(min(len(x), n)), n)) ** 2
    fr = np.fft.rfftfreq(n, 1 / SR)
    return 10 * np.log10(X[(fr > 0.5) & (fr < 0.6 * np.median(f0))].sum() / X[fr > 0.5].sum() + 1e-20)


def hf_peak(diff, A):
    """step-artefact: peak of a 1 kHz high-passed difference signal re A, dB."""
    z = sosfilt(butter(4, 1000 / (SR / 2), 'high', output='sos'), diff)
    return 20 * np.log10(np.abs(z).max() / A + 1e-12)


def const(n, **kw):
    d = dict(f0=65.41, b=0.07, g=float(np.interp(2.03, _m5[1], _m5[0])), w=0.0, f=0.0, I=0.0, R=0.0, sig=0.0)
    d.update(kw)
    return {k: np.full(n, v, float) if np.isscalar(v) else np.asarray(v, float) for k, v in d.items()}


def ramp(n, a, b, t0, dur):
    t = np.arange(n) / SR
    return a + (b - a) * np.clip((t - t0) / max(dur, 1e-9), 0, 1)
