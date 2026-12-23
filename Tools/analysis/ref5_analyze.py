#!/usr/bin/env python3
"""Per-track bass study for the five-reference set.
  ref5_analyze.py KEY [--t0 S --t1 S]  -> note table + statistics (stdout, JSON in analysis/KEY/)
Notes come from the bass stem (checked against the original), pitch and
harmonic phase from the narrow band around the fundamental."""
import sys, json, argparse
sys.path.insert(0, os.path.dirname(__file__)) if False else None
import os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ref5_lib import *


def analyse(k, t0=0, t1=None, fc=130):
    b, sr = load(k, 'bass'); o, _ = load(k, 'orig'); d, _ = load(k, 'drums')
    t1 = t1 or len(b) / sr
    a0, a1 = int(t0 * sr), int(t1 * sr)
    bb, oo = b[a0:a1], o[a0:a1]
    lo, e, ref, segs = segment_notes(bb, sr, fc=fc)
    notes = []
    for a, c in segs:
        n = c - a
        m0, m1 = a + int(.3 * n), a + int(.85 * n)
        if m1 - m0 < int(.05 * sr):
            m0, m1 = a, c
        f = peak_freq(lo[m0:m1], sr)
        f1, amp1, z1 = inst_freq(bb[max(0, a - 2000):c + 2000], sr, f * .7, f * 1.3)
        off = min(2000, a)
        fi = f1[off:off + n]
        q = lambda x: float(np.median(fi[int(x * n):max(int(x * n) + 1, int((x + .1) * n))])) if n > 20 else np.nan
        pk = a + int(np.argmax(e[a:c]))
        pkl = e[pk]
        # attack: -20 dB -> -3 dB re the note peak on the smoothed envelope, within the first part
        seg = e[max(0, a - int(.05 * sr)):pk + 1]
        i20 = np.where(seg < pkl - 20)[0]; i3 = np.where(seg < pkl - 3)[0]
        att = (i3[-1] - i20[-1]) / sr * 1000 if len(i20) and len(i3) and i3[-1] >= i20[-1] else np.nan
        # release: -3 -> -20 after the end of the note region
        post = e[c:c + int(.4 * sr)]
        last = e[max(a, c - 1)]
        rel_i = np.where(post < pkl - 20)[0]
        rel = rel_i[0] / sr * 1000 if len(rel_i) else np.nan
        h = harmonics(bb[m0:m1], sr, f, 8)
        ho = harmonics(oo[m0:m1], sr, f, 8)
        # H2 phase relative to H1 (waveform shape), mid note
        f2, amp2, z2 = inst_freq(bb[m0:m1], sr, f * 1.7, f * 2.3, 5)
        f1m, amp1m, z1m = inst_freq(bb[m0:m1], sr, f * .7, f * 1.3, 5)
        ph2 = float(np.degrees(np.angle(np.mean(z2 * np.conj(z1m) ** 2 * (np.abs(z1m) ** 0)))))
        notes.append(dict(t=t0 + a / sr, dur=n / sr, f0=float(f), note=note_name(f)[0], cents=float(note_name(f)[1]),
                          f_start=q(.05), f_mid=q(.5), f_end=q(.85), lvl=float(np.median(e[m0:m1]) - ref),
                          peak_ms=(pk - a) / sr * 1000, att_ms=att, rel_ms=rel,
                          H=[round(float(x), 1) for x in h], Ho=[round(float(x), 1) for x in ho], ph2=ph2))
    # drums
    dr = drum_onsets(d[a0:a1], sr)
    dt = np.array([x[0] + t0 for x in dr])
    tempo = tempo_from_onsets([x[0] for x in dr if x[3] > .25] or [x[0] for x in dr])
    return notes, dr, tempo, ref


if __name__ == '__main__':
    ap = argparse.ArgumentParser(); ap.add_argument('key'); ap.add_argument('--t0', type=float, default=0)
    ap.add_argument('--t1', type=float, default=None); ap.add_argument('--fc', type=float, default=130)
    a = ap.parse_args()
    notes, dr, tempo, ref = analyse(a.key, a.t0, a.t1, a.fc)
    os.makedirs(f'{W}/analysis/{a.key}', exist_ok=True)
    json.dump(dict(notes=notes, drums=dr, tempo=tempo), open(f'{W}/analysis/{a.key}/notes_{int(a.t0)}_{int(a.t1 or 0)}.json', 'w'))
    print('tempo (drum-onset comb): %.1f BPM, score %.2f; %d notes, %d drum onsets' % (tempo[0], tempo[1], len(notes), len(dr)))
    print('   t     dur  f0     note   f_start f_mid f_end  lvl  att  rel  H2 H3 H4 H5 (stem) | ph2')
    for n in notes:
        print('%7.2f %4.0f %5.1f %-4s%+4.0f %5.1f %5.1f %5.1f %5.1f %4.0f %4.0f  %s | %4.0f' % (
            n['t'], n['dur'] * 1000, n['f0'], n['note'], n['cents'], n['f_start'], n['f_mid'], n['f_end'], n['lvl'],
            n['att_ms'], n['rel_ms'], ' '.join('%4.0f' % x for x in n['H'][1:5]), n['ph2']))
