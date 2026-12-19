#!/usr/bin/env python3
"""Gallery presets (Round/Snap/Bite/Hint/Rust/Rattle/Wreck) played on the demonstration phrase, rendered by the real engine from the preset alone,
compared with the experiment (and with the engine before the accent change).   parity_gallery.py OUTDIR REPO_DEMOS_DIR"""
import json, os, subprocess, sys, shutil
import numpy as np, soundfile as sf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import parity_lib as P, parity_run as R, parity_v2 as V, parity_metrics as M
SR = 44100
PRESET = {'G1_round_core': 'Round', 'G3_accent_metal_fold': 'Snap', 'G4_accent_vps_bite': 'Bite', 'G6_steady_hint': 'Hint',
          'C5_G14_phrase': 'Rust', 'C6_G15_phrase': 'Rattle', 'C7_G16_phrase': 'Wreck'}
CODE = {'G1_round_core': 'G1', 'G3_accent_metal_fold': 'G3', 'G4_accent_vps_bite': 'G4', 'G6_steady_hint': 'G6', 'C5_G14_phrase': 'C5', 'C6_G15_phrase': 'C6', 'C7_G16_phrase': 'C7'}


def main():
    out, demos = sys.argv[1], sys.argv[2]
    os.makedirs(f'{out}/gallery', exist_ok=True); os.makedirs(f'{out}/listen2', exist_ok=True); os.makedirs(demos, exist_ok=True)
    P.BASE_LEN = 0.4
    notes = P.phrase(); bpm, s, pn, rms = P.production_notes(notes)
    meta = json.load(open(f'{out}/meta.json'))
    gap = np.zeros(SR); res = {}
    for case, pr in PRESET.items():
        name = f'{CODE[case]}_{pr}'
        spec = dict(name=name, preset=pr, bpm=float(bpm), length=64, seconds=float(pn[-1]['t'] + 1.6), params={},
                    notes=[dict(step=n['step'], semi=n['semi'], accent=bool(n['acc']), scale=n['scale']) for n in pn])
        d = f'{out}/gallery'
        json.dump(spec, open(f'{d}/{name}.spec.json', 'w'), indent=1)
        subprocess.run([R.TOOL, f'{d}/{name}.spec.json', d], check=True, capture_output=True)
        shutil.copy(f'{d}/{name}.json', f'{demos}/{name}.json')
        y = sf.read(f'{d}/{name}.wav')[0][:, 0]; sf.write(f'{d}/{name}.wav', y.astype(np.float32), SR, subtype='FLOAT')
        o = sf.read(f'{out}/orig/{case}.wav')[0]; before = sf.read(f'{out}/prod/{case}.wav')[0]
        dist = V.distance(o, y, pn); dist_b = V.distance(o, before, meta[case]['notes'])
        res[name] = dict(preset=pr, after=dist, before=dist_b, rms_exp=M.rms_db(o), rms_after=M.rms_db(y), rms_before=M.rms_db(before))
        bm, ym = M.match_rms(o, before), M.match_rms(o, y)
        k = 0.89 / max(np.abs(o).max(), np.abs(bm).max(), np.abs(ym).max())
        z = np.concatenate([o, gap, bm, gap, ym]) * k
        sf.write(f'{out}/listen2/{name}__A_experiment__B_before__C_preset__matched.wav', z.astype(np.float32), SR, subtype='PCM_24')
        k2 = 0.89 / max(np.abs(o).max(), np.abs(before).max(), np.abs(y).max())
        sf.write(f'{out}/listen2/{name}__A_experiment__B_before__C_preset__raw.wav', (np.concatenate([o, gap, before, gap, y]) * k2).astype(np.float32), SR, subtype='PCM_24')
        print(name, 'normal/accent distance before', {a: round(b, 2) for a, b in dist_b.items()}, 'after', {a: round(b, 2) for a, b in dist.items()}, 'rms', round(M.rms_db(o), 1), round(M.rms_db(before), 1), round(M.rms_db(y), 1))
    json.dump(res, open(f'{out}/gallery_distance.json', 'w'), indent=1)


if __name__ == '__main__':
    main()
