"""Original minimal dub phrases on B0 E1 F1 G1 A1 C2 E2 G2 (two or three notes, no automation, no effects, no saturation beyond the voice itself).
   Each phrase in two renders at identical notes: current Bass V2 (production envelope, one timbre) and the proposed gate (attack, natural decay, release) with the register-dependent timbre (pdW/pdG).
   Both raw (same slider values -> same peak scale) and RMS-matched. Local only."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from lab_lib import *
import soundfile as sf
BPM = 72.0; STEP = 60 / BPM / 4
PITCH = dict(B0=30.87, E1=41.20, F1=43.65, G1=49.0, A1=55.0, C2=65.41, E2=82.41, G2=98.0)
# (start step, steps, ratio): long note, short answer one step after, rest, final held fifth/octave-less repeat; three shapes rotated for variety of rhythm, deliberately sparse
SHAPES = [[(0, 6, 1.0), (8, 2, 1.0)], [(0, 3, 1.0), (6, 1, 1.0), (10, 4, 1.0)], [(0, 10, 1.0)], [(2, 4, 1.0), (8, 2, 1.0)], [(0, 2, 1.0), (4, 2, 1.0), (8, 6, 1.0)],
          [(0, 8, 1.0), (12, 1, 1.0)], [(1, 5, 1.0), (8, 3, 1.0)], [(0, 14, 1.0)]]
BASEG = dict(DEFAULTS, Weight=.45, Grit=.35)
PROP = dict(env=1, atk_ms=8, dec_db_s=9, rel_ms=140)
REG = dict(pdW=-.25, pdG=-.45, pd_ref=60.0)   # fewer harmonics as pitch rises, as in High Rise / Kitachi fits (D)


def rms(y): m = np.abs(y) > np.abs(y).max() * .01; return np.sqrt(np.mean(y[m] ** 2))


def fade(y, ms=8):
    n = int(ms * 1e-3 * SR); y = y.copy(); y[:n] *= np.linspace(0, 1, n); y[-n:] *= np.linspace(1, 0, n); return y


os.makedirs(f'{ROOT}/gallery/minimal_phrases/matched', exist_ok=True); os.makedirs(f'{ROOT}/gallery/minimal_phrases/raw', exist_ok=True)
rows = []
for (name, f), shape in zip(PITCH.items(), SHAPES):
    notes = [dict(t=.2 + s * STEP, gate=max(.03, d * STEP - .055), freq=f, level=.85) for s, d, _ in shape]
    secs = .2 + 16 * STEP + .4
    ys = {}
    for tag, G in (('current', BASEG), ('proposed', dict(BASEG, **PROP, **REG))):
        y, _ = run_lab(notes, secs, G, f'ph_{name}'); ys[tag] = y
    g = rms(ys['current']) / rms(ys['proposed'])
    top = max(np.abs(ys['current']).max(), np.abs(ys['proposed']).max() * g); gm = min(1.0, .89 / top)   # common trim keeps the match
    for tag, y in ys.items():
        sf.write(f'{ROOT}/gallery/minimal_phrases/raw/{name}_{tag}.wav', fade(y).astype(np.float32), SR, subtype='PCM_24')
        sf.write(f'{ROOT}/gallery/minimal_phrases/matched/{name}_{tag}.wav', fade(y * (g if tag == 'proposed' else 1) * gm).astype(np.float32), SR, subtype='PCM_24')
    h = lambda y: 20 * np.log10(np.abs(y).max())
    rows.append((name, f, [(s, d) for s, d, _ in shape], h(ys['current']), h(ys['proposed']), 20 * np.log10(g)))
    print('%s %.1f Hz notes %s  peak current %.1f / proposed %.1f dBFS  match gain %+.1f dB' % (name, f, [(s, d) for s, d, _ in shape], rows[-1][3], rows[-1][4], rows[-1][5]))
