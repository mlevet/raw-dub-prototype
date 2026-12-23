"""Verify that RawDubBassLab with production settings reproduces the engine (RawDubBassParity)."""
import sys; import os; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from lab_lib import *
bpm = 120.0; step = 60 / bpm / 4
cases = {
 'plain': dict(P=dict(Weight=.5, Grit=.5, Length=300., Tune=43.65), notes=[(0, 0, 1), (4, 7, 1), (6, -2, 1), (8, 0, 2), (12, 12, 1)], legato=False),
 'settle_accent': dict(P=dict(Weight=.3, Grit=.3, Length=400., Settle=80., Speed=90., AccentMetalFold=.5, AccentFocus=.4, AccentDecay=120., Tune=43.65), notes=[(0, 0, 1, True), (4, 5, 1), (8, 0, 1, True)], legato=False),
 'legato_glide': dict(P=dict(Weight=.4, Grit=.4, Length=500., Glide=120., Tune=43.65), notes=[(0, 0, 1), (2, 7, 1), (4, 3, 1), (10, 0, 1)], legato=True),
}
for name, c in cases.items():
    P = dict(DEFAULTS); P.update(c['P'])
    notes_e = [dict(step=n[0], semi=n[1], accent=(len(n) > 3 and n[3]), scale=n[2]) for n in c['notes']]
    spec = dict(name='ver_' + name, bpm=bpm, length=16, seconds=1.95, params=P, notes=notes_e, legato=c['legato'])
    ye = run_engine(spec)
    notes_l = [dict(t=n[0] * step, gate=n[2] * P['Length'] / 1000, freq=P['Tune'] * 2 ** (n[1] / 12), level=.85, legato=c['legato'], accent=(len(n) > 3 and n[3])) for n in c['notes']]
    G = {k: P[k] for k in ('Weight', 'Grit', 'Fold', 'Focus', 'Metal', 'MetalRatio', 'Settle', 'Speed', 'Glide', 'AccentMetalFold', 'AccentFocus', 'AccentDecay')}
    yl, env = run_lab(notes_l, 1.95, G, 'lab_' + name)
    n = min(len(ye), len(yl))
    best = None
    for lag in range(-200, 200):               # the engine has a start latency
        a, b = (ye[max(0, lag):n + min(0, lag)], yl[max(0, -lag):n - max(0, lag)])
        m = min(len(a), len(b)); a, b = a[:m], b[:m]
        c_ = np.dot(a, b) / (np.linalg.norm(a) * np.linalg.norm(b) + 1e-12)
        if best is None or c_ > best[0]: best = (c_, lag, np.dot(a, b) / np.dot(b, b), np.sqrt(np.mean((a - b * np.dot(a, b) / np.dot(b, b)) ** 2)) / np.sqrt(np.mean(a ** 2)))
    print(f'{name}: correlation {best[0]:.5f} at lag {best[1]} samples, engine/lab gain {best[2]:.3f}, residual rms {20*np.log10(best[3]+1e-12):.1f} dB re engine')
