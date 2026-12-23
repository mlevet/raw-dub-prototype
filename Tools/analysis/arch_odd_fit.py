"""D with odd harmonics only (square: sawMix 0, pw 0.5, pwAmt 0) refitted on octave dialogue; sweep bounded to avoid clicks (famt<=3, fdec>=20 ms). Experimental [X]."""
import os, sys, json, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import arch_fit as AF
from arch_phrases import PhraseTarget, phrase_params
BASE = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison/measurements/fits')
AF.SPACE['D'] = dict(cut=(30, 8000, True), ktrack=(0, 1.5, False), res=(0, .8, False), famt=(0, 3, False), fdec=(20, 1000, True), **AF.ENVP)
T = PhraseTarget(4); odd = dict(sawMix=0.0, pw=0.5, pwAmt=0.0); extra = {**phrase_params(4, 'D'), **odd}; old = json.load(open(f'{BASE}/wide_phrase4_D.json')); best = None; t0 = time.time()
st = {k: min(max(v, AF.SPACE['D'][k][0]), AF.SPACE['D'][k][1]) for k, v in old['params'].items() if k in AF.SPACE['D']}
for seed in (1, 2):
    p, tot, P = AF.fit('D', T, 1, extra, seed=seed, start=st if seed == 1 else None, n_rand=100, nm_iters=120, n_starts=4, tag=f'odd{seed}')
    if best is None or tot < best[1]: best = (p, tot, P)
p, tot, P = best; json.dump(dict(params={a: float(b) for a, b in p.items()}, score=tot, parts=P), open(f'{BASE}/odd_phrase4_D.json', 'w'), indent=1)
print('odd D refit score %.2f (wide D %.2f)  %.0fs' % (tot, old['score'], time.time() - t0), {k: round(v, 2) for k, v in p.items()})
