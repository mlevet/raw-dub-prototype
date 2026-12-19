#!/usr/bin/env python3
"""Versatility gallery: twelve clean dub-bass sounds made only with the current Bass V2 controls, rendered by the real engine (RawDubBassParity). No post-processing
except the level matching of the *_matched copies (a single gain per file). Output under ROOT: wav/raw, wav/matched, wav/compare, proj, report/gallery_features.json."""
import json, os, sys, shutil
import numpy as np, soundfile as sf
import vers_lib as V
SR = V.SR
BPM = 140.0
STEP = 15.0 / BPM
T = True; F = False
# name: (title, params, legato, accent_phrase_steps ('all' | list | None), articulation spec)
BASE = dict(Weight=0.31, Grit=0.06)
SOUNDS = {
 '01_Subsonic':  dict(title='Pure sound-system sub', p=dict(Weight=0.31, Grit=0.06, Length=600.0), acc=None,
                      art=dict(notes=[(0, 0, F, 4.0), (16, -6, F, 4.0)], length=32, note='two long sustained drops, F1 then B0')),
 '02_Round':     dict(title='Round compact digital roots', p=dict(Weight=0.808, Grit=0.498, Length=300.0), acc=None,
                      art=dict(notes=[(0, 0, F, 1), (2, 0, F, .5), (3, 7, F, .5), (6, 0, F, 1.5), (8, -1, F, 1), (11, 0, F, .5), (14, -6, F, 1.5)], length=16, note='dub bounce: short and long notes on the 16ths')),
 '03_Hollow':    dict(title='Hollow woody (odd harmonics)', p=dict(Weight=0.133, Grit=0.639, Length=260.0), acc=None,
                      art=dict(notes=[(0, 0, F, .6), (3, 7, F, .6), (6, 0, F, .6), (8, 0, F, .6), (11, 7, F, .6), (14, -1, F, .6)], length=16, note='fifth and root, short hollow notes')),
 '04_Organ':     dict(title='Organ-like sustained', p=dict(Weight=0.492, Grit=0.308, Focus=0.181, Length=700.0), acc=None,
                      art=dict(notes=[(0, 0, F, 3.0), (16, -1, F, 3.0), (24, -6, F, 2.0)], length=32, curves={'Focus': [[0, .1], [.5, .6], [1, .1]]}, note='long notes, Focus drawn slowly up and down over two bars (drawbar-like spectral movement)')),
 '05_Vocal':     dict(title='Vocal resonant (formant on H5)', p=dict(Weight=0.308, Grit=0.016, Fold=0.051, Focus=0.472, Length=500.0), acc=None,
                      art=dict(notes=[(0, 0, F, 1), (4, 0, F, 1), (8, 7, F, 1), (12, -1, F, 1)], length=16, curves={'Focus': [[0, .15], [.125, .65], [.25, .15], [.375, .65], [.5, .15], [.625, .65], [.75, .15], [.875, .65], [1, .15]]}, note='Focus drawn as a wah on every beat: the formant moves, the pitch does not')),
 '06_Reed':      dict(title='Reedy nasal (odd, H3-led)', p=dict(Weight=0.188, Grit=0.131, Fold=0.238, Length=360.0), acc=None,
                      art=dict(notes=[(0, 0, F, .5), (1, 0, F, .5), (2, 0, F, .5), (8, 7, F, .5), (10, -1, F, .5)], length=16, note='short repeated bursts')),
 '07_Pluck':     dict(title='Short plucked (Focus bite on every note)', p=dict(Weight=0.6, Grit=0.25, AccentFocus=1.0, AccentDecay=90.0, Length=110.0), acc='all',
                      art=dict(notes=[(0, 0, T, 1), (2, 7, F, 1), (4, 0, T, 1), (6, -1, F, 1), (8, 0, T, 1), (10, 7, F, 1), (12, 0, T, 1), (14, -6, F, 1)], length=16, note='8th run, accents bite, unaccented notes are plain')),
 '08_FMTick':    dict(title='Clean FM-like tick (inharmonic Metal on the attack)', p=dict(Weight=0.31, Grit=0.06, MetalRatio=2.76, AccentMetalFold=1.0, AccentDecay=45.0, Length=220.0), acc='all',
                      art=dict(notes=[(2, -6, T, 1), (6, -6, T, 1), (7, -1, T, 1), (10, -6, T, 1), (14, -1, T, 1)], length=16, note='offbeat ticks on the low notes')),
 '09_Rubber':    dict(title='Elastic rubbery (pitch settles in from above)', p=dict(Weight=0.808, Grit=0.498, Settle=100.0, Speed=130.0, Drift=5.0, Length=420.0), acc=None,
                      art=dict(notes=[(0, 0, F, 2.0), (5, 7, F, 1.0), (8, 0, F, 2.0), (13, -1, F, 1.0)], length=16, note='longer notes, the pitch elasticity is audible on each onset')),
 '10_Slide':     dict(title='Glide roots (legato slides)', p=dict(Weight=0.7, Grit=0.35, Glide=140.0, Length=600.0), legato=True, acc=None,
                      art=dict(notes=[(0, 0, F, 3.0), (4, 7, F, 3.0), (8, 0, F, 3.0), (12, -6, F, 4.0)], length=16, note='overlapping notes slide: F1 - C2 - F1 - B0')),
 '11_SubBell':   dict(title='Deep sub with occasional metallic articulation', p=dict(Weight=0.31, Grit=0.06, MetalRatio=2.76, AccentMetalFold=0.9, AccentDecay=160.0, Length=500.0), acc=[6, 13],
                      art=dict(notes=[(0, 0, F, 2.0), (6, 7, T, 1.5), (8, 0, F, 2.0), (13, -6, T, 1.5)], length=16, note='clean sub, the two accented notes ring')),
 '12_Primitive': dict(title='Primitive heavy slow bass', p=dict(Weight=0.85, Grit=0.55, Settle=-60.0, Speed=350.0, Drift=4.0, Length=900.0), acc=None,
                      art=dict(notes=[(0, -6, F, 3.0), (16, -1, F, 2.0)], length=32, note='B0 then E1, slow pitch settle and a little wander')),
}
PHRASE = [(0, 0), (3, 0), (6, 7), (10, -1), (13, -6)]          # the common phrase: F1 F1 C2 E1 B0 on 16ths of one bar at 140 BPM
DRUMS = [dict(voice='kick', preset='Babylon', steps='x.....x...x.....', level=1.0), dict(voice='perc', preset='Rim', steps='............x...', level=0.8), dict(voice='hihat', steps='..x...x...x...x.', level=0.35)]


