"""Envelope / register-timbre / Sub Lock study on the corrected literal transcriptions (see docs/architecture/BASS_V2_ENVELOPE_REGISTER_STUDY.md)."""
import os, sys, json, itertools
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from lab_lib import *
from ref5_lib import load, lp, bp, envdb, harmonics, peak_freq, W
from scipy.signal import resample_poly

# timbre of each reference from the nearest engine renders (ref5_fit.py), slider units
TIMBRE = {
 'truth':    dict(Weight=.706, Grit=.071, Fold=.173, MetalRatio=4.0),
 'heights':  dict(Weight=.743, Grit=.012, Metal=.551, MetalRatio=1.0),
 'warming':  dict(Weight=.955, Grit=.065),
 'kitachi':  dict(Weight=.222, Grit=.454),
 'highrise': dict(Weight=.222, Grit=.454),
}
REL_MS = 55.0
PRE = 1.0     # lead-in (s) rendered before the window so that notes carried into it have their attack before t=0; cut by render()


def literal(key, tag='A'):
    return json.load(open(f'{W}/analysis/{key}/literal_{tag}.json'))


def snap_tune(L):
    """Tune such that equal-tempered semitone offsets fit the measured pitches (least squares on cents); returns Tune, list of (semi, cents error)."""
    f = np.array([n['f0'] for n in L['notes']])
    best = None
    for tune in np.arange(30, 70, .05):
        semi = np.round(12 * np.log2(f / tune)); err = 1200 * np.log2(f / (tune * 2 ** (semi / 12)))
        c = np.sqrt(np.mean(err ** 2))
        if best is None or c < best[0]: best = (c, tune)
    tune = best[1]; semi = np.round(12 * np.log2(f / tune)).astype(int)
    d = np.array([n['dur'] for n in L['notes']]); tot = {}
    for s_, dd in zip(semi, d): tot[s_] = tot.get(s_, 0) + dd
    top = max(tot, key=tot.get); tune = tune * 2 ** (top / 12); semi = np.round(12 * np.log2(f / tune)).astype(int)
    return tune, semi, 1200 * np.log2(f / (tune * 2 ** (semi / 12)))


def notes_from(key, tag='A', gate_min=.02, levels=False):
    L = literal(key, tag); step = L['step_s']; tune, semi, cerr = snap_tune(L)
    notes = []; med = float(np.median([n['lvl'] for n in L['notes']]))
    for n, s in zip(L['notes'], semi):
        gate = max(gate_min, n['len_steps'] * step - REL_MS / 1000)
        notes.append(dict(t=PRE + n['step'] * step, carry=bool(n.get('carry')), gate=gate, freq=tune * 2 ** (s / 12), level=.85 * (10 ** ((n['lvl'] - med) / 20) if levels else 1.0), lvl=n['lvl'], legato=bool(n.get('legato')), semi=int(s), step=n['step'], len_steps=n['len_steps']))
    for i in range(len(notes) - 1):      # a legato note needs the previous gate to still be open when it starts (BassVoice rule)
        if notes[i + 1]['legato'] and abs(notes[i]['t'] + notes[i]['len_steps'] * step - notes[i + 1]['t']) < .02:
            notes[i]['gate'] = notes[i]['len_steps'] * step + .02
    return L, tune, notes, cerr


def ref_excerpt(key, L):
    sr = 44100
    t0 = L['start']; dur = L['steps'] * L['step_s']
    out = {}
    for w in ('bass', 'drums', 'orig'):
        y, s_ = load(key, w, mono=False if w != 'bass' else True)
        a, b = int(t0 * s_), int((t0 + dur) * s_)
        seg = y[a:b]
        out[w] = resample_poly(seg, 44100, s_, axis=0) if s_ != 44100 else seg
    return out, dur


def env_db(y, ms=10):
    return envdb(lp(y, SR, 220), SR, ms)


def env_error(ref, y, floor=40):
    n = min(len(ref), len(y)); r = env_db(ref[:n]); e = env_db(y[:n])
    act = r > r.max() - floor
    off = np.median((r - e)[act & (e > e.max() - floor)]) if (act & (e > e.max() - floor)).any() else 0
    rc = np.maximum(r, r.max() - floor); ec = np.maximum(e + off, r.max() - floor)
    return float(np.sqrt(np.mean((rc - ec) ** 2)))


def render(key, notes, dur, G, name, with_env=False):
    y, e = run_lab(notes, PRE + dur + .15, G, name)
    a = int(PRE * SR)
    return (y[a:], e[a:]) if with_env else y[a:]


def base_G(key, **kw):
    G = dict(DEFAULTS); G.update(TIMBRE[key])
    keep = ('Weight', 'Grit', 'Fold', 'Focus', 'Metal', 'MetalRatio', 'Settle', 'Speed', 'Glide', 'AccentMetalFold', 'AccentFocus', 'AccentDecay')
    G = {k: G[k] for k in keep}; G.update(kw); return G
