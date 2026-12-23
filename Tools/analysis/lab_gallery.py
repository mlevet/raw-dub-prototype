"""Listening gallery (local only, never in the repo): per reference track, identical notes/timing in every variant.
   0 original bass stem   1 current Bass V2 (production envelope, one static timbre)   2 + amplitude envelope   3 + register timbre   4 both   5 both + measured per-note levels
   Raw = lab output as rendered (production voice gain); matched = RMS of the active part matched to the reference bass stem.
   Comparison files: the SAME reference drums stem under the original bass stem and under each matched variant.
   Also writes a grid-snapped engine project per track (playable in RawDub, no audio, notes only; stays local)."""
import os, sys, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from lab_study import *
from lab_register import mech_G, ladders, SPEC
import soundfile as sf

GAL = f'{ROOT}/gallery'
ENVCFG = {   # chosen from lab_envelope fits + same-chain onset measures (see the report); atk requested (raised cosine, ms)
 'truth':    dict(env=2, atk_ms=3, dec_db_s=12, rel_ms=160, relift=0.0),
 'heights':  dict(env=2, atk_ms=3, dec_db_s=12, rel_ms=160, relift=0.0),
 'warming':  dict(env=2, atk_ms=3, dec_db_s=6, rel_ms=160, relift=0.0),
 'kitachi':  dict(env=1, atk_ms=15, dec_db_s=0, rel_ms=60),
 'highrise': dict(env=1, atk_ms=3, dec_db_s=0, rel_ms=60),
}
REGMECH = {'truth': 'A', 'heights': 'B_post', 'warming': 'C_post', 'kitachi': 'D', 'highrise': 'D'}
BPMT = {'truth': (140.13, 58.8), 'heights': (131.815, 60.393), 'warming': (123.9, 59.906), 'kitachi': (119.885, 108.639), 'highrise': (134.21, 58.372)}


def active_rms(y, floor=-40):
    e = np.abs(y); thr = e.max() * 10 ** (floor / 20); m = e > thr; return np.sqrt(np.mean(y[m] ** 2)) if m.any() else 1e-9


def fade(y, ms=8):
    n = int(ms * 1e-3 * SR); y = y.copy(); r = np.linspace(0, 1, n); r = r[:, None] if y.ndim == 2 else r; y[:n] *= r; y[-n:] *= r[::-1]; return y


def wr(path, y, sr=SR):
    os.makedirs(os.path.dirname(path), exist_ok=True); sf.write(path, y.astype(np.float32), sr, subtype='PCM_24')


def engine_spec(key, L, tune, notes, name):
    step = L['step_s']; notes = [n for n in notes if 0 <= n['step'] < 64]
    Ls = [max(.02, n['len_steps'] * step - REL_MS / 1000) for n in notes]; Length = float(np.median(Ls) * 1000)
    base = dict(DEFAULTS); base.update(TIMBRE[key]); base.update(Tune=float(tune), Length=Length)
    keep = ('Weight', 'Grit', 'Fold', 'Focus', 'Metal', 'Instability', 'MetalRatio', 'Length', 'Tune', 'Glide', 'Drift', 'Settle', 'Speed', 'AccentMetalFold', 'AccentFocus', 'AccentDecay')
    seen = {}; out = []
    for n, l in zip(notes, Ls):
        s = int(np.floor(n['step'] + .5)); 
        if s in seen: continue
        seen[s] = 1; out.append(dict(step=s, semi=int(n['semi']), accent=False, scale=float(np.clip(l * 1000 / Length, .25, 4.0))))
    return dict(name=name, bpm=L['bpm'], length=64, seconds=64 * step + .5, params={k: base[k] for k in keep}, notes=out, legato=any(n['legato'] for n in notes))


