"""Five original minimal phrases shared by all architectures; each architecture is fitted to the phrase's sound brief (harmonic-ladder family measured in the references,
band balance, gate shape), one parameter set per phrase.   arch_phrases.py PHRASE_ID   -> measurements/fits/phrase<id>.json"""
import os, sys, json, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from arch_fit import *
from arch_run import fit_E, OUTD
BPM = 72.0; STEP = 60 / BPM / 4
N = dict(B0=30.87, C1=32.70, E1=41.20, F1=43.65, G1=49.0, A1=55.0, C2=65.41, E2=82.41, G2=98.0)
# (name, notes (name, step, steps, legato), glide ms, envelope brief {dec_db_s, rel_ms} (None = production gate), family key)
PHR = {
 1: dict(name='deep_foundation', notes=[('B0', 0, 12, 0), ('E1', 16, 12, 0)], glide=0, env=dict(dec_db_s=0, rel_ms=160), fam='near_sine', steps=32),
 2: dict(name='mechanical_digital_roots', notes=[('F1', 0, 1, 0), ('F1', 3, 1, 0), ('G1', 6, 1, 0), ('F1', 8, 1, 0), ('A1', 11, 1, 0), ('G1', 14, 1, 0), ('F1', 16, 1, 0), ('F1', 19, 1, 0), ('A1', 22, 1, 0), ('G1', 24, 2, 0)], glide=0, env=dict(dec_db_s=0, rel_ms=60), fam='h3_ladder', steps=32),
 3: dict(name='elastic_legato', notes=[('E1', 0, 4, 0), ('G1', 4, 4, 1), ('A1', 8, 4, 1), ('C2', 12, 5, 1), ('G1', 17, 4, 1), ('E1', 21, 8, 1)], glide=70, env=dict(dec_db_s=0, rel_ms=160), fam='even_rich', steps=32),
 4: dict(name='octave_dialogue', notes=[('E1', 0, 3, 0), ('E2', 4, 2, 0), ('E1', 8, 3, 0), ('G2', 12, 2, 0), ('G1', 16, 3, 0), ('E2', 20, 2, 0), ('E1', 24, 6, 0)], glide=0, env=dict(dec_db_s=6, rel_ms=100), fam='register_ladder', steps=32),
 5: dict(name='primitive_heavyweight', notes=[('C1', 0, 8, 0), ('C1', 10, 2, 0), ('F1', 16, 6, 0), ('C1', 24, 3, 0)], glide=0, env=dict(dec_db_s=10, rel_ms=200), fam='thump', steps=32),
}
FAM = {   # ladder H2..H8 dB re H1 (measured medians in the references, Higher Heights / Kitachi / Truth / High Rise; H5+ floors set to the measured/clamped values)
 'near_sine': [-24, -34, -48, -55, -58, -60, -60], 'h3_ladder': [-22, -15.4, -28, -33, -42, -48, -52], 'even_rich': [-3.9, -20.7, -25.1, -30.3, -38, -44, -48], 'thump': [-18, -30, -40, -48, -54, -58, -60]}
REG = {'f': [37.3, 56.1, 59.4, 74.6], 'H2': [-12.9, -25.5, -30.5, -28.2], 'H3': [-2.4, -15.6, -17.2, -21.1], 'H4': [-17.4, -28.0, -30.5, -36.5]}


def target_ladder(fam, f0):
    if fam != 'register_ladder': return np.array(FAM[fam], float)
    x = np.log(f0); xs = np.log(REG['f']); return np.array([np.interp(x, xs, REG[k]) for k in ('H2', 'H3', 'H4')] + [-45, -50, -55, -58], float)


