"""Bass V2 parity audit, shared pieces: the experimental phrase, the inverse of the production slider tapers, the cases, the spec files for
RawDubBassParity, and the Python model fed with exactly what the production sequencer plays ('model on the production grid').
Offline only; Source/ untouched."""
import json, os, re, sys
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import e6_lib as L  # noqa: E402
from e6_listen import pick_phrase  # noqa: E402

SR = L.SR
BASS_V2 = os.path.expanduser('~/Music/RawDub Analysis/bass_v2')
SRC = os.path.join(HERE, '..', '..', 'Source')


def tapers():
    txt = open(f'{SRC}/BassV2Tables.h').read()
    out = {}
    for name in ('kMetalTaper', 'kInstabTaper'):
        m = re.search(name + r'\[33\] = \{([^}]*)\}', txt)
        out[name] = np.array([float(x.strip().rstrip('f')) for x in m.group(1).split(',')])
    # Fold and Focus: the slider IS the depth since the mapping change (the retired tapers are in legacy_fold_focus_tapers.json)
    out['kFoldTaper'] = out['kFocusTaper'] = np.linspace(0.0, 1.0, 33)
    return out


TAP = tapers()


def fwd(tab, u):
    return float(np.interp(u * 32.0, np.arange(33), TAP[tab]))


def inv(tab, value, step=0.01):
    """slider u (quantised to the UI step) whose taper value is nearest to `value`; returns (u, achieved value)."""
    t = TAP[tab]
    best = None
    for k in range(int(round(1 / step)) + 1):
        u = k * step
        v = fwd(tab, u)
        if best is None or abs(v - value) < abs(best[1] - value):
            best = (u, v)
    return best


# ----------------------------------------------------------------------------------------------- phrase on the production grid
def phrase():
    notes = pick_phrase(f'{BASS_V2}/E1')
    t0 = notes[0]['start'] - 0.09
    return [dict(on=n['start'] - 0.09 - t0 + 0.15, f0=n['f0'], acc=bool(n['accent'])) for n in notes]


def fit_grid(notes, lo=60.0, hi=90.0):
    on = np.array([n['on'] for n in notes])
    best = None
    for bpm in np.arange(lo, hi, 0.01):
        s = 15.0 / bpm
        steps = np.round((on - on[0]) / s)
        err = on[0] + steps * s - on
        r = np.sqrt(np.mean(err ** 2))
        if best is None or r < best[0]:
            best = (r, bpm, steps.astype(int), err)
    return best


TUNE = 43.65
OFFSET0 = 0.15


BASE_LEN = 0.3


def production_notes(notes):
    """quantised onsets (s), semitones, accents, holds (s) for the production sequencer; time 0 is the first step."""
    r, bpm, steps, err = fit_grid(notes)
    s = 15.0 / bpm
    out = []
    for i, n in enumerate(notes):
        semi = int(round(12 * np.log2(n['f0'] / TUNE)))
        end = (steps[i + 1] * s - 0.02) if i + 1 < len(notes) else steps[i] * s + 0.7
        end = min(end, steps[i] * s + 0.7)
        hold = (end - steps[i] * s) - 0.003 - 0.1
        # per-step Decay scale on top of the base Length 300 ms, snapped to the UI's eighth-octave grid
        scale = float(np.clip(2.0 ** (round(np.log2(max(hold, 0.075) / BASE_LEN) * 8) / 8), 0.25, 4.0))
        out.append(dict(step=int(steps[i]), t=steps[i] * s, semi=semi, acc=n['acc'], hold=BASE_LEN * scale, scale=scale, f0=TUNE * 2 ** (semi / 12.0)))
    return bpm, s, out, r


# ----------------------------------------------------------------------------------------------- cases (experimental internals)
# internal (python) values; accent pushes as in e7_listen: g bump on accented notes always, plus the case's own pushes
CASES = {
    'G1_round_core':        dict(base={}, push={}, focus='none'),
    'G3_accent_metal_fold': dict(base={'R': 1.41}, push={'I': (0.12, 0.45), 'w': (0.15, 0.12)}, focus='none'),
    'G4_accent_vps_bite':   dict(base={}, push={'f': (0.15, 0.25)}, focus='vps_full'),
    'G6_steady_hint':       dict(base=dict(R=1.41, I=0.2, w=0.04, sig=0.05, f=0.06), push={}, focus='vps_full'),
    'C5_G14_phrase':        dict(base=dict(R=1.41, I=1.0, w=0.198), push={}, focus='none'),
    'C6_G15_phrase':        dict(base=dict(R=1.41, I=1.0, w=0.198, sig=0.4), push={}, focus='none'),
    'C7_G16_phrase':        dict(base=dict(R=2.76, I=2.0, w=0.466, sig=1.0), push={}, focus='none'),
}
E7_FILE = {'G1_round_core': 'G1_round_core', 'G3_accent_metal_fold': 'G3_accent_metal_fold', 'G4_accent_vps_bite': 'G4_accent_vps_bite',
           'G6_steady_hint': 'G6_steady_hint', 'C5_G14_phrase': 'G14_C5_phrase', 'C6_G15_phrase': 'G15_C6_phrase', 'C7_G16_phrase': 'G16_C7_phrase'}

