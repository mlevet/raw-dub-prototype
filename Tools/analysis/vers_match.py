import json, os, numpy as np, soundfile as sf
import vers_lib as V
import vers_gallery as G
R = V.ROOT; SR = V.SR
L = json.load(open(f'{R}/report/gallery_levels.json'))
TARGET = -12.0                          # dB RMS of the sounding bass in every file
feat = {}
for sid, s in G.SOUNDS.items():
    feat[sid] = {}
    for kind, v in L[sid].items():
        g = TARGET - v.get('bass_rms', v['rms'])
        y = sf.read(f'{R}/wav/raw/{sid}__{kind}.wav')[0]
        sf.write(f'{R}/wav/matched/{sid}__{kind}__matched.wav', (y * 10 ** (g / 20)).astype(np.float32), SR, subtype='FLOAT')
        feat[sid][kind] = dict(gain_dB=g)
    # features on the F1 note of the sustained render (1st sec of 3rd note: step 24 at 60 bpm = 6 s .. ; use E1/F1 notes)
    y = sf.read(f'{R}/wav/raw/{sid}__sustained.wav')[0]
    for nm, k, f0 in (('B0', 0, 30.87), ('E1', 1, 41.20), ('F1', 2, 43.65), ('C2', 3, 65.41)):
        t0 = k * 3.0 + 0.4
        P = V.ladder(y, f0, t0, 0.8); H = 10 * np.log10(P / P[0])
        feat[sid][nm] = dict(H2_8=[round(float(h), 1) for h in H[1:8]], D=round(float(10 * np.log10(P[1:].sum() / P[0])), 1))
# comparison files: the same phrase, each sound, 1.2 s of silence between
for kind in ('sustained', 'phrase', 'articulation', 'context'):
    seq = []
    for sid in G.SOUNDS:
        y = sf.read(f'{R}/wav/matched/{sid}__{kind}__matched.wav')[0]
        n = int(np.argmax(np.abs(y)[::-1] > 0.002)); y = y[:len(y) - n]
        seq += [y, np.zeros(int(SR * 1.2))]
    sf.write(f'{R}/wav/compare/ALL_{kind}__matched.wav', np.concatenate(seq).astype(np.float32), SR, subtype='FLOAT')
json.dump(feat, open(f'{R}/report/gallery_features.json', 'w'), indent=1)
for sid in feat: print(sid, 'F1', feat[sid]['F1'], 'B0 D', feat[sid]['B0']['D'], 'C2 D', feat[sid]['C2']['D'])
