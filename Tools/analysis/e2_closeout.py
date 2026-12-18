#!/usr/bin/env python3
"""E2 close-out checks (after the first listening round). Offline only.

  e2_closeout.py E1DIR E2DIR STEMS_ROOT

S1  why Nomadix err_band is exactly 0 (ceiling terms)
S2  option C: where the 0.6-2.6 kHz energy goes at the top of the Grit range (Nomadix Weight)
S3  option B: can it rest on a clean sine and keep a brightness progression?
S4  option A: control mapping g -> k, audible-range slope and spread across Weight
S5  fundamental level vs harmonic changes, reported separately (no sub-lock here: that is E6)
S6  reference phrase pick: outliers and onset alignment, re-rendered into E2DIR/wav_v2
"""
import json
import os
import sys

import numpy as np
import soundfile as sf

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import e2_grit_fit as F  # noqa: E402
import e2_render as R  # noqa: E402

N = F.N


def sp(k, d, b):
    """complex harmonics 1..N/2-1 for broadcastable k, d, b (1-D arrays of equal length)."""
    k, d, b = (np.atleast_1d(np.asarray(v, float))[:, None] for v in (k, d, b))
    phi = (np.arange(N) / N)[None, :]
    y = np.tanh(k * (np.sin(2 * np.pi * F.warp(phi, d)) + b))
    y = y - y.mean(1, keepdims=True)
    return np.fft.rfft(y, axis=1)[:, 1:N // 2] / (N / 2)


def band_db(C, f0, lo=600, hi=2600):
    a = np.abs(C)
    n = np.arange(1, a.shape[1] + 1)
    m = (n * f0 >= lo) & (n * f0 < hi)
    return 10 * np.log10((a[:, m] ** 2).sum(1) / a[:, 0] ** 2 + 1e-20)


def hd(C, h):
    return 20 * np.log10(np.abs(C[:, h - 1]) / np.abs(C[:, 0]) + 1e-14)


def kd(opt, g, P):
    return R.kd(opt, np.asarray(g, float), P)


def main():
    e1, e2, root = sys.argv[1:4]
    res = json.load(open(f'{e2}/e2_fit.json'))
    P = dict(k1=res['C']['k1'], dmin=res['C']['dmin'])
    G = {'Babylon C2': (f'{e1}/babylon.json', 36), 'Nomadix E1': (f'{e1}/nomadix.json', 28)}
    gl = np.linspace(0, 1, 11)

    # ---------------------------------------------------------------- S1
    print('S1  Nomadix E1, band targets (normal notes): value, floor-limited?, model per option, margin = value - model')
    grp = F.load_group(*[G['Nomadix E1'][0]], 28, False) if False else F.load_group(G['Nomadix E1'][0], 28, False)
    for o in 'ABC':
        p = res[o]['stems']['Nomadix E1']
        k, d = kd(o, [p['g']], P)
        C = sp(k, d, [p['b']])
        _, B = F.features(C, grp['f0'])
        print(f'  {o}: ' + '  '.join(f'{lo}-{hi}: model {B[0, i]:6.1f} (target {grp["tb"][i]:6.1f}{" CEIL" if grp["cb"][i] else ""}, margin {grp["tb"][i] - B[0, i]:5.1f})'
                                      for i, (lo, hi) in enumerate(F.BANDS)))
    print(f'  all four band terms are ceilings: {bool(grp["cb"].all())}. A ceiling term is zero whenever the model is below it, so the band error is')
    print('  exactly 0 for any model quieter than the stem; it is blind to differences below the ceiling. The Nomadix stem is 13-30 dB')
    print('  BELOW the `other` stem in every band, i.e. the bass stem there is separator output, not a measurable bass level.\n')

    # ---------------------------------------------------------------- S2
    print('S2  Option C and A at Nomadix Weight (b=%.2f), f0 40.7 Hz: energy by band, dB re the H1 power at that g; H1 abs dB re g=0' % res['C']['stems']['Nomadix E1']['b'])
    for o in 'AC':
        b = res[o]['stems']['Nomadix E1']['b']
        k, d = kd(o, gl, P)
        C = sp(k, d, np.full(len(gl), b))
        h1 = 20 * np.log10(np.abs(C[:, 0]) / np.abs(C[0, 0]))
        print(f'  {o} g      ' + ''.join(f'{x:8.1f}' for x in gl))
        print(f'  {o} H1abs  ' + ''.join(f'{x:8.1f}' for x in h1))
        for lo, hi in [(150, 600), (600, 2600), (2600, 6000), (6000, 20000)]:
            print(f'  {o} {lo}-{hi}'.ljust(14) + ''.join(f'{x:8.1f}' for x in band_db(C, 40.7, lo, hi)))
        if o == 'C':
            print('  C  k       ' + ''.join(f'{x:8.2f}' for x in k) + '\n  C  d       ' + ''.join(f'{x:8.2f}' for x in d))
    for o in 'AC':
        b = res[o]['stems']['Nomadix E1']['b']
        k, d = kd(o, gl, P)
        phi = np.arange(4096) / 4096
        wd = []
        for ki, di in zip(k, d):
            y = np.tanh(ki * (np.sin(2 * np.pi * F.warp(phi, di)) + b))
            y = y - y.mean()
            wd.append(100 * np.mean(y < -0.5 * np.abs(y).max()))
        print(f'  {o} width of the low (negative) part of the waveform, % of the cycle, below -50 % of peak: ' + ' '.join(f'{x:5.1f}' for x in wd))
    print()

    # ---------------------------------------------------------------- S3
    print('S3  Option B with a lower fixed drive kB. g=0 (no knee), Weight b=0.02 -> H2/H3 re H1 (Salvation target -53.9/-35.1); '
          'knee at g=1')
    P_dummy = P
    rows = []
    for kb in (0.1, 0.2, 0.3, 0.47, 0.7, 1.0):
        g = np.linspace(0, 1, 11)
        d = 0.5 - (0.5 - F.DMIN_B) * g
        C = sp(np.full(11, kb), d, np.full(11, 0.02))
        bnd = band_db(C, 65.4)
        h1 = 20 * np.log10(np.abs(C[:, 0]) / np.abs(C[0, 0]))
        # Weight effect at g=0.5: H2 change b 0 -> 0.9
        Cb = sp(np.full(2, kb), np.full(2, d[5]), np.array([0.0, 0.9]))
        wfx = hd(Cb, 2)[1] - hd(Cb, 2)[0]
        # stem fit with this kB (resting), g and b free, Babylon C2 + Nomadix E1
        tot, parts = 0.0, []
        gg, bb = np.meshgrid(F.GRID_G, F.GRID_B, indexing='ij')
        gg, bb = gg.ravel(), bb.ravel()
        for name, (jp, midi) in G.items():
            gr = F.load_group(jp, midi, False)
            dd = 0.5 - (0.5 - F.DMIN_B) * gg
            H, Bn = [], []
            for i in range(0, len(gg), 400):
                h, bn = F.features(sp(np.full_like(gg[i:i + 400], kb), dd[i:i + 400], bb[i:i + 400]), gr['f0'])
                H.append(h)
                Bn.append(bn)
            L, _, _ = F.group_loss(np.vstack(H), np.vstack(Bn), gr)
            parts.append(L.min())
            tot += L.min() ** 2
        rows.append((kb, hd(C[:1], 2)[0], hd(C[:1], 3)[0], bnd, h1[-1], wfx, np.sqrt(tot / 2), parts))
    print(f'  {"kB":>5}{"H2@g0":>8}{"H3@g0":>8}{"band g=0":>10}{"g=.3":>7}{"g=.6":>7}{"g=1":>7}{"H1@g1":>8}{"Weight->H2 (dB)":>17}{"stem fit":>10}')
    for kb, h2, h3, bnd, h1e, wfx, st, parts in rows:
        print(f'  {kb:5.2f}{h2:8.1f}{h3:8.1f}{bnd[0]:10.1f}{bnd[3]:7.1f}{bnd[6]:7.1f}{bnd[10]:7.1f}{h1e:8.1f}{wfx:17.1f}{st:10.2f}   (Babylon {parts[0]:.1f}, Nomadix {parts[1]:.1f})')
    print('  Weight->H2: change of H2 when b goes 0 -> 0.9 at g=0.5 (how much Weight still does). A at kB: identical spectrum at g=0 by construction.\n')

    # ---------------------------------------------------------------- S4
    print('S4  Option A control mapping. Metric per mapping: 0.6-2.6 kHz band (f0 65.4) over g, only where audible (> -70 dB re H1), slope in dB per 0.1 g.')
    bs = (0.02, 0.22, 0.5, 0.9)
    ref_b = 0.5

    def band_of_k(k, b):
        return band_db(sp(k, np.full(len(k), 0.5), np.full(len(k), b)), 65.4)

    ks = np.geomspace(0.1, 64, 400)
    ref_band = band_of_k(ks, ref_b)
    maps = {}
    gg = np.linspace(0, 1, 101)
    maps['M0 log k 0.3..32 (current)'] = 0.3 * (32 / 0.3) ** gg
    maps['M1 log k 0.3..12'] = 0.3 * (12 / 0.3) ** gg
    maps['M2 linear k 0.3..8'] = 0.3 + (8 - 0.3) * gg
    # M3: band dB (at Weight 0.5) linear in g, from -70 to -12
    tb = -70 + (-12 + 70) * gg
    ok = np.maximum.accumulate(ref_band)
    maps['M3 equal-dB band, -70..-12'] = np.interp(tb, ok, ks)
    # M5: clean range kept (log k 0.3 -> 1.8 over the first quarter), then band dB (Weight 0.5) linear -70 -> -12
    g5 = np.where(gg < 0.25, 0.3 * (1.8 / 0.3) ** (gg / 0.25), np.interp(-70 + 58 * (gg - 0.25) / 0.75, ok, ks))
    maps['M5 clean quarter + equal-dB band'] = g5
    print(f'  {"mapping":32}' + ''.join(f'  b={b:<4}maxslope  audible' for b in bs))
    for name, kk in maps.items():
        line = f'  {name:32}'
        for b in bs:
            band = band_of_k(kk, b)
            aud = band > -70
            sl = np.abs(np.diff(band)[aud[1:] & aud[:-1]]) * 10 if (aud[1:] & aud[:-1]).any() else np.array([np.nan])
            line += f'  {np.nanmax(sl):8.1f} dB/.1  {aud.mean() * 100:4.0f}%'
        print(line)
    print('  k at g = 0, .05, .1, .2, .5, 1 : ' + '; '.join(f'{n[:2]}: ' + ' '.join(f'{kk[i]:.2f}' for i in (0, 5, 10, 20, 50, 100)) for n, kk in maps.items()))
    kk = maps['M5 clean quarter + equal-dB band']
    print('  M5 band (dB re H1 power) at g = 0,.2,.4,.6,.8,1 for Weight ' + ', '.join(
        f'{b}: ' + ' '.join(f'{band_of_k(kk, b)[i]:.0f}' for i in (0, 20, 40, 60, 80, 100)) for b in bs))
    print('  M0 band at the same g: ' + ', '.join(
        f'{b}: ' + ' '.join(f'{band_of_k(maps["M0 log k 0.3..32 (current)"], b)[i]:.0f}' for i in (0, 20, 40, 60, 80, 100)) for b in bs) + '\n')
    np.save(f'{e2}/mapM5.npy', np.stack([gg, kk]))

    # ---------------------------------------------------------------- S5
    print('S5  Fundamental level and harmonic content separately, at each option\'s Babylon-C2 Weight. All dB re the g=0 fundamental (absolute, no normalisation)')
    for o in 'ABC':
        b = res[o]['stems']['Babylon C2']['b']
        k, d = kd(o, gl, P)
        C = sp(k, d, np.full(len(gl), b))
        a0 = np.abs(C[0, 0])
        ab = lambda h: 20 * np.log10(np.abs(C[:, h - 1]) / a0 + 1e-14)
        print(f'  {o} g        ' + ''.join(f'{x:8.1f}' for x in gl))
        print(f'  {o} H1       ' + ''.join(f'{x:8.1f}' for x in ab(1)) + f'   range {np.ptp(ab(1)):.1f} dB')
        print(f'  {o} H2,H3    ' + ' | '.join(' '.join(f'{ab(h)[i]:.0f}' for i in (0, 3, 6, 10)) for h in (2, 3)) + '   (g=0,.3,.6,1)')
        pw = (np.abs(C[:, 1:]) ** 2).sum(1)
        print(f'  {o} H2+ total' + ''.join(f'{x:8.1f}' for x in 10 * np.log10(pw / a0 ** 2 + 1e-20)))
    print()

    # ---------------------------------------------------------------- S6
    print('S6  reference phrase pick')
    out = f'{e2}/wav_v2'
    os.makedirs(out, exist_ok=True)
    stemdir = {'Babylon C2': f'{root}/stems/babylon', 'Nomadix E1': f'{root}/stems/nomadix'}
    A_dg = res['A']['accent']['dg']
    for name, (jp, midi) in G.items():
        d = json.load(open(jp))
        Ns = [n for n in d['notes'] if abs(69 + 12 * np.log2(n['f0'] / 440) - midi) < 0.5 and n['dur'] >= 0.3]
        med_h1 = np.median([n['h1_db'] for n in Ns])
        bad = [n for n in Ns if abs(n['h1_db'] - med_h1) > 4]
        print(f'  {name}: {len(Ns)} notes >= 0.3 s, median H1 {med_h1:.1f} dB, {len(bad)} outliers (> 4 dB off), e.g. starts '
              + ', '.join(f'{n["start"]:.1f}s({n["h1_db"] - med_h1:+.0f})' for n in bad[:5]))
        good = [n for n in Ns if abs(n['h1_db'] - med_h1) <= 3]
        mn = np.median([n['acc_band'] for n in good if not n['accent']])
        ma = np.median([n['acc_band'] for n in good if n['accent']])
        pick = sorted([n for n in good if not n['accent']], key=lambda n: abs(n['acc_band'] - mn))[:3] + \
            sorted([n for n in good if n['accent']], key=lambda n: abs(n['acc_band'] - ma))[:1]
        y, sr = sf.read(f'{stemdir[name]}/bass.wav')
        y = y.mean(1)
        ms = int(0.005 * sr)
        env = 20 * np.log10(np.sqrt(np.convolve(y ** 2, np.ones(ms) / ms, 'same')) + 1e-9)
        slot, L = int(0.55 * R.SR), int(0.55 * R.SR) * 4
        ref = np.zeros(L)
        for i, n in enumerate(pick):
            a0 = int((n['start'] - 0.09) * sr)
            seg = env[a0 - int(0.15 * sr):a0 + int(0.3 * sr)]
            pk = seg.max()
            onset = a0 - int(0.15 * sr) + int(np.argmax(seg > pk - 15))          # first time within 15 dB of the local peak
            onset = int(np.clip(onset, a0 - 0.05 * sr, a0 + 0.06 * sr))        # legato: never reach back into the previous note
            s = max(0, onset - int(0.01 * sr))
            x = y[s:s + int(0.45 * sr)] * R.env(int(0.45 * sr), 0.004, 0.05)
            ref[i * slot:i * slot + len(x)] += x
            print(f'    pick {i}: window start {n["start"]:.2f}s, H1 {n["h1_db"] - med_h1:+.1f} dB vs median, onset moved {(onset - a0) / sr * 1000:+.0f} ms, accent={n["accent"]}')
        tgt = R.rms(ref)
        slice_rms = [20 * np.log10(R.rms(ref[i * slot:(i + 1) * slot]) + 1e-9) for i in range(4)]
        print(f'    reference slot levels (dBFS rms): ' + ' '.join(f'{v:.1f}' for v in slice_rms))
        f0 = float(np.median([n['f0'] for n in Ns]))
        tag = name.replace(' ', '_')
        R.write(f'{out}/{tag}_phrase_ref.wav', ref)
        for o in 'ABC':
            p = res[o]['stems'][name]
            dg = res[o]['accent']['dg']
            sig = np.zeros(L)
            for i in range(4):
                nl = int(0.45 * R.SR)
                g = np.full(nl, p['g'] + (dg if i == 3 else 0))
                sig[i * slot:i * slot + nl] += R.synth(o, f0, g, p['b'], P, 0.45) * R.env(nl)
            R.write(f'{out}/{tag}_phrase_{o}.wav', R.match(sig, tgt))
    print('  wrote', out)


if __name__ == '__main__':
    main()
