#!/usr/bin/env python3
"""Coverage of the clean region of the Bass V2 parameter space (no heavy Grit, no heavy Fold, no Instability): random sampling through the engine, held F1 note."""
import json, sys, numpy as np
import vers_lib as V
SEED = int(sys.argv[2]) if len(sys.argv) > 2 else 7
rs = np.random.default_rng(SEED)
N = int(sys.argv[1]) if len(sys.argv) > 1 else 500
rows = []
for i in range(N):
    p = dict(Weight=float(rs.uniform(0, 1)), Grit=float(rs.uniform(0, 0.8) ** 1.3),
             Fold=float(0 if rs.random() < 0.6 else rs.uniform(0, 0.3)), Focus=float(0 if rs.random() < 0.4 else rs.uniform(0, 1)),
             Metal=float(0 if rs.random() < 0.5 else rs.uniform(0, 0.6)), MetalRatio=float(rs.choice([1.0, 1.41, 2.0, 2.76, 3.0, 4.0])), Length=1500.0)
    y = V.render(V.note_spec(f'x{SEED}', p, secs=1.7), V.ROOT + '/tmp')
    f = V.features(y, 43.65); f['params'] = p; rows.append(f)
json.dump(rows, open(V.ROOT + f'/explore/coverage_{SEED}.json', 'w'))
D = np.array([r['D'] for r in rows]); EO = np.array([r['EO'] for r in rows]); C = np.array([r['centroid_h'] for r in rows])
print('samples', N, 'dirtiness D (dB re H1): min %.1f p10 %.1f median %.1f p90 %.1f max %.1f' % (D.min(), *np.percentile(D, [10, 50, 90]), D.max()))
print('even/odd (dB): min %.1f p10 %.1f median %.1f p90 %.1f max %.1f' % (EO.min(), *np.percentile(EO, [10, 50, 90]), EO.max()))
print('centroid (harmonic number): min %.1f median %.1f max %.1f' % (C.min(), np.median(C), C.max()))
