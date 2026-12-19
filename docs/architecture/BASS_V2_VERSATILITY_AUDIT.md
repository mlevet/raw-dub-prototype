# Bass V2 musical versatility audit (2026-12-19)

Scope: what the **current production engine** can do outside the dirty/harsh corner; no synthesis, UI or preset changes were made. Every sound was rendered by the real `AudioEngine` through `RawDubBassParity` (which now also accepts a `drums` block for in-context renders); nothing is post-processed. The only processing anywhere is a single gain per file in the `*_matched` copies (level match, see below). Tools: `Tools/analysis/vers_*.py`. Audio, raw and matched, under `~/Music/RawDub Analysis/bass_v2/Versatility/`; playable projects in `examples/bass_versatility/` (60 files, all parameters are ones on the current interface).

## 1. What the engine covers (measured)
**Random sampling of the clean region** (2 400 renders of a held F1: Grit <= 0.8 skewed low, Fold <= 0.3 on 40 % of draws, Focus, Metal <= 0.6, Metal ratio from {1, 1.41, 2, 2.76, 3, 4}, no Instability, no accent):

| dimension | reach |
|---|---|
| harmonic energy re the fundamental ("dirtiness") | -38 dB (pure sub) to +1 dB; median -7.5 dB. 96 of 2 400 are below -30 dB |
| even/odd balance (H2,H4.. vs H3,H5..) | -85 dB (odd-only) to +30 dB; 90 draws below -20 dB (clarinet-like), 75 above +15 dB |
| strongest harmonic above the fundamental (first 600 draws, those with a peak within -15 dB: 415) | H2 122, H3 91, H4 42, H5 27, H6 35, H7 29, H8 30, H9 24, H10 14: every position up to H10 is populated |
| **any harmonic louder than the fundamental** | **never: the maximum is -0.1 dB (0 of 2 400)** |

So the spectral territory is wide and mostly not "dirty": a sub, a round bass, an odd-harmonic hollow bass, an organ stack and a formant-like peak (H4/H5) all exist and were found by fitting target ladders (error 0.8-4 dB, `vers_select.py`). The one thing never reachable is a note whose fundamental is *weaker* than an overtone (octave-up character, DX-style 2:1 bass, strong "bell" partial). That follows from the fixed-pitch Sub Lock plus the 25 Hz high-pass/normalised shaper: the fundamental is the reference the shaper is built around.

**Time-domain probes** (`vers_probe.py`, F1, engine renders):
* Amplitude: fixed shape. Rises to -1 dB in 18 ms whatever Length is (3 ms attack plus the low-frequency build-up), holds for exactly Length, then falls -20 dB in 50-70 ms and -40 dB in about 84 ms. There is no decay or sustain segment: a "pluck" is a short *gate* (Length 50-110 ms), not a natural exponential decay. Not a problem for 100-300 ms notes, a limit for a pluck that should bloom and die on its own.
* Timbre in time: **non-accented notes have a static spectrum**. The spectrum moves during a note only through (a) the accent push, which decays with the one shared AccentDecay, (b) a DRAW curve on Fold/Focus/Metal/Grit, (c) Settle/Glide. Accent centroid falls from 120-180 Hz to the steady 50 Hz within 20-60 ms (decay 60 ms), so an accented tick is a real transient; a normal note has none.
* Pitch: Settle/Speed give an elastic onset (measured track moves toward the target over Speed ms; the pitch tracker is unreliable in the first 60 ms at 44 Hz, one period is 23 ms). Glide is legato-only (overlapping notes) and works: Glide 120 ms reaches 60.3 of 65.4 Hz after 60 ms, 120 ms is 64.4 Hz. Drift 50 gives a pitch standard deviation of 16 cents (range 71 cents).
* Retrigger: the second of two notes dips -10.5 dB at the onset (release plus attack), a natural "re-pluck" but no legato retrigger without a dip other than the Glide overlap.

## 2. The twelve sounds (all clean, no Instability, Grit <= 0.64, Fold <= 0.24)
Measured on the sustained notes, harmonic levels re the fundamental (B0/E1/F1/C2 share the same ladder to within 0.4 dB):

| sound | what it is | H2..H8 (dB re H1) | built from |
|---|---|---|---|
| 01 Subsonic | pure sound-system sub | -46, -34, -68.. (D -34) | Weight .31 Grit .06 |
| 02 Round | compact digital-roots bass | -13, -20, -33, -44, -41, -46, -57 | Weight .81 Grit .5 |
| 03 Hollow | woody, odd harmonics (H3, H5 only) | -32, **-11**, -35, **-19**, -39, -26, -44 | Weight .13 Grit .64 |
| 04 Organ | sustained organ stack, Focus drawn slowly | -3, -9, -15, -19, -19, -25, -26 | Weight .49 Grit .31 Focus .18 |
| 05 Vocal | formant peak H4-H5, a Focus wah on every beat | -23, -16, -14.5, **-11**, -13, -22, -34 | Weight .31 Fold .05 Focus .47 |
| 06 Reed | nasal, H3/H5-led | -24, **-4**, -17, **-9**, -24, -19, -33 | Weight .19 Grit .13 Fold .24 |
| 07 Pluck | short gate 110 ms, Focus bite on accented notes | -12, -29, -24, -38, -42, -45 | Weight .6 Grit .25 AccentFocus 1 AccentDecay 90 |
| 08 FM tick | clean sub with an inharmonic 2.76 ratio tick on accents | sub (-46, -30..) | Metal ratio 2.76, AccentMetalFold 1, AccentDecay 45 |
| 09 Rubber | elastic: pitch falls in from +100 cents over 130 ms, a little drift | same ladder as Round | Settle 100 Speed 130 Drift 5 |
| 10 Slide | legato glide F1-C2-F1-B0 | -11, -27, -29, -32 | Glide 140, Length 600 |
| 11 Sub + bell | clean sub; two accented notes ring metallic | sub | Metal ratio 2.76, AccentMetalFold .9, AccentDecay 160 |
| 12 Primitive | slow heavy: pitch rises from -60 cents over 350 ms, long notes | -16, -22, -30, -43 | Weight .85 Grit .55 Settle -60 Speed 350 |

