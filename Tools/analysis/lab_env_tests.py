"""Synthetic envelope tests on the lab (production voice, experimental envelopes). Prints measured tables."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from lab_lib import *
from ref5_lib import lp, bp, envdb
from scipy.signal import hilbert
F1, C2 = 43.65, 65.41
BASE = dict(Weight=.4, Grit=.4)


def N(t, gate, f=F1, **kw): d = dict(t=t, gate=gate, freq=f, level=.85); d.update(kw); return d


def ampenv(y, ms=2.5):
    e = np.abs(hilbert(lp(y, SR, 220))); k = int(ms * 1e-3 * SR); return np.convolve(e, np.ones(k) / k, 'same')


def render(notes, secs, G, name): return run_lab(notes, secs, dict(BASE, **G), name)[0]


def rise(y, t0, plateau_win):
    e = ampenv(y); a = int(t0 * SR); pl = np.median(e[int(plateau_win[0] * SR):int(plateau_win[1] * SR)])
    seg = e[a:a + int(1.0 * SR)] / pl
    i10 = np.argmax(seg > .1); i90 = np.argmax(seg > .9); return (i90 - i10) / SR * 1000, float(e.max() / pl)


print('== T1 attack: requested attack (ms, raised cosine / linear / exponential) vs measured 10-90 % rise of the low-passed envelope; note F1, gate 700 ms')
print('   requested   cos    lin    exp')
for a in (1, 3, 10, 30, 100, 300):
    row = []
    for sh in (0, 1, 2):
        y = render([N(.1, .7)], 1.2, dict(env=1, atk_ms=a, atk_shape=sh, rel_ms=100), 'e_atk'); row.append(rise(y, .1, (.5, .75))[0])
    print('   %6d ms %5.0f  %5.0f  %5.0f' % (a, *row))
y = render([N(.1, .7)], 1.2, dict(env=0), 'e_atk0'); print('   production (3 ms cosine): measured rise %.0f ms (the rest is the Sub Lock build-up and the 25 Hz high-pass)' % rise(y, .1, (.5, .75))[0])
y = render([N(.1, .7)], 1.2, dict(env=1, atk_ms=1, atk_shape=1, rel_ms=100, lockMix=0), 'e_atk_nolock'); print('   1 ms linear attack with the lock off: rise %.0f ms' % rise(y, .1, (.5, .75))[0])

print('== T2 natural decay in the held part: requested vs measured slope (dB/s, fit over 0.3-1.6 s of a 2 s gate)')
print('   requested  exp-dB   linear-amp')
for d in (0, 6, 12, 24, 48):
    row = []
    for sh in (0, 1):
        y = render([N(.1, 2.0)], 2.6, dict(env=1, atk_ms=3, dec_db_s=d, dec_shape=sh, dec_floor_db=-60, rel_ms=100), 'e_dec'); e = 20 * np.log10(ampenv(y) + 1e-9)
        a, b = int(.4 * SR), int(1.7 * SR); row.append(np.polyfit(np.arange(b - a) / SR, e[a:b], 1)[0])
    print('   %6d dB/s %7.1f   %7.1f' % (d, *row))

print('== T3 short muted notes: gate 25/50/80/150 ms: peak re a 600 ms note, and time from the gate end to -40 dB (ms); release 100 ms (production) vs 25 ms')
y_long = render([N(.1, .6)], 1.0, dict(env=0), 'e_long'); pk_long = np.abs(y_long).max()
for g in (.025, .05, .08, .15):
    row = []
    for cfg in (dict(env=0), dict(env=1, atk_ms=3, rel_ms=25), dict(env=1, atk_ms=3, rel_ms=25, lockMix=0)):
        y = render([N(.1, g)], 1.0, cfg, 'e_short'); e = 20 * np.log10(ampenv(y) + 1e-9); pk = np.abs(y).max()
        end = int((.1 + g) * SR); t40 = np.argmax(e[end:] < e.max() - 40) / SR * 1000
        row.append((20 * np.log10(pk / pk_long), t40))
    print('   gate %3.0f ms: production %5.1f dB / %4.0f ms | release 25 ms %5.1f dB / %4.0f ms | release 25 ms, lock off %5.1f dB / %4.0f ms' % (g * 1000, *row[0], *row[1], *row[2]))

print('== T4 long notes: 3 s at 12 dB/s (measured end level re plateau) and indefinite sustain 8 s (level drift between 1 s and 7.5 s)')
y = render([N(.1, 3.0)], 3.6, dict(env=1, atk_ms=10, dec_db_s=12, rel_ms=200), 'e_long2'); e = 20 * np.log10(ampenv(y) + 1e-9); print('   decaying: level at 0.5 s %.1f dB, at 3.0 s %.1f dB (expected %.1f)' % (e[int(.6 * SR)] - e.max(), e[int(3.0 * SR)] - e.max(), -12 * 2.4))
y = render([N(.1, 8.0)], 8.6, dict(env=1, atk_ms=10, dec_db_s=0, rel_ms=200), 'e_sus'); e = 20 * np.log10(ampenv(y) + 1e-9); print('   sustain: drift %.2f dB' % (e[int(7.5 * SR)] - e[int(1 * SR)]))

print('== T5 release independent of note duration: measured 90->10 % fall time (ms), release setting 40 ms')
for g in (.1, .3, .8):
    row = []
    for cfg in (dict(env=0), dict(env=1, atk_ms=3, rel_ms=40)):
        y = render([N(.1, g)], 1.6, cfg, 'e_rel'); e = ampenv(y); pl = np.median(e[int((.1 + g * .5) * SR):int((.1 + g * .9) * SR)]); end = int((.1 + g) * SR)
        tail = e[end - int(.02 * SR):end + int(.4 * SR)] / pl; j90 = np.argmax(tail < .9); j10 = np.argmax(tail < .1); row.append((j10 - j90) / SR * 1000)
    print('   gate %3.0f ms: production %4.0f ms, release 40 ms %4.0f ms' % (g * 1000, *row))

print('== T6 retrigger of the same pitch 150 ms apart (gate 300 ms): envelope dip and waveform discontinuity (max |dy| within +-3 ms of the new onset / steady max |dy|)')
def click(y, t):
    d = np.abs(np.diff(y)); a = int(t * SR); loc = d[a - int(.003 * SR):a + int(.003 * SR)].max(); st = d[a - int(.08 * SR):a - int(.03 * SR)].max(); return loc / st
for name, cfg in (('production: 8 ms choke, voice reset', dict(env=0)), ('B: choke as production, new envelope', dict(env=1, atk_ms=3, rel_ms=100)),
                  ('retrig=1: re-attack from the current level, oscillator and lock keep running', dict(env=1, atk_ms=3, rel_ms=100, retrig=1)),
                  ('retrig=1 with 20 ms attack', dict(env=1, atk_ms=20, rel_ms=100, retrig=1))):
    y, env = run_lab([N(.1, .3), N(.25, .3)], 1.0, dict(BASE, **cfg), 'e_re'); a, b = int(.2 * SR), int(.32 * SR)
    print('   %-78s dip %5.1f dB  click ratio %.2f' % (name, 20 * np.log10(max(1e-6, env[a:b].min()) / env[int(.2 * SR)]), click(y, .25)))

print('== T7 legato F1 -> C2 (gate 400 ms, second note at 300 ms): amplitude step at the pitch change and the held-note decay, Glide 0 / 80 ms')
for name, cfg in (('production legato (hold restarts)', dict(env=0, legato=1)), ('B legato, decay 20 dB/s restarts', dict(env=1, atk_ms=3, dec_db_s=20, rel_ms=100)),
                  ('C legato, decay continues', dict(env=2, atk_ms=3, dec_db_s=20, rel_ms=100, relift=0.0)), ('C with relift 0.5', dict(env=2, atk_ms=3, dec_db_s=20, rel_ms=100, relift=.5))):
    for gl in (0, 80):
        notes = [N(.1, .6), N(.4, .6, f=C2, legato=True)]
        y, env = run_lab(notes, 1.4, dict(BASE, Glide=gl, **{k: v for k, v in cfg.items() if k != 'legato'}), 'e_leg')
        e = env; print('   %-36s Glide %2d: envelope just before/after the change %.3f -> %.3f (%+.1f dB); click ratio %.2f' % (name, gl, e[int(.395 * SR)], e[int(.42 * SR)], 20 * np.log10(e[int(.42 * SR)] / e[int(.395 * SR)]), click(y, .4)))

print('== T8 interaction: Settle +60 cents/90 ms with a 25 ms attack and 12 dB/s decay: measured f0 at 20/60/120/300 ms (pitch tracker on lp 120 Hz), and H1 level vs envelope under the lock')
y, env = run_lab([N(.1, .8)], 1.2, dict(BASE, env=1, atk_ms=25, dec_db_s=12, rel_ms=100, Settle=60, Speed=90), 'e_set')
from ref5_lib import inst_freq
f, amp, _ = inst_freq(y, SR, 30, 70, 10); print('   f0 (Hz): ' + ' '.join('%.2f' % np.median(f[int((.1 + t) * SR) - 400:int((.1 + t) * SR) + 400]) for t in (.02, .06, .12, .3)), ' (target 43.65, start +60 cents = 45.19)')
a1 = amp; print('   H1 band level re envelope at 0.2 s and 0.7 s: %.1f / %.1f dB (constant offset = the lock holds the fundamental, the envelope is applied after it)' % (20 * np.log10(a1[int(.3 * SR)] / env[int(.3 * SR)]), 20 * np.log10(a1[int(.8 * SR)] / env[int(.8 * SR)])))
