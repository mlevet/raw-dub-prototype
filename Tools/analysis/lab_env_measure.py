"""Envelope measures on note onsets, identical for the reference stem and any render: rise 10->90 % of the note's plateau amplitude (linear amplitude of the
low-passed analytic envelope, 3 ms smoothing, bounded by the period of the fundamental), plateau-to-end slope (dB/s over 30-80 % of the note) and fall time 90->10 %."""
import numpy as np
from scipy.signal import hilbert
from lab_lib import SR
from ref5_lib import lp


def amp_env(y, ms=3):
    e = np.abs(hilbert(lp(y, SR, 200)))
    k = max(1, int(ms * 1e-3 * SR)); return np.convolve(e, np.ones(k) / k, 'same')


def note_measures(y, notes, min_gap_ms=40):
    """notes: dicts with t (s from the start of y, can be < 0), len_steps*step.. as 'gate' + 'dur' (s). Only notes with a quiet pre-onset (< 15 % of plateau) are used for the rise."""
    e = amp_env(y); out = []
    for n in notes:
        a = int(n['t'] * SR); d = int(n['dur'] * SR)
        if a < int(.05 * SR) or a + d > len(e) or d < int(.12 * SR): continue
        seg = e[a - int(.05 * SR):a + d]
        pl0, pl1 = int(.05 * SR) + int(.3 * d), int(.05 * SR) + int(.8 * d)
        plat = np.median(seg[pl0:pl1])
        if plat <= 0: continue
        pre = seg[:int(.04 * SR)]
        if np.median(pre) > .15 * plat: continue
        r = seg / plat
        i10 = np.argmax(r > .1); i90 = np.argmax(r > .9)
        rise = (i90 - i10) / SR * 1000 if i90 > i10 else np.nan
        db = 20 * np.log10(seg[pl0:pl1] + 1e-9); slope = np.polyfit(np.arange(len(db)) / SR, db, 1)[0]
        end = int(.05 * SR) + d
        tail = r[end - int(.06 * SR):end + int(.25 * SR)] if end + int(.25 * SR) <= len(r) else None
        fall = np.nan
        if tail is not None and tail[:int(.01 * SR)].mean() > .5:
            j90 = np.argmax(tail < .9); j10 = np.argmax(tail < .1)
            if j10 > j90: fall = (j10 - j90) / SR * 1000
        out.append((rise, slope, fall))
    return np.array(out) if out else np.zeros((0, 3))
