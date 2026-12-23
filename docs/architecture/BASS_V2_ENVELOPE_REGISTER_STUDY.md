# Bass V2 — envelope, register timbre and Sub Lock: offline study (2026-12-19)

Scope: experimental study, **offline only**. No production DSP, interface, preset or golden baseline was changed; nothing was committed or pushed. All reference audio, stems, excerpts, transcriptions of the recordings and every render derived from them stay in `~/Music/RawDub Analysis/bass_v2/references/` (`gallery/` for listening); this document carries numbers only. Tools: `Tools/RawDubBassLab.cpp` (standalone renderer, no JUCE), `Tools/lab/bassv2_lab_voice.h` (copy of `Source/BassV2Dsp.h` with experimental switches that default to production), `Tools/analysis/lab_*.py`, `ref5_literal.py`.

Labels: **[M]** measured, **[D]** derived, **[H]** hypothesis, **[I]** interpretation. No external DSP code or published algorithm was used: every variant is a re-parameterisation of the project's own voice (envelope shape, a filter ahead of or after the lock, slider offsets per octave, lock mix). The DSP Integration Sheet source rules were therefore not triggered; nothing is imported.

## 0. Corrections to the previous report (BASS_V2_REFERENCE_STUDY.md)
1. **Truth Dub octave error [M].** The "86.4 Hz" note group is the 43.2 Hz fundamental with H2 ≥ H1 (level at f/2 relative to f: −0.7 dB in both stem and original, n = 56). Hence the "22 dB register-dependent H2" claim is **withdrawn**. Truth has two note groups (42.3–43.4 Hz and 38 Hz) with H2/H1 between −7 and +0.7 dB. Octave audit of all other groups: f/2 ≤ −37 dB, no other error.
2. **Kitachi section mixing [M].** The earlier "consensus pattern" merged a sustained section (before ~128 s: E1 held 2.3–2.5 s) with the 140 ms staccato section after it, so the 1 s periodicity and the "142 ms median duration" were artefacts of the method. Literal transcription of the exact window replaces it (section 1).
3. The decay slopes (Truth −17…−40 dB/s, Heights −3…−21 dB/s) used a window that included the release edge: **treat them as unreliable**. The envelope fits below replace them.
4. Recommendation #1 of the previous report (pitch-dependent ladder) is **re-based on High Rise and Kitachi only**, with Heights needing a different mechanism (section 3).

## 1. Reconstruction accuracy
Method [D]: literal transcription of an exact 64-step (4-bar) excerpt, no consensus: 130 Hz low-pass, Hilbert envelope, gate −16 dB, split on ≥8 dB dips, legato splitting from the instantaneous frequency (notes ≥200 ms, pitch plateaus ≥90 ms), onsets snapped to a 32nd-note grid with the grid phase fitted per track, notes that start before the window and are still sounding are carried in. Pitch is snapped to equal-tempered semitones from a per-track Tune (rms error 6–22 cents, max 39). The mechanical grid is kept: **no humanisation**. Reference and render have the same length (64 steps; 6.85–8.01 s).

| Track | BPM | Window | Notes | Legato | Grid residual median / 10–90 % range | Note length min / median / max (steps) |
|---|---|---|---|---|---|---|
| Truth Dub | 140.13 | 58.70–65.55 s | 20 | 0 | +4 ms / −19…+14 | 0.6 / 2.4 / 4.0 |
| Higher Heights | 131.815 | 60.29–67.57 s | 18 | 8 | +2 ms / −10…+9 | 2.0 / 2.1 / 4.9 |
| Dub Warming | 123.90 | 59.79–67.54 s | 24 | 7 | −1 ms / −9…+13 | 1.3 / 1.9 / 6.0 |
| Kitachi | 119.885 | 108.53–116.53 s | 16 | 0 | −15 ms / −23…−9 | 0.5 / 0.6 / 18.9 |
| High Rise | 134.21 | 58.37–65.52 s | 23 | 0 | −4 ms / −13…+11 | 1.0 / 1.9 / 3.9 |

