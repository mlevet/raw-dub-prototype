"""Measurements on the fitted architectures: fundamental behaviour with and without compensation (lock), headroom, infrasonic energy, articulation discontinuities, cost;
and random-parameter diversity coverage.   arch_measure.py"""
import os, sys, json, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from arch_fit import *
from arch_phrases import PHR, PhraseTarget, phrase_params
BASE = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison'); FITS = f'{BASE}/measurements/fits'
PITCH = dict(B0=30.87, E1=41.20, F1=43.65, G1=49.0, A1=55.0, C2=65.41, E2=82.41, G2=98.0)
ARCHS = list('ABCDEFG')


class Shim:
    def __init__(self, notes, dur): self.notes = notes; self.dur = dur


def pitch_notes(f, gate=.9): return [dict(t=PRE + .1, gate=gate, freq=f, level=.85)]


def met(y, f):
    a, b = int(.5 * SR), int(.95 * SR); seg = y[a:b]
    s = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), 1 << 18)); fr = np.fft.rfftfreq(1 << 18, 1 / SR)
    h1 = 20 * np.log10(s[(fr > f * .97) & (fr < f * 1.03)].max() / len(seg) * 4 + 1e-12)
    sub = 20 * np.log10(np.sqrt(np.sum(s[fr < 20] ** 2)) / np.sqrt(np.sum(s[(fr > 20) & (fr < 400)] ** 2)) + 1e-12)
    h = harmonics(seg, SR, f, 5)
    return dict(h1=float(h1), rms=float(20 * np.log10(np.sqrt(np.mean(seg ** 2)) + 1e-12)), peak=float(20 * np.log10(np.abs(y).max() + 1e-12)), sub20=float(sub), h2=float(h[1]), h3=float(h[2]))


def bright(arch, P, k):
    """k in {0,1,2} -> low / fitted / high brightness setting of the fitted parameter set"""
    q = dict(P); m = [.5, 1, 2][k]
    if arch in ('A', 'B'): q['Grit'] = [.1, q.get('Grit', .4), .9][k]
    elif arch in ('C', 'D', 'G'): q['cut'] = q['cut'] * m
    elif arch == 'E': q['idx0'] = q['idx0'] * m; q['idxS'] = q['idxS'] * m
    elif arch == 'F': q['tilt'] = max(0, q['tilt'] + [6, 0, -6][k])
    return q


def click(y, t):
    d = np.abs(np.diff(y)); a = int(t * SR); loc = d[a - int(.003 * SR):a + int(.003 * SR)].max(); st = d[a - int(.08 * SR):a - int(.03 * SR)].max(); return float(loc / max(st, 1e-12))


