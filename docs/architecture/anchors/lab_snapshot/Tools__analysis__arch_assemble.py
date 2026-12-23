"""Build the comparison material from the stored fits: individual renders (raw float32 + level-matched 24-bit), identified comparison WAVs, with-drums comparisons,
blind versions (seeded), answer key, Desktop package.   arch_assemble.py"""
import os, sys, json, shutil, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from arch_fit import *
from arch_phrases import PHR, PhraseTarget, phrase_params
import soundfile as sf
BASE = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison'); FITS = f'{BASE}/measurements/fits'
KEYS = ['truth', 'warming', 'heights', 'kitachi', 'highrise']; ARCHS = list('ABCDEFG'); SEED = 20261219
NAMES = {'truth': 'Truth Dub', 'warming': 'Dub Warming', 'heights': 'Higher Heights', 'kitachi': 'Kitachi In Dub', 'highrise': 'High Rise Vibrations'}
SIL = np.zeros(SR)


def wr(path, y, sub='PCM_24'):
    os.makedirs(os.path.dirname(path), exist_ok=True); sf.write(path, y.astype(np.float32), SR, subtype=sub)


def fade(y, ms=8):
    n = int(ms * 1e-3 * SR); y = y.copy(); r = np.linspace(0, 1, n); r = r[:, None] if y.ndim == 2 else r; y[:n] *= r; y[-n:] *= r[::-1]; return y


def ts(s): return '%d:%05.2f' % (s // 60, s % 60)


def build_set(sections, drums=None):
    """sections: list of mono arrays (equal length). Common trim to keep the largest peak (incl. drums) <= -1 dBFS; returns (audio, starts, trim)."""
    mix = [s if drums is None else drums + s[:, None] for s in sections]
    pk = max(np.abs(m).max() for m in mix); trim = min(1.0, .891 / pk)
    parts = []; starts = []; pos = 0.0
    for m in mix:
        m = fade(m * trim); starts.append(pos); parts.append(m); pos += len(m) / SR + 1
        parts.append(np.zeros((SR, 2)) if m.ndim == 2 else SIL)
    return np.concatenate(parts[:-1]), starts, trim


def main():
    rng_master = np.random.default_rng(SEED); key_all = {}; log = {}; idx_lines = []
    for ki, key in enumerate(KEYS):
        fits = json.load(open(f'{FITS}/{key}.json')); T = Target(key); n = len(T.ref)
        drums = T.ex['drums'][:n]; drums = drums[:, :2] if drums.ndim == 2 else np.stack([drums, drums], 1)
        for proto in (1, 2):
            raws = {}; matched = {}; gains = {}
            for a in ARCHS:
                P = fits[f'P{proto}_{a}']['params']; q = build_params(a, P)
                y = render(a, T, q, f'asm_{key}_{a}', os_=16)[:n]
                if len(y) < n: y = np.pad(y, (0, n - len(y)))
                raws[a] = y; g = T.rms / active_rms(y); matched[a] = y * g; gains[a] = float(20 * np.log10(g))
                wr(f'{BASE}/individual_renders/{key}/protocol{proto}/{a}_raw.wav', y, 'FLOAT'); wr(f'{BASE}/individual_renders/{key}/protocol{proto}/{a}_matched.wav', fade(matched[a]))
            secs = [T.ref] + [matched[a] for a in ARCHS]
            au, st, trim = build_set(secs); wr(f'{BASE}/identified/{key}_protocol{proto}_comparison.wav', au)
            au2, st2, trim2 = build_set(secs, drums); wr(f'{BASE}/with_drums/{key}_protocol{proto}_with_drums.wav', au2)
            # blind: reference first, then the seven in a seeded random order
            rng = np.random.default_rng(SEED + 100 * ki + proto); order = list(rng.permutation(7))
            bs = [T.ref] + [matched[ARCHS[i]] for i in order]
            bau, bst, _ = build_set(bs); wr(f'{BASE}/blind/{key}_protocol{proto}_blind.wav', bau)
            bau2, _, _ = build_set(bs, drums); wr(f'{BASE}/blind/{key}_protocol{proto}_blind_with_drums.wav', bau2)
            key_all[f'{key}_protocol{proto}'] = dict(seed=SEED + 100 * ki + proto, order=[ARCHS[i] for i in order], start_times=[ts(s) for s in bst])
            pk = {a: float(20 * np.log10(np.abs(matched[a]).max())) for a in ARCHS}
            log[f'{key}_P{proto}'] = dict(gain_db=gains, matched_peak_dbfs=pk, trim=float(trim), trim_with_drums=float(trim2), ref_rms=float(T.rms), starts=[ts(s) for s in st])
            print(key, proto, 'done', flush=True)
    # ---- phrases
    for pid in PHR:
        fits = json.load(open(f'{FITS}/phrase{pid}.json')); T = PhraseTarget(pid); n = int(T.dur * SR); raws = {}
        for a in ARCHS:
            P = {**fits[a]['params']}; q = build_params(a, P)
            y = render(a, T, q, f'asmp_{pid}_{a}', os_=16)[:n]; raws[a] = y; wr(f'{BASE}/original_phrases/{PHR[pid]["name"]}/{a}_raw.wav', y, 'FLOAT')
        rms = {a: active_rms(raws[a]) for a in ARCHS}; tgt = float(np.exp(np.mean(np.log(list(rms.values())))))      # geometric mean of the seven active RMS values
        mt = {a: raws[a] * tgt / rms[a] for a in ARCHS}
        for a in ARCHS: wr(f'{BASE}/original_phrases/{PHR[pid]["name"]}/{a}_matched.wav', fade(mt[a]))
        au, st, trim = build_set([mt[a] for a in ARCHS]); wr(f'{BASE}/identified/phrase{pid}_{PHR[pid]["name"]}_comparison.wav', au)
        rng = np.random.default_rng(SEED + 1000 + pid); order = list(rng.permutation(7))
        bau, bst, _ = build_set([mt[ARCHS[i]] for i in order]); wr(f'{BASE}/blind/phrase{pid}_blind.wav', bau)
        key_all[f'phrase{pid}'] = dict(seed=SEED + 1000 + pid, order=[ARCHS[i] for i in order], start_times=[ts(s) for s in bst])
        log[f'phrase{pid}'] = dict(gain_db={a: float(20 * np.log10(tgt / rms[a])) for a in ARCHS}, matched_peak_dbfs={a: float(20 * np.log10(np.abs(mt[a]).max() * trim)) for a in ARCHS}, trim=float(trim), target_rms=tgt, starts=[ts(s) for s in st])
        print('phrase', pid, 'done', flush=True)
    json.dump(dict(seed_base=SEED, note='position k of a blind file = candidate k; reference (where present) is always first', files=key_all), open(f'{BASE}/answer_key/blind_key.json', 'w'), indent=1)
    json.dump(log, open(f'{BASE}/measurements/level_matching.json', 'w'), indent=1)


if __name__ == '__main__': main()