**Kitachi [M].** The window holds a long E1 (about 18.9 steps, carried in from before the window) plus a 4 s fill (blips at 41.1/44.5/49.6 Hz, a held A1 of ~2.8 steps, descending blips 55/49/44 Hz); blip spacing is ~1.4–1.5 steps (a 32nd/dotted-16th feel). The user-reported mismatch is resolved: the earlier excerpt was 12 s against a 9 s reconstruction, and the reconstruction lacked the sustained E1. Autocorrelation of the 50 ms low-band envelope (lags 1 / 2 / 4 s): reference 0.17 / −0.18 / **0.45**; current Bass V2 render 0.24 / −0.17 / **0.39**. The 4 s structure is now reproduced; the 1 s periodicity is no longer dominant in either.
**Truth [M].** Octave fixed (above). First note at step 2.5 and a carried note from step −0.5 (36.9 Hz, 2.5 steps). Onset residual ±20 ms.
**Heights [M].** The staircase C#2→E2→F#2 (69.9/83.2/93.4 Hz) is three legato notes inside one gate: steps 1/3/5, 9/11/13, 33/35/37, 41/43/45; F#1 (46.4 Hz) notes of 4 steps at 17/21/25; F#2 notes at 49/53/56.5.
**Warming [M].** Sequenced to ±9 ms, nearly continuous (note steps sum to 62 of 64), 7 legato transitions (e.g. 66.4→78.9 Hz, 58.9→46.8 Hz).
**High Rise [M].** Seven 1–2 step notes per bar on 56/59 Hz plus long 74.5 Hz and 37.3 Hz notes (3.3–3.9 steps).

Transcription error vs synthesis limit [D]: (a) **transcription errors found and fixed**: Truth octave, Kitachi section mixing and window length, missing legato structure in Heights/Warming, notes carried into the window; (b) **residual transcription uncertainty**: ±20 ms grid residual, pitch snap up to 39 cents, per-note levels not transcribed except in variant 5; (c) **synthesis limits of the engine**: it cannot place notes off the 16th grid (Kitachi blips at 1.4–1.5 steps, 32nd positions), so playable engine projects are grid-snapped approximations; the lab renders keep the 32nd grid.

**Lab validation [M].** The lab voice against the real engine, first 16 steps: plain notes correlation 0.99981 (residual −34 dB re engine), legato with glide 0.99991 (−37 dB), Settle plus accents 0.99283 (−18 dB, accent carry-over and the master stage). Engine/lab level ratio 0.86 (master stage gain).

## 2. Amplitude envelope

### 2.1 Mechanism measurements (lab, F1 unless stated) [M]
| Test | Result |
|---|---|
| Attack, requested → measured 10–90 % rise (cosine) | 1/3/10 ms → 17/17/15 ms; 30 → 18; 100 → 53; 300 → 139 ms. **Requests under about 30 ms are indistinguishable**: the floor (15–17 ms) is the Sub Lock build-up plus the 25 Hz high-pass (lock off: 19 ms). Linear 100/300 ms → 69/196 ms; exponential → 34/73 ms. |
| Natural decay, exponential in dB, requested → measured over a 2 s gate | 6/12/24 dB/s → 6.0/12.0/24.0; 48 → 39 (reaches the −60 dB floor). The linear-amplitude shape does not give a usable dB slope (it falls off a cliff): dropped. |
| Short notes, gate 25–150 ms | peak identical to a 600 ms note (0.0 dB); time from gate end to −40 dB: 95 ms (production 100 ms release) vs 26 ms with a 25 ms release. |
| Long notes | 3 s at 12 dB/s: −37.9 dB at 3 s (expected −28.8: Sub Lock and filters add decay); indefinite sustain: 0.12 dB drift over 8 s. |
| Release independent of Length | production fall (90→10 %) 93–103 ms for gates 100/300/800 ms: already independent of note length, but fixed. Adjustable: 40 ms → 48–55 ms. |
| Retrigger, same pitch 150 ms apart | production (8 ms choke + voice reset): envelope dips to zero, discontinuity ratio 0.45; `retrig=1` (re-attack from the current level, oscillator and lock keep running): no dip, 0.28. |
| Legato F1→C2 | production, Glide 0: **discontinuity ratio 19–20** (the lock re-imposes its fixed phase at the pitch jump), Glide 80 ms: 1.03. B (decay restarts): +5.5 dB step at the change. C (decay continues): −0.5 dB; C with relift 0.5: +2.5 dB. |
| Settle with a slow attack and decay | f0 43.0/44.1/43.9/43.6 Hz at 20/60/120/300 ms (target 43.65, start +60 cents): Settle is unaffected. H1 re envelope constant (−6.5/−6.6 dB at 0.2/0.7 s): the lock holds H1 while the envelope moves. |