def main():
    fits = json.load(open(f'{FITS}/phrase1.json')); out = {}
    for a in ARCHS:
        P0 = {**fits[a]['params']}; out[a] = {}
        for lock in (0, 1):
            R = {}
            rows = {nm: met(render(a, Shim(pitch_notes(f), 1.4), build_params(a, P0), f'ms_{a}', lock=lock), f) for nm, f in PITCH.items()}
            h1 = np.array([r['h1'] for r in rows.values()]); rm = np.array([r['rms'] for r in rows.values()])
            R['h1_range_db'] = float(np.ptp(h1)); R['rms_range_db'] = float(np.ptp(rm)); R['worst_peak_dbfs'] = float(max(r['peak'] for r in rows.values())); R['sub20_worst_db'] = float(max(r['sub20'] for r in rows.values()))
            R['crest_worst_db'] = float(max(r['peak'] - r['rms'] for r in rows.values())); R['h2_by_pitch'] = {k: round(v['h2'], 1) for k, v in rows.items()}; R['h3_by_pitch'] = {k: round(v['h3'], 1) for k, v in rows.items()}
            # timbre moves at fixed pitch: H1 / RMS change over low/fitted/high brightness (F1, C2, G2)
            sw = {}
            for nm in ('F1', 'C2', 'G2'):
                mm = [met(render(a, Shim(pitch_notes(PITCH[nm]), 1.4), build_params(a, bright(a, P0, k)), f'ms_{a}b', lock=lock), PITCH[nm]) for k in range(3)]
                sw[nm] = dict(h1=float(np.ptp([m['h1'] for m in mm])), rms=float(np.ptp([m['rms'] for m in mm])), peak=float(max(m['peak'] for m in mm)))
            R['timbre_sweep'] = sw
            # same-pitch retrigger and legato fifth (Glide 0): discontinuity ratios
            q = build_params(a, P0)
            y = render(a, Shim([dict(t=PRE + .1, gate=.3, freq=43.65, level=.85), dict(t=PRE + .25, gate=.3, freq=43.65, level=.85)], 1.0), q, f'ms_{a}r', lock=lock); R['retrigger_click'] = click(y, .25)
            y = render(a, Shim([dict(t=PRE + .1, gate=.5, freq=43.65, level=.85), dict(t=PRE + .4, gate=.5, freq=65.41, level=.85, legato=True)], 1.2), q, f'ms_{a}l', lock=lock); R['legato_fifth_click'] = click(y, .4)
            out[a][f'lock{lock}'] = R
        # cost: wall time per audio second for a 8 s render (prototype, os 8, float64 control, single thread)
        t0 = time.time(); render(a, Shim([dict(t=PRE + .1 + .9 * i, gate=.8, freq=43.65, level=.85) for i in range(8)], 8.0), build_params(a, P0), f'ms_{a}c', os_=8); out[a]['cost_wall_s_per_audio_s'] = (time.time() - t0) / 8.0
        print(a, 'lock0 H1 range %.1f / lock1 %.1f; peak %.1f / %.1f; sub20 %.1f / %.1f; legato click %.1f / %.1f' % (out[a]['lock0']['h1_range_db'], out[a]['lock1']['h1_range_db'], out[a]['lock0']['worst_peak_dbfs'], out[a]['lock1']['worst_peak_dbfs'], out[a]['lock0']['sub20_worst_db'], out[a]['lock1']['sub20_worst_db'], out[a]['lock0']['legato_fifth_click'], out[a]['lock1']['legato_fifth_click']), flush=True)
    json.dump(out, open(f'{BASE}/measurements/fundamental_and_articulation.json', 'w'), indent=1)
    # ---- diversity: random parameter sets, one note F1 and one C2; coverage of the (H2, H3) ladder plane among clean settings (250-1000 Hz <= -25 dB re 25-100 Hz)
    rng = np.random.default_rng(7); div = {}
    for a in ARCHS:
        space = {k: v for k, v in SPACE[a].items() if k not in ENV_KEYS}; cells = set(); clean = 0; tries = 0; H = []
        while clean < 60 and tries < 1200:
            tries += 1; u = rng.random(len(space)); p = to_phys(space, u)
            if a == 'E': p['ratio'] = float(rng.choice(E_RATIOS))
            if a == 'B': p.update(pdW=0.0, pdG=0.0, lp_post_hz=3000.0)
            y = render(a, Shim(pitch_notes(43.65), 1.4), build_params(a, p), f'dv_{a}', lock=None if a in ('A', 'B') else 0)
            seg = y[int(.5 * SR):int(.95 * SR)]
            if np.abs(seg).max() < 1e-5: continue
            h = harmonics(seg, SR, 43.65, 8); f, pw = welch(seg, SR, nperseg=1 << 14)
            up = 10 * np.log10(pw[(f >= 250) & (f < 1000)].sum() + 1e-20) - 10 * np.log10(pw[(f >= 25) & (f < 100)].sum() + 1e-20)
            if up <= -25:
                clean += 1; cells.add((int((max(h[1], -60) + 60) // 6), int((max(h[2], -60) + 60) // 6))); H.append([max(h[1], -60), max(h[2], -60), max(h[3], -60), max(h[4], -60)])
        H = np.array(H) if H else np.zeros((1, 4))
        div[a] = dict(tries=tries, clean=clean, clean_fraction=clean / tries, cells_occupied_by_60_clean=len(cells), cells_possible=121, h2_range=[float(H[:, 0].min()), float(H[:, 0].max())], h3_range=[float(H[:, 1].min()), float(H[:, 1].max())], h2_h3_corr=float(np.corrcoef(H[:, 0], H[:, 1])[0, 1]) if len(H) > 2 else 0.0)
        print(a, div[a], flush=True)
    json.dump(div, open(f'{BASE}/measurements/diversity.json', 'w'), indent=1)


if __name__ == '__main__': main()
