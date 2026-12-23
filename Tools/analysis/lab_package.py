"""Compact listening package from the existing gallery (no new renders): one WAV per reference, one for the minimal phrases, INDEX.txt, the study report."""
import os, sys, json, shutil
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np, soundfile as sf
G = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/references/gallery')
OUT = os.path.expanduser('~/Desktop/RawDub Listening Review'); os.makedirs(OUT, exist_ok=True)
SR = 44100; SIL = np.zeros(SR)
NAMES = {'truth': 'Truth Dub', 'heights': 'Higher Heights', 'warming': 'Dub Warming', 'kitachi': 'Kitachi In Dub', 'highrise': 'High Rise Vibrations'}
VAR = [('0_original_bass_stem', 'Original reference bass stem (Demucs), exact window that was transcribed'),
       ('1_current_BassV2', 'Current production behaviour (lab baseline): 3 ms attack, hold = gate, 100 ms release, one static timbre'),
       ('2_amplitude', 'Improved amplitude envelope'),
       ('3_register_timbre', 'Register-dependent timbre'),
       ('4_amplitude+register', 'Amplitude envelope and register-dependent timbre combined'),
       ('5_both+note_levels', 'Variant 4 plus the measured individual note levels')]
ENV = {'truth': 'C, attack 3 ms, decay 12 dB/s, release 160 ms', 'heights': 'C, attack 3 ms, decay 12 dB/s, release 160 ms', 'warming': 'C, attack 3 ms, decay 6 dB/s, release 160 ms',
       'kitachi': 'B, attack 15 ms, decay 0, release 60 ms', 'highrise': 'B, attack 3 ms, decay 0, release 60 ms'}
MECH = {'truth': 'none supported (variant 3 = variant 1)', 'heights': 'fixed post-lock low-pass', 'warming': 'low-pass with partial pitch tracking', 'kitachi': 'per-octave Weight/Grit offsets', 'highrise': 'per-octave Weight/Grit offsets'}
def mono(y): return y.mean(1) if y.ndim == 2 else y
def ts(s): return '%d:%05.2f' % (s // 60, s % 60)
idx = ['RawDub Listening Review: Bass V2 envelope / register-timbre / Sub Lock study (offline lab renders, 2026-12-19)', '',
       'Contains reference-derived audio (stem excerpts): for external review only, do not publish or commit. Nothing here is a production change.',
       'All variants of a track share exactly the same notes and timing (mechanical grid, no humanisation). Variants 1-5 are level-matched (RMS of the active part) to the reference stem; one second of silence separates the sections. Mono, 44.1 kHz, 24-bit.', '',
       'Full evidence and caveats: BASS_V2_ENVELOPE_REGISTER_STUDY.md', '']
for k, nm in NAMES.items():
    t = json.load(open(f'{G}/{k}/gallery_table.json')); tab = t['table']
    parts = []; pos = 0.0; lines = []
    for i, (v, d) in enumerate(VAR):
        p = f'{G}/{k}/0_original_bass_stem.wav' if i == 0 else f'{G}/{k}/matched/{v}.wav'
        y = mono(sf.read(p)[0]); parts += [y, SIL]
        extra = ''
        if i >= 1: extra = '  [envelope error vs reference %.1f dB, harmonic-ladder error %.1f dB]' % (tab[v]['env_rms_db'], tab[v]['ladder_rms_db'])
        lines.append('  %s  %s: %s%s' % (ts(pos), v.split('_')[0], d, extra)); pos += len(y) / SR + 1
    fn = f'{k}_comparison.wav'; sf.write(f'{OUT}/{fn}', np.concatenate(parts[:-1]).astype(np.float32), SR, subtype='PCM_24')
    idx += [f'{fn}  ({nm}; {t["bpm"]} BPM, 64 steps, {t["notes"]} notes, Tune {t["tune"]:.2f} Hz)', *lines,
            f'  Parameters: amplitude = {ENV[k]} (B: hold restarts on legato; C: envelope continues across legato). Register mechanism = {MECH[k]}.', '']
    print(fn, ts(pos))
SEMI = ['B0', 'E1', 'F1', 'G1', 'A1', 'C2', 'E2', 'G2']; PH = {'B0': 'steps (0,6) (8,2)', 'E1': '(0,3) (6,1) (10,4)', 'F1': '(0,10)', 'G1': '(2,4) (8,2)', 'A1': '(0,2) (4,2) (8,6)', 'C2': '(0,8) (12,1)', 'E2': '(1,5) (8,3)', 'G2': '(0,14)'}
parts = []; pos = 0.0; lines = []
for s in SEMI:
    for tag, d in (('current', 'production gate (3 ms attack, 100 ms release), Weight .45 Grit .35 fixed'), ('proposed', 'attack 8 ms, decay 9 dB/s, release 140 ms, Weight -0.25 and Grit -0.45 per octave above 60 Hz')):
        y = mono(sf.read(f'{G}/minimal_phrases/matched/{s}_{tag}.wav')[0]); parts += [y, SIL]
        lines.append('  %s  %s %s: %s' % (ts(pos), s, tag, d)); pos += len(y) / SR + 1
sf.write(f'{OUT}/minimal_phrases_comparison.wav', np.concatenate(parts[:-1]).astype(np.float32), SR, subtype='PCM_24'); print('minimal', ts(pos))
idx += ['minimal_phrases_comparison.wav  (eight original phrases, 72 BPM, 2-3 notes, no effects or automation; each pitch as current then proposed, RMS-matched with a common peak trim)', *lines, '  Note positions in 16th steps per pitch: ' + '; '.join(f'{s} {PH[s]}' for s in SEMI), '']
open(f'{OUT}/INDEX.txt', 'w').write('\n'.join(idx))
shutil.copy('docs/architecture/BASS_V2_ENVELOPE_REGISTER_STUDY.md', OUT)
