"""Extra (identified-only) variant: two-operator PM restricted to harmonic ratios 1, 2, 3, per reference (Protocol 2). arch_extra.py KEY"""
import os, sys, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from arch_fit import *
import soundfile as sf
BASE = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison'); key = sys.argv[1]
T = Target(key); out = None
for r in (1.0, 2.0, 3.0):
    p, tot, P = fit('E', T, 2, None, n_rand=40, nm_iters=70, ratio=r, tag=f'h{r}', n_starts=2)
    if out is None or tot < out[1]: out = (p, tot, P)
p, tot, P = out; n = len(T.ref); y = render('E', T, build_params('E', p), f'ex_{key}', os_=16)[:n]; g = T.rms / active_rms(y)
sf.write(f'{BASE}/individual_renders/{key}/protocol2/Eh_raw.wav', y.astype(np.float32), SR, subtype='FLOAT'); sf.write(f'{BASE}/individual_renders/{key}/protocol2/Eh_matched.wav', (y * g).astype(np.float32), SR, subtype='PCM_24')
json.dump(dict(params={k: float(v) for k, v in p.items()}, score=tot, parts=P, gain_db=float(20 * np.log10(g))), open(f'{BASE}/measurements/fits/{key}_Eharmonic.json', 'w'), indent=1); print(key, tot, p)