Honest note: 01/08/11 share one steady spectrum (they differ only in accents) and 02/09 share another (they differ in pitch behaviour); the *distinct* steady spectra are 01, 02, 03, 04, 05, 06, 07 and 12. Four of the twelve are distinct by articulation, not by timbre; that is itself the finding: **timbre variety is large, but each sound has one static spectrum**.

## 3. Listening gallery (`.../Versatility/wav/`)
Files per sound `NN_Name__<kind>`: `sustained` (B0, E1, F1, C2, 2.4 s each at 60 BPM), `phrase` (the same 5-note phrase on every sound: F1 F1 C2 E1 B0 on steps 0,3,6,10,13 of one bar at 140 BPM, repeated 4 times), `articulation` (a phrase written for that sound, see the table in `vers_gallery.py`), `context` (the common phrase over a sparse kick, rim and hat pattern: kick "Babylon" on steps 1, 7, 11; rim on 13; hat on 3, 7, 11, 15), `articulation_context`. `raw/` holds the renders as they came out of the engine. `matched/` holds one gain per file so that **the bass alone sits at -12 dB RMS** (the gain is computed from a bass-only twin render, then applied to the mix, so the drums are not touched individually); `compare/ALL_<kind>__matched.wav` plays the twelve in order with 1.2 s gaps. Only the matched copies have a gain; the raw ones are untouched.

## 4. Architecture assessment
| direction | status | note |
|---|---|---|
| pure sub | **already achievable and intuitive** | low Weight, low Grit |
| round compact roots | achievable and intuitive | Weight/Grit |
| hollow woody (odd harmonics) | achievable, **hard to discover** | the odd-only region is narrow (low Weight with high Grit, no Fold); 90 of 2 400 random draws; no control says "odd" |
| organ stack | achievable, hard to discover | the flat ladder needs Weight ~.5 with a little Metal or Focus |
| vocal / resonant | **partial** | one formant-like peak (H4-H5) via Focus, movable by DRAW; no second formant, no Q, no vowel-like pair; best fit 3.9 dB rms |
| reedy/nasal | achievable, hard to discover | Fold 0.2 with low Weight |
| short pluck | **partial** | gate only, no natural decay; works because Length can be 110 ms and an accent adds a Focus bite; unaccented notes have no transient |
| clean FM-like tick | partial | exists **only on accented notes**, one shared decay, one ratio per instrument; cannot be *every* note and cannot have a different decay than the Focus bite |
| elastic/rubbery | achievable (Settle/Speed), partial control | pitch elastic only on onset, same for all notes unless drawn |
| slides / legato | achievable | Glide needs overlapping notes (not discoverable from the UI) |
| deep bass with occasional metallic articulation | achievable | accent-driven, works |
| heavy primitive | achievable | |
| **overtone-dominant / octave-up / bell timbres** | **fundamentally limited** | fundamental always the strongest partial |
| **spectral evolution within a normal note** (bloom, filter-like pluck) | **fundamentally limited** without drawing | one shared AccentDecay is the only built-in timbre envelope, and only for accents |
| independent amplitude decay | fundamentally limited | gate + fixed release |

## 5. Recommendations (ranked by musical benefit / cost / interface cost)
1. **A per-note timbre envelope that does not need an accent** (e.g. let the existing AccentFocus/AccentMetalFold push also apply at a fraction to normal notes, or a second decay): the largest gap, because it turns the static spectra above into plucks and blooms. Cost: low (the accent plumbing exists, `BassVoice` already decays the push), interface: at most one parameter (or none: reuse AccentDecay), but it touches the "normal vs accent" musical logic, which should be discussed.
2. **Natural amplitude decay** (a decay segment with Length as the gate, per ENV-SEGMENT-001: declare target, duration, curve law, retrigger from current value). Cost: low-medium, interface: one parameter or fold into Length as a curve.
3. **An odd/even or "hollow" axis exposed**: the sound exists but is in a narrow region. Either a preset-level answer (cheap, zero interface) or retaining the current knobs and relabeling. Cost nil; recommend the presets only.
4. **Second formant / Q for Focus** (two-peak vowel): medium cost; the Sheet's formant material (SYN-FORMANT-001) and VPS/PD (SYN-VPS-001, §4.4) are the relevant sections. Interface: none if tied to the existing Focus. Benefit only if the vocal direction matters to you musically.
5. **Overtone-dominant timbres** (octave-up/bell, DX-like 2:1): needs a different relation between carrier and the locked fundamental (phase modulation per MOD-FMPM-001, ratio carrier:modulator with a rational ratio keeping the common fundamental). Cost: high (architecture), benefit: opens a territory the engine cannot reach at all. Not necessary for the roots/steppers references above; I would not do it before 1-2.
Not recommended: more engines or modes; anything touching Sub Lock.

Where the Sheet does not prescribe (the exact form of the per-note timbre envelope), the proposal is **derived/pending**, to be tested with sweeps before production, as per the source rule.

## 6. Caveats
Spectral targets were fitted by search over sampled parameters, not designed by ear; the sounds are starting points for your listening, not recommendations. The harmonic ladders are measured on 0.8 s of held note with a Hann window; amplitude/pitch probes use envelope and Hilbert tracking.
