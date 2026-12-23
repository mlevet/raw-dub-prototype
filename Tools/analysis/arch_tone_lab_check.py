"""Bass V3 Tone, lab checks with Tools/RawDubBassLab.cpp (binary build/lab/RawDubBassLab_tone): Open bit-exact, static equivalence with the biquad lp_post_hz, the L130 anchor through Tone, moving Tone (step, sweep, crossfade to Open), extremes. Local only."""
import os, sys, json, math, numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); sys.argv = sys.argv[:1]
import lab_lib
from arch_fit import *
from arch_phrases import PhraseTarget
from scipy.signal import butter, sosfilt
OLD = lab_lib.LAB; NEW = os.path.expanduser('~/PycharmProjects/RawDubPrototype/build/lab/RawDubBassLab_tone')
BASE = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison'); db = lambda x: 20 * np.log10(np.abs(x) + 1e-12)
T = PhraseTarget(3); n = int(T.dur * SR)
def rn(arch, p, lab, name):
    lab_lib.LAB = lab
    try: return render(arch, T, build_params(arch, p), name, os_=16)[:n]
    finally: lab_lib.LAB = OLD
def tone_u(f): return 0.98 * math.log(f / 80.0) / math.log(160.0)
W = dict(Weight=.216, Grit=.4, Metal=.8454, Fold=.466, Instability=1.0, MetalRatio=2.76, dec_db_s=0, rel_ms=160, glide=70, Glide=70)
pB = {**json.load(open(f'{BASE}/measurements/fits/phrase3.json'))['B']['params'], 'pdW': 0.0, 'pdG': 0.0}
base = rn('B', pB, OLD, 'tc_base_old'); rel = lambda a, b: float(db(np.sqrt(np.mean((a - b) ** 2)) / np.sqrt(np.mean(b ** 2))))
# 1 Open bit-exact (both binaries, tone = 1.0 and 0.98..1)
for u in (1.0, 0.98, 0.99):
    y = rn('B', {**pB, 'lp_post_hz': 0.0, 'tone': u}, NEW, 'tc_open'); print('1. Open (tone=%.2f) vs no Tone, old binary: max |diff| = %g (%s)' % (u, np.abs(y - rn('B', {**pB, 'lp_post_hz': 0.0}, OLD, 'tc_o2')).max(), 'BIT-EXACT' if np.array_equal(y, rn('B', {**pB, 'lp_post_hz': 0.0}, OLD, 'tc_o2')) else 'differs'))
# 2 static equivalence TPT vs biquad
for f in (90, 130, 190.9, 800, 3200, 12800):
    a = rn('B', {**pB, 'lp_post_hz': float(f)}, OLD, 'tc_bq'); b = rn('B', {**pB, 'lp_post_hz': 0.0, 'tone': tone_u(f)}, NEW, 'tc_tpt'); print('2. static %7.1f Hz: TPT Tone vs biquad lp_post_hz: %.1f dB re signal RMS, max |diff| %.1f dB re peak' % (f, rel(b, a), db(np.abs(a - b).max() / np.abs(a).max())))
# 3 anchor L130 through Tone
raw = json.load(open(os.path.expanduser('~/Music/RawDub Analysis/bass_v2/anchors/anchors.json')))
import soundfile as sf
frozen = sf.read(os.path.expanduser('~/Music/RawDub Analysis/bass_v2/anchors/audio/L130_superbe_raw.wav'))[0]; y = rn('B', {**pB, 'lp_post_hz': 0.0, 'tone': tone_u(130.0)}, NEW, 'tc_l130'); m = min(len(frozen), len(y))
print('3. anchor L130 through Tone vs the frozen anchor render: %.1f dB re signal RMS, max |diff| %.1f dB re peak (%s)' % (rel(y[:m], frozen[:m]), db(np.abs(y[:m] - frozen[:m]).max() / np.abs(frozen).max()), 'inside the -120 dB bit-exact gate' if np.abs(y[:m] - frozen[:m]).max() < 1e-6 else 'not bit-exact: tolerance gate (signature) applies'))
# 4 moving Tone on Wreck
hf = butter(4, 2500, 'high', fs=SR, output='sos'); i0 = int(2.0 * SR); w = slice(i0, i0 + int(.04 * SR))
def mv(name, extra, ref_static):
    y = rn('A', {**W, **extra}, NEW, 'tc_mv'); seg = float(db(np.sqrt(np.mean(sosfilt(hf, y)[w] ** 2) + 1e-20))); pk = float(db(np.abs(y[w]).max())); pk_ref = float(db(np.abs(ref_static[w]).max()))
    print('4. %-44s HF>2.5k in 40 ms after the change %6.1f dB | peak %5.1f dB (static ref there %5.1f)' % (name, seg, pk, pk_ref)); return y
s130 = rn('A', {**W, 'tone': tone_u(130.0)}, NEW, 'tc_s130'); s6400 = rn('A', {**W, 'tone': tone_u(6400.0)}, NEW, 'tc_s6400')
mv('step 6400 -> 130, lane-like (no smoothing)', dict(tone=tone_u(6400.0), tone_to=tone_u(130.0), tone_t0=2.0, tone_dur=1e-6), s6400)
mv('step 6400 -> 130, live knob (5 ms smoothing)', dict(tone=tone_u(6400.0), tone_to=tone_u(130.0), tone_t0=2.0, tone_dur=1e-6, tone_smooth_ms=5.0), s6400)
mv('step 130 -> 6400, lane-like', dict(tone=tone_u(130.0), tone_to=tone_u(6400.0), tone_t0=2.0, tone_dur=1e-6), s130)
mv('sweep 130 -> Open over 0.25 s (crossfade at the end)', dict(tone=tone_u(130.0), tone_to=1.0, tone_t0=2.0, tone_dur=0.25), s130)
yo = mv('step Open -> 130, lane-like (5 ms crossfade)', dict(tone=1.0, tone_to=tone_u(130.0), tone_t0=2.0, tone_dur=1e-6), rn('A', {**W}, OLD, 'tc_open_w'))
yc = mv('step 130 -> Open, lane-like (5 ms crossfade)', dict(tone=tone_u(130.0), tone_to=1.0, tone_t0=2.0, tone_dur=1e-6), s130)
dy = np.abs(np.diff(yc[i0 - 2000:i0 + 6000])); print('   largest sample-to-sample jump around the Open crossfade: %.1f dB re peak (the open render itself reaches %.1f dB)' % (db(dy.max() / np.abs(yc).max()), db(np.abs(np.diff(rn('A', {**W}, OLD, 'tc_ow')[i0 - 2000:i0 + 6000])).max() / np.abs(yc).max())))
# 5 extremes
for u in (0.0, 0.5, 0.979, 0.98, 1.0):
    y = rn('A', {**W, 'tone': u}, NEW, 'tc_ex'); print('5. extreme tone=%.3f: finite %s, peak %.1f dB' % (u, bool(np.isfinite(y).all()), db(np.abs(y).max())))