def run(key):
    L, tune, notes, cerr = notes_from(key); Ll, _, notes_l, _ = notes_from(key, levels=True)
    ex, dur = ref_excerpt(key, L); n = int(dur * SR)
    refb = ex['bass'][:n]; drums = ex['drums'][:n]; orig = ex['orig'][:n]
    rf = json.load(open(f'{W}/analysis/{key}/register_fit.json'))
    base = base_G(key); A = rf['A']['params']; Gst = dict(base, Weight=A[0], Grit=A[1])
    Greg = mech_G(key, REGMECH[key], rf[REGMECH[key]]['params'], base)
    env = ENVCFG[key]
    V = {'1_current_BassV2': (notes, Gst), '2_amplitude': (notes, dict(Gst, **env)), '3_register_timbre': (notes, Greg),
         '4_amplitude+register': (notes, dict(Greg, **env)), '5_both+note_levels': (notes_l, dict(Greg, **env))}
    D = f'{GAL}/{key}'; ref_rms = active_rms(refb)
    wr(f'{D}/0_original_bass_stem.wav', fade(refb)); wr(f'{D}/0_original_mix.wav', fade(orig), SR)
    ref_active = np.abs(refb) > np.abs(refb).max() * .01
    dr = drums / (np.abs(drums).max() + 1e-9) * .5 if False else drums
    tab = {}
    for name, (nt, G) in V.items():
        y = render(key, nt, dur, G, f'gal_{key}')[:n]
        if len(y) < n: y = np.pad(y, (0, n - len(y)))
        g = ref_rms / active_rms(y)
        if np.abs(y * g).max() > .95: print('   NOTE', name, 'matched peak %.1f dBFS: trimmed to -1 dBFS (file only)' % (20 * np.log10(np.abs(y * g).max()))); g = g * .89 / np.abs(y * g).max()
        wr(f'{D}/raw/{name}.wav', fade(y)); wr(f'{D}/matched/{name}.wav', fade(y * g))
        m = np.zeros((n, 2)); m[:, 0] = m[:, 1] = y * g; mix = drums[:, :2] + m if drums.ndim == 2 else m
        wr(f'{D}/with_reference_drums/{name}.wav', fade(mix))
        # measures: same chain on both
        er = env_error(refb, y * g); nw = [dict(t=x['t'] - PRE, dur=ln['dur'], f0=x['freq']) for x, ln in zip(nt, L['notes'])]
        nw = [q for q in nw if q['dur'] >= .15 and q['t'] >= 0 and q['t'] + q['dur'] < dur - .02]
        tr = ladders(refb, nw); tl = ladders(y * g, nw); d = np.array([a - b for a, b in zip(tl, tr) if a is not None and b is not None])
        tab[name] = dict(env_rms_db=er, ladder_rms_db=float(np.sqrt(np.mean(d ** 2))), per_harmonic=[float(np.sqrt(np.mean(d[:, k] ** 2))) for k in range(d.shape[1])], gain_to_match_db=float(20 * np.log10(g)))
    mixr = np.zeros((n, 2)); mixr[:, 0] = mixr[:, 1] = refb
    wr(f'{D}/with_reference_drums/0_original_bass_stem.wav', fade(drums[:, :2] + mixr if drums.ndim == 2 else mixr))
    # envelope periodicity (1 s vs 4 s structure): autocorrelation of the 50 ms-smoothed low band envelope
    def acf(y):
        e = env_db(y[:n], 50)[::int(.05 * SR)]; e = np.maximum(e, e.max() - 40); e = e - e.mean(); c = np.correlate(e, e, 'full')[len(e) - 1:]; return c / c[0]
    lag_steps = lambda c, T: c[int(round(T / .05))] if int(round(T / .05)) < len(c) else np.nan
    pr = {k: [float(lag_steps(acf(y), T)) for T in (1., 2., 4.)] for k, y in (('reference', refb), ('1_current_BassV2', render(key, notes, dur, Gst, 'gal_p')[:n]))}
    tab['_acf_1s_2s_4s'] = pr
    # grid-snapped playable project (production engine, 16th grid, notes only)
    sp = engine_spec(key, L, tune, notes, f'{key}__gridsnapped')
    os.makedirs(f'{D}/engine_project', exist_ok=True); json.dump(sp, open(f'{D}/engine_project/{key}__gridsnapped.spec.json', 'w'), indent=1)
    import subprocess
    subprocess.run([ENG, f'{D}/engine_project/{key}__gridsnapped.spec.json', f'{D}/engine_project'], check=True, capture_output=True)
    json.dump(dict(tune=tune, bpm=L['bpm'], notes=len(notes), env=env, mech=REGMECH[key], table=tab), open(f'{D}/gallery_table.json', 'w'), indent=1)
    print(key, 'tune %.2f' % tune)
    for k, v in tab.items():
        if k.startswith('_'): print('   ', k, {a: np.round(b, 2).tolist() for a, b in v.items()})
        else: print('   %-22s env err %5.2f dB | ladder err %5.2f dB (H2..H5 %s) | match gain %+.1f dB' % (k, v['env_rms_db'], v['ladder_rms_db'], np.round(v['per_harmonic'], 1), v['gain_to_match_db']))


if __name__ == '__main__':
    for k in (sys.argv[1:] or list(BPMT)): run(k)