def mk(name, s, kind):
    p = dict(V.DEF); p.update(s['p'])
    base = dict(name=name, bpm=BPM, params=p, legato=bool(s.get('legato', False)))
    if kind == 'sustained':
        p['Length'] = 2400.0; base.update(bpm=60.0, length=48, seconds=12.6)
        acc = s['acc']
        base['notes'] = [dict(step=i * 12, semi=sm, accent=(acc is not None), scale=1.0) for i, sm in enumerate((-6, -1, 0, 7))]
        if s.get('legato'): base['legato'] = False
        return base
    if kind in ('phrase', 'context'):
        acc = s['acc']
        base.update(length=16, seconds=4 * 16 * STEP + 0.7)
        base['notes'] = [dict(step=st, semi=sm, accent=(acc == 'all' or (isinstance(acc, list) and st in acc)), scale=1.0) for st, sm in PHRASE]
        if kind == 'context': base['drums'] = DRUMS
        return base
    a = s['art']; reps = 2 if a['length'] <= 16 else 1
    base.update(length=a['length'], seconds=reps * a['length'] * STEP + 0.8)
    base['notes'] = [dict(step=st, semi=sm, accent=bool(ac), scale=sc) for st, sm, ac, sc in a['notes']]
    if a.get('curves'): base['curves'] = [dict(param=k, points=v) for k, v in a['curves'].items()]
    if kind == 'articulation_context': base['drums'] = [dict(d, steps=(d['steps'] * (a['length'] // 16))) for d in DRUMS]
    return base


def rms_db(x):
    s = np.abs(x) > 0.003; return 20 * np.log10(np.sqrt(np.mean(x[s] ** 2)) + 1e-12)


def main():
    R = V.ROOT
    for d in ('wav/raw', 'wav/matched', 'wav/compare', 'proj', 'report'):
        os.makedirs(f'{R}/{d}', exist_ok=True)
    out = {}
    for sid, s in SOUNDS.items():
        out[sid] = {}
        for kind in ('sustained', 'phrase', 'articulation', 'context', 'articulation_context'):
            nm = f'{sid}__{kind}'
            sp = mk(nm, s, kind)
            y = V.render(sp, f'{R}/tmp')
            sf.write(f'{R}/wav/raw/{nm}.wav', y.astype(np.float32), SR, subtype='FLOAT')
            shutil.copy(f'{R}/tmp/{nm}.json', f'{R}/proj/{nm}.json')
            out[sid][kind] = dict(rms=rms_db(y), peak=float(20 * np.log10(np.abs(y).max())))
            # bass-only twin of the context renders: the gain that level-matches the bass in the mix
            if kind in ('context', 'articulation_context'):
                sp2 = dict(sp); sp2['name'] = nm + '__bassonly'; sp2.pop('drums')
                yb = V.render(sp2, f'{R}/tmp'); out[sid][kind]['bass_rms'] = rms_db(yb)
        print(sid, {k: round(v['rms'], 1) for k, v in out[sid].items()}, flush=True)
    json.dump(out, open(f'{R}/report/gallery_levels.json', 'w'), indent=1)


if __name__ == '__main__':
    main()
