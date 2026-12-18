"""Bass V2 parity audit, step 2: the ladder from the experiment to the production sound, one factor at a time (python model until the last rung).
  L0  the experiment as published (4x shaper, internal values, Babylon timing, gain 0.5/A, no master)
  L0b same at the production's fixed 8x
  L1  + the values the UI sliders can actually reach (0.01 steps through the production tapers)
  L2  + the production sequencer: tempo grid, semitone pitches (Tune 43.65), note lengths from per-step Decay scale
  L3  + production accent semantics (accent amounts capped at 1.0, step level +2.6 dB, Grit bump drawn as a 14-point DRAW curve) and the voice gain 0.209*2/.85*step
  L4  + the master stage tanh(0.9 x)
  L5  the real production engine (RawDubBassParity), rendered from the saved project
"""
import json, os, sys
import numpy as np
import soundfile as sf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import parity_lib as P  # noqa: E402
import parity_run as R  # noqa: E402
import e6_lib as L  # noqa: E402
from e6_listen import phrase_params  # noqa: E402
from e7_listen import accent_env  # noqa: E402

SR = L.SR


def l0(case, A, os_=4, base_override=None):
    c = P.CASES[case]
    notes = P.phrase()
    nn = [dict(start=n['on'] + 0.09 - 0.15 + (notes[0]['on'] - 0.15) * 0 , f0=n['f0'], accent=n['acc']) for n in notes]
    # phrase_params wants the E1 note dicts: rebuild them from the originals
    from e6_listen import pick_phrase
    raw_notes = pick_phrase(f'{P.BASS_V2}/E1')
    n_samp = None
    base = dict(c['base'])
    if base_override:
        base.update(base_override)
    Pm, env = phrase_params(raw_notes, extra=base if base else None)
    n = len(Pm['f0'])
    for k, (tau, amp) in c['push'].items():
        Pm[k] = (Pm[k] if k in Pm else np.zeros(n)) + accent_env(n, raw_notes, tau, amp)
    y = L.render(Pm, A, lock='corr', comp=True, focus=c['focus'], os_=os_, nquad=512)['y'] * env
    return y * 0.5 / A


def main():
    out = sys.argv[1]
    L.load_m5(f'{P.BASS_V2}/E2'); A, _ = L.A_ref()
    os.makedirs(f'{out}/ladder', exist_ok=True)
    table = {}
    for case in P.CASES:
        spec = json.load(open(f'{out}/spec/{case}.json'))
        meta = json.load(open(f'{out}/meta.json'))[case]
        info = dict(step=15.0 / meta['bpm'], notes=meta['notes'], achieved=meta['achieved'])
        ach = {k: v for k, v in meta['achieved'].items() if k in ('R', 'I', 'w', 'sig', 'f')}
        rungs = {}
        rungs['L0_experiment_4x'] = sf.read(f'{out}/orig/{case}.wav')[0]
        rungs['L0b_experiment_8x'] = l0(case, A, os_=8)
        rungs['L1_slider_values'] = l0(case, A, os_=8, base_override=ach)
        rungs['L2_prod_grid_unity'] = R.model_on_grid(case, spec, info, A, master=False, e7push=True, unity=True)
        rungs['L3_prod_accents_gain'] = R.model_on_grid(case, spec, info, A, master=False)
        rungs['L4_master_tanh'] = R.model_on_grid(case, spec, info, A)
        rungs['L5_production_engine'] = sf.read(f'{out}/prod/{case}.wav')[0]
        for k, v in rungs.items():
            sf.write(f'{out}/ladder/{case}__{k}.wav', np.asarray(v, np.float32), SR, subtype='FLOAT')
        print(case, 'done')


if __name__ == '__main__':
    main()