### 2.2 Fit to the five references [M/D]
Variants: **A** production gate (3 ms attack, hold = Length, 100 ms cosine release, restart on legato); **B** adjustable attack, exponential natural decay in the held part, adjustable release, hold restarts on legato; **C** = B with the envelope continuing across legato notes; **D** (alternative) not separately supported: no measurement distinguishes a fourth shape. Error = rms (dB) of the 10 ms low-band envelope difference to the reference stem over its active range (level offset removed), identical notes. Grid of 200 settings per track (attack 3–130 ms, decay 0–32 dB/s, release 30–160 ms).

| Track | A (production) | Best of B/C | Best settings |
|---|---|---|---|
| Kitachi | 8.64 | 6.21 | attack ≤15 ms, decay 0, release 60 ms |
| Truth | 8.39 | 7.57 | attack 3, decay 12 dB/s, release 160 ms (a 100 ms attack: 9.8, worse) |
| Heights | 5.48 | 3.97 (B), 4.21 (C) | attack 3, decay 12–20 dB/s, release 160 ms |
| Warming | 3.84 | 3.37 (C), 3.41 (B) | attack 3, decay 6 dB/s, release 160 ms |
| High Rise | 7.01 | 6.42 | attack 3, decay 0, release 60 ms |

Findings:
* **The envelope parameter that varies between tracks is the release (60 ms for Kitachi and High Rise, 160 ms for Truth, Heights and Warming; production 100)** and the decay (0–20 dB/s). Attack is not a discriminating parameter below ~30 ms; slower attacks never won (Truth's reference rise measures 63 ms, Heights 13, Kitachi 31, High Rise 28, against the lab production 15/7/11/53 with the same measure, n = 5–14 notes per track: contradictory, not a reliable signal) **[M, weak]**.
* **C is not better than B on the envelope-error metric** (differences ≤0.25 dB, in the wrong direction for Heights). Its benefit is the absence of a +5.5 dB step on legato notes, which the metric barely sees **[D]**.
* The gain from any envelope change is 0.5–2.4 dB of envelope error: **the envelope alone does not explain the perceived uniformity.** Per-note level spread in the references [M]: standard deviation 1.2 (Heights, Kitachi), 1.6 (Warming), 2.1 (Truth), 3.0 dB (High Rise). Level depends on register in High Rise (37 Hz −19.1 dB, 56 Hz −13.1, 59 Hz −12.3), Heights (−12 semitones +3 dB louder), Warming (−2.8 dB per +5 semitones). The Sub Lock holds H1 constant (±0.0 dB, section 4), so the engine cannot produce such a tilt except through per-step scale. Gallery variant 5 adds the measured per-note levels; it lowers the envelope error by up to 0.9 dB (Warming 3.63 → 3.15, High Rise 6.99 → 6.43) **[M]**; hypothesis [H]: much of the uniformity in listening comes from constant per-note level and a fixed release, not from the attack.

## 3. Register-dependent timbre
Measurement re-verification [M]: ladders (H2/H3/H4 re H1, median over notes ≥200 ms) in the **stem and the original mix** agree to within 0.5–4 dB wherever the content is below 100 Hz; the original's H4 above −36 dB in Heights/Warming is other instruments (stem −53…−59 dB), so H4+ is not used for those two. Truth: the f/2 test shows no octave jump; the groups 42.5/43.3/38 Hz give H2 −3.6/−3.6/−7.3 dB, H3 −20…−21: one family, no register switch. Heights: H2 −23.8 dB at 46.4 Hz, −41.5 at 92.7 Hz (stem; original −23.1/−25.5, so part of the high-register H2 in the original may be non-bass energy; with the mix as ground truth the register effect is 0.4–18 dB, with the stem 18 dB: **uncertain**). High Rise: H3 re H1 −2.4 (37.3 Hz), −15.6 (56.1), −17.2 (59.4), −21.1 (74.6) in stem and mix alike: **solid**. Warming: H2 −28.0/−29.7/−31.0 at 58.8/66.4/78.6 Hz: nearly flat (3 dB). Kitachi: H3 −15.4 at 41.2 Hz only (one pitch class in this window).

Whole-phrase fits, **one parameter set per phrase**, to the per-note ladders H2–H5 re H1 (rms dB over all notes ≥150 ms, 16–22 notes; Kitachi 4 notes). Mechanisms (lab): **A** production (static Weight/Grit); **B** fixed-cutoff 4th-order low-pass (fitted), ahead of the lock (pre) or after it (post); **C** low-pass with cutoff tracking pitch (fc = f0^k, k fitted 0–1.5); **D** Weight and Grit offset per octave from a 60 Hz reference (pdW, pdG, fitted); **E** D plus fixed low-pass.

| Track | A | B post / pre | C post / pre | D | E (D+LP) | Oracle: own Weight/Grit per pitch |
|---|---|---|---|---|---|---|
| High Rise | 7.12 | 5.81 / 5.80 | 5.81 / 5.80 (k→0) | **4.06** (pdW −.14, pdG −.62) | 4.07 | 3.73 |
| Kitachi | 2.88 | 2.83 / 2.84 | 2.83 / 2.84 | **1.96** (−.10 / −.31) | 1.96 | 1.96 |
| Heights | 12.35 (floor) | **5.28** (66 Hz, W.78 G1.0) / 6.20 | 5.40 / 5.69 | 12.45 | 5.20 | 12.35 |
| Warming | 2.70 | 2.70 / 2.70 | **2.22** (88 Hz, k .77) / 2.23 | 2.56 | 3.26 | 2.52 |
| Truth | 5.57 | 5.55 | 5.56 | 5.48 | 5.59 | 5.24 |

Reading [D]:
* **D (pitch-dependent Weight/Grit) wins where the reference is a harmonic ladder that thins out upward** (High Rise: −43 % error, Kitachi: −32 %), and the per-pitch oracle is only 0.1–0.3 dB better, so one pair of offsets captures nearly all of it. Signs: both negative, i.e. **fewer harmonics as the pitch rises**.
* **Heights is out of reach of any Weight/Grit setting** (oracle = 12.35): its H2 −41 dB near 93 Hz is below what the engine's static ladder can produce. Only a filter works (B post 5.3). A fixed cutoff beats a tracked one (the fit pushes k to the lower bound). Pre-lock filtering is slightly worse than post-lock here because the lock restores H1 and re-adds relative energy; post-lock filtering lowers H1 at the cutoff **[H]**: keep the deep sub intact by choosing the cutoff above the lowest note (≥1.4× the highest fundamental in use).
* **Warming**: tracking gives only 0.5 dB; the reference is nearly flat across registers.
* **Truth: no register mechanism is supported** (every variant 5.5 ± 0.1 dB); the previous claim is retracted.
* Whole-phrase check: gallery variant 3 vs 1 (same notes) reproduces the improvement phrase-wide: ladder error High Rise 7.12 → 4.06, Kitachi 2.88 → 1.96, Warming 2.69 → 2.22, Heights 12.35 → 5.28, Truth unchanged.

## 4. Sub Lock
Production lock kept as reference. Lab conditions: **lock 1.0** (production), **lock 0.5** (half the correction), **unlocked** (0), **comp α = 0.5 / 0** (exponent on the analytic 25 Hz high-pass compensation inside the lock target). Gain matched where a level is compared (same slider values, no per-condition gain).

| Measurement (W.222 G.454 unless stated) | lock 1.0 | lock 0.5 | unlocked | comp α 0.5 | comp α 0 |
|---|---|---|---|---|---|
| H1 range B0…G2 (8 pitches) | **0.0 dB** | 8.8 (rising with pitch, +5.7 at E1 to +8.8 at G2 re B0) | 0.7 | 0.4 | 0.8 |
| RMS range B0…G2 | 0.0 | 7.5 | 0.7 | 0.4 | 0.7 |
| H1 change when the timbre moves over four settings | 0.0 | 2.6–7.7 | **11.5** | 0.0 | 0.0 |
| RMS change, same | 2.1 | 5.0–5.5 | 12.1 | 2.1 | 2.1 |
| H1 band range during a Grit sweep 0.05→0.95 within one note | 0.0 | 2.8 | 9.8 | 0.0 | 0.0 |
| RMS range during that sweep | 1.1 | 4.8 | 10.8 | 1.3 | 1.2 |
| Ladder H2/H3/H4 at B0 vs G2 | −24.2/−13.8/−30.4 for both | −15.1/−4.7/−21.3 vs −23.8/−13.5/−30.1 | −23.7/−13.4/−30.0 vs −24.5/−14.1/−30.8 | – | −23.4/−13.1/−29.7 vs −24.1/−13.8/−30.4 |
| 10–90 % rise, F1 | 6 ms | 4 | 7 | 4 | 3 |
| Same-pitch retrigger discontinuity | 0.46 | 0.33 | 0.91 | 0.32 | 0.90 |
| Legato fifth, Glide 0, discontinuity | **19.6** | 12.7 | 1.6 | 4.4 | 2.5 |
| Worst peak (5 timbres, 8 pitches) | −3.6 dBFS | −4.5 | −3.8 | −2.6 | −1.9 |
| Sub-20 Hz energy re 20–400 Hz, worst | −58.1 dB | −59.8 | −58.3 | −58.6 | −58.4 |

Findings [M/D]:
1. **The lock is what makes timbre changes level-neutral** (H1 constant to 0.0 dB over timbre and register). Unlocked, the same slider moves change H1 by 11.5 dB: the natural coupling of brightness and loudness, which the references show but which makes a Grit sweep unusable as a musical gesture; lock 0.5 keeps 2.6–7.7 dB of it but makes H1 rise with pitch (+8.8 dB from B0 to G2) and the ladder richer at the low end (B0 H3 −4.7 vs −13.5 dB at G2). The register tilt in the references is smaller (High Rise +6 dB over a fifth, Heights −3 dB over an octave downward), so partial lock is not a substitute for an explicit tilt **[D]**.
2. **Unlocked (and the compensation exponent) does not change the harmonic ladder across registers** (H2…H4 within 0.9 dB B0–G2). The lock therefore does **not** create the production engine's register-independence of timbre; that comes from the shaper being pitch-blind. It only normalises level.
3. **Cost of the lock [M]: discontinuity at legato jumps without Glide** (19.6 vs 1.6 unlocked; the lock re-imposes its fixed phase at the jump). Heights' staircase and Warming's transitions are such jumps in the reference. With Glide 80 ms: 1.03.
4. Attack and retrigger are essentially unaffected; the infrasonic content is unchanged (−58…−60 dB re the 20–400 Hz band in all conditions; B0 at 30.9 Hz included) and peaks stay below −1.9 dBFS in every condition. The α compensation matters only near the 25 Hz high-pass (B0): its effect elsewhere is below 0.8 dB.
5. Conclusion: keep the lock exactly as production. The only measured defect is finding 3.

## 5. Gallery (local) — guide
`~/Music/RawDub Analysis/bass_v2/references/gallery/<track>/` for truth, heights, warming, kitachi, highrise:
* `0_original_bass_stem.wav`, `0_original_mix.wav` (the exact window the notes were transcribed from).
* `raw/` and `matched/`: **1_current_BassV2** (production envelope, one static timbre, best phrase fit), **2_amplitude** (attack/decay/release from section 2.2; C for Truth, Heights, Warming; B for Kitachi, High Rise), **3_register_timbre** (best mechanism of section 3: High Rise D, Kitachi D, Heights B post, Warming C post; Truth none, so 3 is identical to 1 for Truth and 4 to 2), **4_amplitude+register**, **5_both+note_levels** (extra: measured per-note levels). All variants share exactly the same note list; the matched files use the RMS of the active part of the reference stem (peaks above 0 dBFS were trimmed in the file only: Truth 5 and Heights 4 and 5 are trimmed to about −1 dBFS).
* `with_reference_drums/`: the same reference drums stem under the original bass stem and under each matched variant; only the bass changes.
* `engine_project/`: a grid-snapped version for the real engine (production DSP, 16th grid, notes only, Tune/Length from the track): `<key>__gridsnapped.spec.json` and the playable project `<key>__gridsnapped.json` written by `RawDubBassParity`. It is a convenience: sub-step notes are moved to the nearest step.
* `minimal_phrases/`: eight original phrases (2–3 notes, 72 BPM, no effects, no automation) on B0, E1, F1, G1, A1, C2, E2, G2, each as `current` (production gate, one timbre) and `proposed` (attack 8 ms, decay 9 dB/s, release 140 ms, Weight/Grit −0.25/−0.45 per octave), raw and level-matched with a common trim.
Listen in this order: 0 → 1 (what the engine does now) → 2 (envelope only) → 3 (timbre only) → 4. Questions: do the notes breathe differently (2)? does the register change character (3)? is the "same-ness" gone in (5)?

## 6. Ranked recommendations (musical benefit / complexity / interface cost)
1. **Fix the legato jump discontinuity (Sub Lock phase) [low complexity, no interface cost, benefit clear for staircase basslines]**: cross-fade the lock's phase/amplitude target over 5–10 ms on a legato pitch change with Glide 0. Target discontinuity ≤ 2 (unlocked is 1.6).
2. **Pitch tilt of the ladder: one bipolar control, "Tilt" [benefit large for ladder bass (−32…−43 % ladder error), medium complexity (per-note offset of Weight/Grit from the note pitch, already applied per control tick), cost 1 control]**: pdG ≈ −0.3…−0.6, pdW ≈ −0.1 per octave fits; one knob scaling both (pdW/pdG ≈ 0.2–0.3). Default 0 = production.
3. **Gate shape: one macro "Body" (decay 0…20 dB/s and release 60…160 ms moved together) [benefit modest on the metric (0.5–2.4 dB), cheap, 1 control]**, default = production gate. Reasonable because the two tracks that want the long release also want the decay. Attack stays 3 ms: no evidence to expose it. A separate Release knob is the lower-cost alternative (hypothesis [H]: Release alone captures about half of the gain).
4. **Per-note level tilt with pitch (the missing dynamics) [H]**: the data say 3–9 dB of register-dependent level, which the lock removes. A level-vs-pitch tilt (separate from the lock) is cheap (a gain per note) but interacts with Sub Lock's purpose; validate by listening to variant 5 before deciding.
5. **Fixed low-pass for near-sine basses (Heights type) [benefit narrow, complexity low, 1 control]**: only if the near-sine family is wanted; otherwise Weight at the low end plus Tilt cover the rest.
6. Not recommended: tracked cutoff (no benefit over fixed), lock changes (the lock is correct), a legato continuation envelope in production before listening (C ≈ B on the metric).
Smallest coherent control set: **Tilt** and **Body** (two controls), reusing Length (gate), Settle, Glide, Weight, Grit. A two- or three-note bassline is possible with Length long, Body mid, Tilt set once (see `minimal_phrases`).

## 7. Implementation plan
1. Lock phase cross-fade at legato jumps (production change, golden for legato-with-Glide-0 changes only; validate with `lab_sublock.py` S4).
2. Tilt: voice-level offset of Weight/Grit from log2(f0/60), tested with `lab_register.py` and the existing versatility audit (static ladder should stay equal at Tilt 0).
3. Body: envelope parameters in BassVoice (decay in dB/s, release in ms), choke and legato logic unchanged; test T1–T8 of `lab_env_tests.py`.
4. Listen to the gallery first; only then pick 2–3 above.

## 8. Limits
* Stems are Demucs; below 100 Hz stem and mix agree, but the high register of Heights and the upper harmonics of Kitachi are incomplete; mastering EQ and compression of the originals are not removed.
* The envelope metric is the low-band (≤220 Hz) amplitude envelope; fits use one 8 s window per track.
* The lab reproduces the engine to correlation ≥0.993 (≥0.9998 for plain/legato); the master stage is not in the lab (gain 0.86 and mild nonlinearity), so absolute levels differ by about 1.3 dB from engine renders.
* Per-track timbre starts from the earlier nearest-render fits; the mechanism comparison fixes Fold/Focus/Metal and fits only Weight, Grit and the mechanism parameters.
