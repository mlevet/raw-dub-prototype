"""Refit of C, D (and G for fairness) on the five phrases with widened parameter bounds. Experimental [X]. usage: arch_wide.py <pid> <arch>"""
import os, sys, json, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import arch_fit as AF
from arch_phrases import PhraseTarget, phrase_params
BASE = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison/measurements/fits')
WIDE = {
 'C': dict(cut=(30, 8000, True), ktrack=(0, 1.5, False), res=(0, .95, False), famt=(0, 6, False), fdec=(5, 1000, True), mixC=(0, 1, False), **AF.ENVP),
 'D': dict(cut=(30, 8000, True), ktrack=(0, 1.5, False), res=(0, .95, False), famt=(0, 6, False), fdec=(5, 1000, True), sawMix=(0, 1, False), pw=(.02, .5, False), pwAmt=(0, .48, False), pwDec=(10, 800, True), **AF.ENVP),
 'G': dict(layDb=(-40, 6, False), layMix=(0, 1, False), cut=(60, 8000, True), ktrack=(0, 1.5, False), famt=(0, 6, False), fdec=(5, 1000, True), hpRatio=(1, 4, False), lay_dec=(0, 40, False), **AF.ENVP)}
pid, arch = int(sys.argv[1]), sys.argv[2]; AF.SPACE[arch] = WIDE[arch]
T = PhraseTarget(pid); extra = phrase_params(pid, arch); old = json.load(open(f'{BASE}/phrase{pid}.json'))[arch]; t0 = time.time(); best = None
for seed in (1, 2):
    p, tot, P = AF.fit(arch, T, 1, extra, seed=seed, start=old['params'] if seed == 1 else None, n_rand=120, nm_iters=140, n_starts=4, tag=f'w{pid}s{seed}')
    if best is None or tot < best[1]: best = (p, tot, P)
p, tot, P = best
json.dump(dict(params={a: float(b) for a, b in p.items()}, score=tot, parts=P, old_score=old['score']), open(f'{BASE}/wide_phrase{pid}_{arch}.json', 'w'), indent=1)
print(pid, arch, 'old %.2f new %.2f  (%.0fs)' % (old['score'], tot, time.time() - t0))