GRIT_BASE, GRIT_ACCENT, GRIT_TAU = 0.4, 0.25, 0.1
LENGTH_PATTERN = 64


def sliders(base):
    """UI slider values (0.01 steps) for the internal values, the achieved internal values, and the errors."""
    ui, ach = {}, {}
    ui['Weight'] = 0.216; ach['b'] = 1.5 * 0.216 ** 2           # the default: bias 0.07
    ui['Grit'] = GRIT_BASE; ach['g'] = GRIT_BASE
    for key, tab, name in (('w', 'kFoldTaper', 'Fold'), ('f', 'kFocusTaper', 'Focus'), ('I', 'kMetalTaper', 'Metal'), ('sig', 'kInstabTaper', 'Instability')):
        want = base.get(key, 0.0)
        u, v = inv(tab, want)
        ui[name] = round(u, 2); ach[key] = v
    ui['MetalRatio'] = base.get('R', 1.41); ach['R'] = base.get('R', 1.41)
    return ui, ach


def grit_curve(pn, s_total):
    """Grit DRAW curve (16 points max) approximating the experiment's accent bump: 0.4 + 0.25 exp(-t/0.1) from each accented onset."""
    pts = [[0.0, GRIT_BASE]]
    for n in pn:
        if not n['acc']:
            continue
        t = n['t']
        for dt, v in ((-0.0126 * s_total / 12.6, GRIT_BASE), (0.0, GRIT_BASE + GRIT_ACCENT), (0.1, GRIT_BASE + GRIT_ACCENT * np.exp(-1.0)), (0.35, GRIT_BASE + GRIT_ACCENT * np.exp(-3.5))):
            pts.append([(t + dt) / s_total, v])
    pts.append([1.0, GRIT_BASE])
    return pts


def make_spec(name, case, with_grit_curve=True, accent_amount=1.0, accent_decay=None):
    notes = phrase()
    bpm, s, pn, rms_err = production_notes(notes)
    ui, ach = sliders(case['base'])
    P = dict(ui)
    P.update(Length=300.0)
    push = case['push']
    if 'I' in push or 'w' in push:
        P['AccentMetalFold'] = accent_amount
        P['AccentDecay'] = accent_decay or push['I'][0] * 1000
    if 'f' in push:
        P['AccentFocus'] = accent_amount
        P['AccentDecay'] = accent_decay or push['f'][0] * 1000
    seq = [dict(step=n['step'], semi=n['semi'], accent=bool(n['acc'] and push), scale=n['scale']) for n in pn]
    # Python's G1/G6/C5-7 have accents too (a Grit bump only): the engine treats an Accent step as +2.6 dB louder, so those cases mark nothing
    spec = dict(name=name, bpm=float(bpm), length=LENGTH_PATTERN, seconds=float(pn[-1]['t'] + 1.6), params=P, notes=seq)
    if with_grit_curve:
        spec['curves'] = [dict(param='Grit', points=grit_curve(pn, LENGTH_PATTERN * s))]
    return spec, dict(bpm=bpm, step=s, notes=pn, achieved=ach, timing_rms=rms_err)


def push_curves(pn, push, s_total):
    """DRAW curves (UI-reachable) reproducing the experiment's accent push exactly as drawn envelopes: value -> slider u by the inverse taper."""
    tabs = {'I': ('Metal', 'kMetalTaper'), 'w': ('Fold', 'kFoldTaper'), 'f': ('Focus', 'kFocusTaper')}
    curves = []
    for key, (tau, amp) in push.items():
        name, tab = tabs[key]
        u = lambda v: float(np.interp(v, TAP[tab], np.arange(33) / 32.0))
        pts = [[0.0, 0.0]]
        for n in pn:
            if not n['acc']:
                continue
            t = n['t']
            for dt, v in ((-0.003, 0.0), (0.0, amp), (tau, amp * np.exp(-1.0)), (3.0 * tau, amp * np.exp(-3.0))):
                pts.append([(t + dt) / s_total, u(v)])
        pts.append([1.0, 0.0])
        curves.append(dict(param=name, points=pts))
    return curves


def make_spec_curves(name, case):
    """same musical content, but the accent push is DRAWN (Metal/Fold/Focus curves at the experiment's depth) rather than the Accent knobs."""
    spec, info = make_spec(name, case)
    spec['params'].update(AccentMetalFold=0.0, AccentFocus=0.0)
    for n in spec['notes']:
        n['accent'] = False
    s_total = spec['length'] * info['step']
    spec['curves'] = spec.get('curves', []) + push_curves(info['notes'], case['push'], s_total)
    return spec, info