class PhraseTarget:
    def __init__(self, pid):
        ph = PHR[pid]; self.key = f'phrase{pid}'; self.fam = ph['fam']; self.glide = ph['glide']; self.brief = ph['env']
        self.notes = []; self.nw = []
        for i, (nm, s, d, lg) in enumerate(ph['notes']):
            t = s * STEP; hold = d * STEP - .055
            nxt = ph['notes'][i + 1] if i + 1 < len(ph['notes']) else None
            if nxt and nxt[3] and abs((nxt[1]) * STEP - (s + d) * STEP) < .02: hold = d * STEP + .02
            self.notes.append(dict(t=PRE + t, gate=max(.03, hold), freq=N[nm], legato=bool(lg), level=.85))
            if d * STEP >= .15: self.nw.append(dict(t=t, dur=d * STEP, f0=N[nm]))
        self.dur = ph['steps'] * STEP + .6; self.tl = [target_ladder(self.fam, n['f0']) for n in self.nw]

    def score(self, y, detail=False):
        n = int(self.dur * SR); y = y[:n]
        if np.abs(y).max() < 1e-6: return (99.0, {}) if detail else 99.0
        yf = note_feats(y, self.nw); lad = []
        for tl, b in zip(self.tl, yf):
            if b is None: continue
            d = (b['h'][1:] - tl); d = np.where(d > 0, 1.4 * d, d); w = np.where(tl > -45, 1.0, .35); lad.append(np.sum(w * d ** 2) / np.sum(w))
        P = {'ladder': float(np.sqrt(np.mean(lad))) if lad else 20.0}
        up = band(y, 250, 1000) - band(y, 25, 100); P['up_rel_dB'] = float(up); P['up_rel'] = float(max(0.0, up - (-32.0)))
        # fundamental stability between notes (a brief asks for equal weight of the sub on every note)
        h1 = [b['h1'] for b in yf if b is not None]; P['fund'] = float(np.std(h1)) if len(h1) > 1 else 0.0
        P['peak_dbfs'] = float(20 * np.log10(np.abs(y).max() + 1e-12))
        tot = float(np.sqrt((1.5 * P['ladder'] ** 2 + 1.5 * P['up_rel'] ** 2 + .5 * P['fund'] ** 2) / 3.5))
        return (tot, P) if detail else tot


def phrase_params(pid, arch):
    ph = PHR[pid]; env = ph['env']
    extra = {} if arch == 'A' else dict(env)
    if ph['glide']: extra['glide'] = ph['glide']; extra['Glide'] = ph['glide']
    return extra


def main(pid):
    T = PhraseTarget(pid); res = {}; t0 = time.time(); k = dict(n_rand=50, nm_iters=70)
    for arch in 'ABCDEFG':
        extra = phrase_params(pid, arch)
        if arch == 'E':
            best = []
            for r in E_RATIOS:
                p, tot, P = fit('E', T, 1, extra, n_rand=20, nm_iters=20, ratio=r, tag=f'p{pid}r{r:.2f}', n_starts=1); best.append((tot, r))
            best.sort(); out = None
            for tot, r in best[:2]:
                p, tot2, P = fit('E', T, 1, extra, n_rand=25, nm_iters=60, ratio=r, tag=f'p{pid}r{r:.2f}b', n_starts=2)
                if out is None or tot2 < out[1]: out = (p, tot2, P)
            p, tot, P = out
        else:
            sp = None
            if arch == 'B': sp = dict(pdW=0.0, pdG=0.0, lp_post_hz=3000.0)
            p, tot, P = fit(arch, T, 1, extra, start=sp, tag=f'p{pid}', **k)
        res[arch] = dict(params={a: float(b) for a, b in p.items()}, score=tot, parts=P)
        print(f'phrase{pid} {arch}: {tot:.2f} ladder {P["ladder"]:.1f} up_rel {P["up_rel_dB"]:+.1f} fund {P["fund"]:.1f} peak {P["peak_dbfs"]:.1f} ({time.time()-t0:.0f}s)', flush=True)
        json.dump(res, open(f'{OUTD}/phrase{pid}.json', 'w'), indent=1)


if __name__ == '__main__': main(int(sys.argv[1]))
