import json, glob, numpy as np, os, sys
import vers_lib as V
rows = []
for f in glob.glob(V.ROOT + '/explore/coverage*.json'): rows += json.load(open(f))
H = np.array([r['H'] for r in rows]); n = len(rows)
print('pooled samples:', n)
D = np.array([r['D'] for r in rows]); EO = np.array([r['EO'] for r in rows])
print('pure sub (D<-30):', int((D < -30).sum()), ' D>-3:', int((D > -3).sum()), ' odd-only EO<-20:', int((EO < -20).sum()), ' EO>+15:', int((EO > 15).sum()), ' any H>H1+3 dB:', int((H[:, 1:].max(1) > 3).sum()), 'max H_k/H1 dB:', round(float(H[:, 1:].max()), 1))
T = {
 'sub':     {2: -45, 3: -45, 4: -50, 5: -50},
 'round':   {2: -12, 3: -22, 4: -34, 5: -42},
 'hollow':  {2: -32, 3: -9, 4: -36, 5: -16, 6: -40, 7: -24},
 'organ':   {2: -7, 3: -10, 4: -13, 5: -16, 6: -19, 7: -22, 8: -25},
 'vocal':   {2: -26, 3: -16, 4: -8, 5: -5, 6: -14, 7: -26, 8: -34},
 'nasal':   {2: -20, 3: -6, 4: -14, 5: -9, 6: -22, 7: -16},
}
for name, t in T.items():
    err = np.array([sum((H[i, k - 1] - v) ** 2 for k, v in t.items()) / len(t) for i in range(n)])
    # clean-region guard and simplicity tie-break
    pen = np.array([0.4 * sum(1 for kk, v in r['params'].items() if kk in ('Fold', 'Focus', 'Metal') and v > 0) for r in rows])
    order = np.argsort(err + pen)[:3]
    print(f'== {name}: target {t}')
    for i in order:
        p = {k: round(v, 3) for k, v in rows[i]['params'].items() if k != 'Length'}
        print(f'   rms err {np.sqrt(err[i]):5.1f} dB  D {D[i]:5.1f} EO {EO[i]:5.1f}  H2..H8 {np.round(H[i, 1:8], 0)}  {p}')
