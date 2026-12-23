"""Step 1 of Bass V3: how much do engines F and D lose when their parameters are reduced to the few that would be exposed? Refit (protocol 2, same quick settings as the stored fits) with the other parameters fixed; compare scores with the stored full fits. usage: arch_reduce_fit.py <ref> ; ref in truthg prowling tnt babylon2 nomadix2. Local only."""
import os, sys, json, time, importlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); ref = sys.argv[1]; sys.argv = sys.argv[:1]
importlib.import_module(f'arch_{ref}_run' if ref != 'truthg' else 'arch_truthg_run')
import arch_fit
from arch_fit import *
BASE = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison'); full = json.load(open(f'{BASE}/measurements/fits/{ref}.json'))
RED = {'F': dict(free=['tilt', 'evenG', 'hiDecay', 'ro_hz', 'dec_db_s', 'rel_ms'], fixed=dict(hiDelay=45.0, ro_k=0.3)),
       'D': dict(free=['cut', 'famt', 'sawMix', 'res', 'dec_db_s', 'rel_ms'], fixed=dict(ktrack=0.56, pw=0.2, pwAmt=0.22, fdec=100.0))}
T = Target(ref); k = dict(n_rand=40, nm_iters=60); out = {}; t0 = time.time(); orig = {a: dict(arch_fit.SPACE[a]) for a in RED}
for arch, r in RED.items():
    arch_fit.SPACE[arch] = {n: orig[arch][n] for n in r['free']}
    p, tot, P = fit(arch, T, 2, None, extra=r['fixed'], **k); out[arch] = dict(params={a: float(b) for a, b in p.items()}, score=tot, full_score=full[f'P2_{arch}']['score'], parts=P)
    print(ref, arch, 'reduced %.2f vs full %.2f (%.0f s)' % (tot, full[f'P2_{arch}']['score'], time.time() - t0), flush=True)
json.dump(out, open(f'{BASE}/measurements/fits/reduced_{ref}.json', 'w'), indent=1, default=float)
