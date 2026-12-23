#!/usr/bin/env python3
"""Representative transcription on a 16th grid.  ref5_transcribe.py KEY BPM T0 CYCLES [--bars 2] [--spb 4]
T0 = time of a downbeat (s) picked from the drums; prints each cycle as a row of steps."""
import sys, os, json, argparse, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ref5_lib import *
ap = argparse.ArgumentParser(); ap.add_argument('key'); ap.add_argument('bpm', type=float); ap.add_argument('t0', type=float)
ap.add_argument('cycles', type=int); ap.add_argument('--bars', type=float, default=2); ap.add_argument('--spb', type=int, default=4)
ap.add_argument('--beats', type=int, default=4); ap.add_argument('--quiet', action='store_true')
a = ap.parse_args()
J = json.load(open(f'{W}/analysis/{a.key}/notes_full.json'))['notes']
step = 60 / a.bpm / a.spb; L = int(a.bars * a.beats * a.spb); cyc = L * step
# grid phase from the onsets of the passage, then rotate to start after the longest empty run
_on = np.array([n['t'] for n in J if a.t0 <= n['t'] < a.t0 + a.cycles * cyc and n['dur'] > .07])
ph = np.angle(np.exp(2j * np.pi * _on / step).mean()) / (2 * np.pi) * step
g0 = ph % step
cnt = np.zeros(L)
for t in _on: cnt[int(round(((t - g0) / step)) % L)] += 1
best, run, bs = 0, 0, 0
for i in range(2 * L):
    if cnt[i % L] == 0: run += 1
    else:
        if run > best: best, bs = run, i
        run = 0
start = bs % L
a.t0 = g0 + math.floor((a.t0 - g0) / cyc) * cyc + start * step
rows = []
resid = []
for c in range(a.cycles):
    s0 = a.t0 + c * cyc
    row = {}
    for n in J:
        if s0 - .5 * step <= n['t'] < s0 + cyc - .5 * step and n['dur'] > .07:
            x = (n['t'] - s0) / step; k = int(round(x)); resid.append((x - k) * step * 1000)
            row[k] = (n['note'], n['dur'] / step, n['lvl'], n['f0'], n['f_start'], n['f_end'])
    rows.append(row)
resid = np.array(resid)
print(f'{a.key}: {a.bpm} BPM, step {step*1000:.1f} ms, {L} steps/cycle ({cyc:.2f} s). Onset residual to grid: median {np.median(resid):+.0f} ms, 10-90% {np.percentile(resid,10):+.0f}..{np.percentile(resid,90):+.0f} ms, |x|>step/3: {np.mean(abs(resid)>step*1000/3)*100:.0f}%')
allsteps = sorted(set(k for r in rows for k in r))
print('step : ' + '  '.join(f'c{c}' .ljust(14) for c in range(a.cycles)))
for k in allsteps:
    cells = []
    for r in rows:
        if k in r:
            n = r[k]; cells.append(f'{n[0]:<3}{n[1]:4.1f}st{n[2]:5.1f}'.ljust(14))
        else: cells.append('.'.ljust(14))
    print(f'{k:3d}  : ' + '  '.join(cells))
# repetition: fraction of cycle pairs where (step, note, round dur) identical
ids = [set((k, v[0], round(v[1])) for k, v in r.items()) for r in rows]
sims = [len(ids[i] & ids[i + 1]) / max(1, len(ids[i] | ids[i + 1])) for i in range(len(ids) - 1)]
print('cycle-to-cycle identity (Jaccard of step/pitch/rounded duration): ' + ' '.join('%.2f' % s for s in sims))

# ---- consensus pattern over all cycles: per step majority pitch group, median duration, presence fraction
fall = np.array([v[3] for r in rows for v in r.values()])
srt = np.sort(np.log2(fall) * 12)
cuts = [srt[i] for i in range(1, len(srt)) if srt[i] - srt[i - 1] > .55]
def grp(f):
    m = np.log2(f) * 12
    return sum(m > c for c in cuts)
groups = {}
for r in rows:
    for v in r.values(): groups.setdefault(grp(v[3]), []).append(v[3])
gf = {g: float(np.median(x)) for g, x in groups.items()}
print('pitch groups (Hz, count): ' + ', '.join(f'{gf[g]:.1f} ({len(groups[g])})' for g in sorted(gf)))
cons = []
print('consensus (step: pitch Hz, len steps, presence of %d cycles, level dB):' % a.cycles)
for k in allsteps:
    vs = [r[k] for r in rows if k in r]
    if len(vs) < max(2, a.cycles * .4): continue
    from collections import Counter
    g = Counter(grp(v[3]) for v in vs).most_common(1)[0][0]
    sel = [v for v in vs if grp(v[3]) == g]
    cons.append(dict(step=k, f0=gf[g], len=float(np.median([v[1] for v in sel])), presence=len(vs) / a.cycles,
                     lvl=float(np.median([v[2] for v in sel])), fstart=float(np.median([v[4] for v in sel])), fend=float(np.median([v[5] for v in sel]))))
    c = cons[-1]
    print(f'  {k:3d}: {c["f0"]:6.1f} Hz  len {c["len"]:4.1f}  pres {c["presence"]:.2f}  lvl {c["lvl"]:5.1f}  f_start {c["fstart"]:.1f} f_end {c["fend"]:.1f}')
json.dump(dict(key=a.key, bpm=a.bpm, spb=a.spb, steps=L, t0=a.t0, notes=cons), open(f'{W}/analysis/{a.key}/consensus.json', 'w'), indent=1)
