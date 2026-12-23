"""Refit of C, G and D (new even-harmonic oscillator, evenGain fixed 0.1, fundamental locked) with bounded filter sweeps (famt<=3 octaves, fdec>=20 ms, res<=0.8) so that no candidate gets its character from a click. Experimental [X]. usage: arch_bound_fit.py <pid> <arch>"""
import os, sys, json, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import arch_fit as AF
from arch_phrases import PhraseTarget, phrase_params
BASE = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison/measurements/fits')
SW = dict(cut=(30, 8000, True), ktrack=(0, 1.5, False), res=(0, .8, False), famt=(0, 3, False), fdec=(20, 1000, True))
SP = {'C': dict(**SW, mixC=(0, 1, False), **AF.ENVP), 'D': dict(**SW, **AF.ENVP),
      'G': dict(layDb=(-40, 6, False), layMix=(0, 1, False), cut=(60, 8000, True), ktrack=(0, 1.5, False), famt=(0, 3, False), fdec=(20, 1000, True), hpRatio=(1, 4, False), lay_dec=(0, 40, False), **AF.ENVP)}
pid, arch = int(sys.argv[1]), sys.argv[2]; AF.SPACE[arch] = SP[arch]
T = PhraseTarget(pid); extra = phrase_params(pid, arch)
if arch == 'D': extra = {**extra, 'evenGain': 0.1, 'lockMix': 1.0, 'pwAmt': 0.0}
old = json.load(open(f'{BASE}/wide_phrase{pid}_{arch}.json'))['params']; st = {k: min(max(v, SP[arch][k][0]), SP[arch][k][1]) for k, v in old.items() if k in SP[arch]}
t0 = time.time(); best = None
for seed in (1, 2):
    p, tot, P = AF.fit(arch, T, 1, extra, seed=seed, start=st if seed == 1 else None, n_rand=120, nm_iters=140, n_starts=4, tag=f'b{pid}s{seed}')
    if best is None or tot < best[1]: best = (p, tot, P)
p, tot, P = best; json.dump(dict(params={a: float(b) for a, b in p.items()}, score=tot, parts=P), open(f'{BASE}/bound_phrase{pid}_{arch}.json', 'w'), indent=1)
print(pid, arch, 'bounded score %.2f (wide-bounds fit %.2f)  %.0fs' % (tot, json.load(open(f'{BASE}/wide_phrase{pid}_{arch}.json'))['score'], time.time() - t0))
