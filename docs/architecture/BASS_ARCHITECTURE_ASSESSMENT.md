# Raw Dub — Bass architecture assessment (v2)

Date: 2026-12-16 (v1 17:53, v2 18:01 — versatility requirement added)
Status: **hybrid architecture approved for offline prototyping (2026-12-16 21:54). No
production implementation. The repository was not modified.** Decisions in §9.
Inputs read: `HANDOFF.md` (branch `docs/handoff-2026-12-16`), `README.md`, `SOUND_PLAN.txt`,
`REFERENCE_MEASUREMENTS.txt`, `BASS_DUB_PRESSURE_ANALYSIS.txt`, `RECENT_CHANGES.txt`,
`CURVE_AND_OVERRIDE_SYSTEM.txt`, `Source/BassSynth.h/.cpp`, `Source/Resonator.h`,
`Source/ParamID.h`, `Source/PointCurve.h`, `Tools/RawDubTests.cpp`, and the DSP Integration
Sheet bundle `DSP_Integration_Sheet_2026-08-15` (binding DSP source, see `DSP_SOURCE_RULE.md`).

---

> **See also `GLOBAL_ARCHITECTURE_REVIEW.md` (2026-12-16).** The DRUMS direction moves Raw Dub
> to a shared Voice slot model. The bass keeps its own page and the controls proposed here.
> Two points move to the global level:
> - "continuous DRAW" (§6.5) becomes a per-parameter evaluation rate (D5);
> - the bass redesign is implemented after the Voice plumbing (D8). The offline experiments
>   can run now.

## 0. How to read this document

| Label | Meaning |
|---|---|
| **[Sheet: ID, state]** | Documented in the DSP Integration Sheet (`dsp-bible.md`), with its evidence state from `provenance-ledger.md`. No errata found for the cited sources (S079 ch.16, S100, S120, S057, S090, S052). |
| **[Derived]** | Short derivation from Sheet premises, shown inline. |
| **[Tested here]** | Offline numerical check run in this session. Methods in §11. One-cycle or 2 s renders, no envelopes unless stated, no aliasing model. Valid only within those assumptions. |
| **[Repo]** | The project's own measurements, listening logs or code. |
| **[Hypothesis]** | Original design reasoning. Equivalent to Sheet state `pending`: a lead, not guidance. Must not become production DSP without a test and a listening verdict. |

Nothing here comes from web sources, outside literature or model memory as DSP authority.
Genre remarks are musical context only.

---

## 1. Summary

1. Of the five candidate architectures (two-op FM, phase distortion, independent sub +
   harmonic layers, resonant subtractive, pitched modal resonators), **none should be the
   instrument on its own**.
2. **Core finding:** one sine through an **asymmetric saturator** reaches all five measured
   UK dub basslines within 0–3 dB on H2–H5 with two controls **[Tested here]**. A sixth,
   TNT Roots — "Salvation" (an almost pure sine, measured in this session), is matched exactly
   on H2/H3 with Weight ≈ 0. TNT Roots alone spans both ends of the Weight axis. The current
   Classic core is 10–15 dB off, because its symmetric shaper cannot make H4.
3. **The core alone is not versatile enough** **[Tested here + Derived]**:
   - it is strictly harmonic, so it can never sound metallic;
   - it cannot place a spectral peak, so it can't do resonant or elastic sounds;
   - its brightness hits a ceiling at about −15 dB re H1 (a square wave);
   - DRAW curves only change it once per note.
4. **Proposal: a hybrid with one control surface.** Internally the voice is a chain of
   phase-domain stages (phase modulation, a phase-warp formant) and a shaper whose range runs
   from saturation into folding. Externally each control is **one independent musical
   dimension**, not a technique. There is no engine selector.
5. **Enabling mechanism: Sub lock.** For any memoryless map of the sine, the fundamental is a
   computable complex coefficient (sine and cosine parts). Adding back the difference to the
   target restores it exactly in steady state and leaves every other harmonic untouched
   **[Tested here in steady state]**. Under dynamic modulation it is **approved for testing,
   not yet validated** (E6). Destructive techniques become usable
   for bass because the sub is guaranteed: FM's −18 dB fundamental hole, the folder's Bessel
   nulls, a formant that removes H1 completely.
6. **Control surface (sound):** Weight, Grit, Focus, Metal, Settle, Speed, Instability, plus
   Tune, Length, Legato, Glide. This replaces 16 engine-specific parameters, an engine selector
   and an AM switch. **Every control at zero is neutral**: the untouched instrument is the dub
   core, and the extremes are reached by going further on the same knobs.
7. **DRAW changes:** timbre curves should be followed **continuously through a note**, not
   sampled once at trigger time, so held notes can move.
8. Old engines and compatibility code are retired (decision of 2026-12-16). DSP safety tests
   are kept, and new ones are added.

---

## 2. Requirements and evidence

### 2.1 Requirements (user, 2026-12-16)

- Radical simplicity, brutalist interface, a playable instrument, no feature accumulation.
- **One expressive bass instrument, no engine selection.** Inside, more than one technique is
  allowed.
- **Versatility:** the five dub references are **benchmarks, not boundaries**. The instrument
  must reach metallic and percussive FM-like basses, resonant and elastic analogue-like
  basses, aggressive industrial textures, extreme but controllable harmonic transformations,
  and timbral movement through DRAW.
- A parameter is added **only if it introduces a genuinely independent musical dimension**.
  Goal: maximum sonic diversity per control.
- No backward compatibility, no legacy layers. Keep DSP safety tests. The current version stays
  in Git history for comparison.
- Further references (Disciples, Jah Shaka) are deferred. Architecture first.

### 2.2 Benchmarks [Repo, REFERENCE_MEASUREMENTS.txt]

| Reference | H2 | H3 | H4 | H5 | Character |
|---|---|---|---|---|---|
| Iration Steppas — Way Down In A Babylon | −23 | −26 | −35 | −44 | near-sine, detached 8ths |
| Alpha & Omega — Solomon And Sheba | −18 | −38 | – | – | warm legato roll, ~20 cent drift |
| Mixman — From I'Shant Time | −20 | −40 | −49 | – | deep, round |
| Nomadix — What You Know… | −8 | −25 | −35 | – | brightest, E1 pedal |
| TNT Roots — Time And Space… | −4.4 | −30 | −35 | – | very low (B0 31 Hz), long legato |
| **TNT Roots — Salvation** (added 2026-12-16, measured in this session, §2.3) | **−53.9** | **−35.1** | (−52.5) | (−55.1) | near-pure sine, odd-only colour, held quarter notes |

Also from the repo:
- Babylon's accented notes are 15–20 dB brighter at 0.6–2.6 kHz, with exact integer harmonics
  up to 2–3 kHz **[HANDOFF.md]**.
- FM accent fits needed feedback 0.98–0.99, at the end of the range **[HANDOFF.md]**.
- The harmonic shape follows the note pitch: no strong fixed resonance **[HANDOFF.md]**.
- The gaps between harmonics are filled by space in the reference: R4 reverb gave 10.9 dB vs
  10.3 dB **[HANDOFF.md]**.
- Stacked sine + saw layers were "too dead" **[RECENT_CHANGES.txt]**.
- Analog's sub cancelled the fundamental when driven together with the main oscillator
  **[SOUND_PLAN.txt]**.
- DRAW curves are resolved **once per trigger**, at the step's position in the phrase
  **[CURVE_AND_OVERRIDE_SYSTEM.txt §7]**.

### 2.3 Benchmark 6: TNT Roots — "Salvation" [Measured in this session]

Source: a WAV supplied by the user (44.1 kHz, 16-bit, 3:42), measured with the repo's own
`Tools/analysis/rawdub_analysis.py` (`overview`, `kick`, `bass`), the same yardstick as the
other references. Full mix, not stems.

- **Tempo:** 135.6 BPM (kick spacing 442 ms). Overall: 66% of energy below 150 Hz.
- **Tuning:** +11 cents from 12-TET (median pYIN offset, 30–60 s, low-passed at 160 Hz).
- **Line:** D1–C#2 (37–69 Hz), mostly B1, C2 and C#2 in held quarter notes with short gaps.
  The 8-bar line repeats almost unchanged in all three windows measured (30–60 s, 90–120 s,
  150–180 s), the same "parts barely change" pattern as Babylon (SOUND_PLAN reference study).
- **Harmonics H2–H8 (dB re H1), mean of three windows:** −53.9, −35.1, −52.5, −55.1, −55.0,
  −56.0, −49.2. H4 and above sit at the level of other instruments' residue, so treat them as a
  floor, not as bass content.
- **Onset pitch:** across 180 onsets with a stable tail, the median pitch relative to the
  settled pitch is 0.0 to +0.1 semitone at every point from 0 to 180 ms. **No onset bend.**
- **Sustain:** per-16th levels stay within about 1–3 dB across held notes. Flat hold, no
  decay inside a note.
- **Amplitude modulation peaks:** 4.52 Hz (8th) and 2.26 Hz (beat). Solomon And Sheba also
  showed tempo-locked AM **[Repo]**. The cause (articulation, kick masking or deliberate
  tremolo) is **not established**.
- **Kick (context only):** body ~61 Hz, 93% of its energy in 45–70 Hz, very short (−20 dB at
  44 ms).

**Fit to the core [Tested here]** (H2–H5 targets, same method as §4):

| Candidate | Error | Parameters | Model H2 / H3 |
|---|---|---|---|
| Asymmetric tanh | 4.48 dB | k = 0.47, b = 0.02 | −53.9 / −35.1 (exact) |
| Classic tanh + x² | 8.53 dB | drive 0, warmth 0.004 | H3 −23.5 (drive floor too hot) |
| PD knee | 13.23 dB | ~0 | no odd-only setting |
| FM 1:1 | 13.23 dB | ~0 | no odd-only setting |

The whole asymmetric-tanh error comes from H4 and H5, where the reference is at the residue
floor (the model gives −83 and −69 dB).

**Role as a benchmark (decision 2026-12-16 21:54):** Salvation is the reference for
**minimalism, sustained weight and melodic articulation**:
- the purest tone of the six;
- flat sustain on held notes;
- meaning carried by the line and its gaps, not by timbre.

Any change to the instrument must still reach it with every non-core control at zero.

**What it means for the design [Hypothesis]:**
- **Weight needs a true zero.** Salvation sits at |b| ≈ 0.02, the other five at 0.22–0.90.
- **Grit needs fine resolution near zero.** In the near-sine region, H3 moves by tens of dB for
  small changes of k, so the control law must spread the low end (PARAM-DESIGN-001).
- **"Zero is neutral" is confirmed by a real reference:** no bend, no settle, no movement means
  Settle, Metal, Focus and Instability all at 0.
- **Versatility inside one artist:** TNT Roots spans both ends of the Weight axis, from
  Salvation (H2 −53.9) to Time And Space (H2 −4.4), the extremes of the six benchmarks. Weight
  is a real musical dimension, not a fitting artefact.
- **Tempo-locked AM** appears in two benchmarks, but nothing in the control set reproduces it
  continuously. Per-step levels and articulation may already account for it. Check before
  adding anything (E10).

---

## 3. The five architectures (unchanged from v1, condensed)

| | Documented basis | Static fit, H2–H5 | Fundamental when brighter | Verdict as a stand-alone instrument |
|---|---|---|---|---|
| 2-op FM | MOD-FMPM-001, MOD-FB-FM-001 (cross-verified): Bessel sidebands, coincident sidebands cancel, amplitude and index separable | 1.4–5.3 dB (index + feedback) **[Tested]** | 1:1 PM: −11 dB at I = 1.5, **−18 dB at I = 2**, non-monotonic **[Tested]** | Rejected; **its inharmonic side is reused as Metal** |
| Phase distortion | SYN-PD-001, SYN-VPS-001 (source-verified): phase map g, formant ratio 2v−1 at d = 1/2 | 1.6–6.8 dB (knee only) **[Tested]** | Within 1.3 dB, monotonic brightening **[Tested]** | Rejected alone; **its VPS form is reused as Focus** |
| Sub + harmonic layers | SYN-ADD-001; NL-MEMLESS-001 (intermodulation); PSY-GROUP-001 (source-verified: common onset favours fusion) | – | Constant by construction | Layer rejected; **its goal is met by Sub lock**, which keeps a single voice |
| Resonant subtractive | SYN-SUB-001 (cross-verified: a filter cannot restore missing partials); FILT-TPT-001 | 1.7–6.9 dB **[Repo]** | Pitch-dependent | Rejected as core; **fallback technique for Focus** (§6.4) |
| Pitched modal | PHYS-MODAL-001 (cross-verified) | – | – | Rejected for bass: the reference is harmonic, and re-striking adds energy. Stays in percussion |

The full reasoning for each row was in v1 of this document. It is repeated below wherever it
matters for the hybrid.

---

## 4. The core: asymmetric shaped sine

y = tanh(k·(sin φ + b)), DC removed. **[Sheet: NL-MEMLESS-001, cross-verified]**: an
odd-symmetric map gives odd harmonics only, and an offset breaks that parity rule.

| Reference | k | b | Error (dB) |
|---|---|---|---|
| Babylon | 1.12 | −0.22 | 2.06 |
| Solomon | 0.62 | +0.82 | 0.00 (2 targets, 2 params: trivial) |
| Mixman | 0.53 | +0.90 | 0.35 |
| Nomadix | 1.33 | +0.89 | 0.24 |
| TNT | 1.22 | +0.87 | 2.97 |
| TNT — Salvation | 0.47 | +0.02 | 4.48 (all from H4–H5 at the residue floor; H2/H3 exact, §2.3) |

The same test, other candidates (one knob unless stated), H2–H5 RMS dB:

| | Babylon | Solomon | Mixman | Nomadix | TNT |
|---|---|---|---|---|---|
| Current Classic (tanh + x²) | 12.6 | 10.3 | 11.5 | 14.5 | 15.0 |
| PD knee | 4.9 | 2.2 | 1.6 | 3.6 | 6.8 |
| FM 1:1, index | 11.0 | 1.4 | 6.6 | 3.2 | 5.7 |
| FM 1:1, index + feedback (grid) | 3.3 | 1.4 | 4.5 | 2.0 | 5.3 |

- **[Derived]** tanh(k(x − b)) = −tanh(k(−x + b)), and −sin φ = sin(φ + π). So the sign of b
  does not change the magnitude spectrum, and the control is **Weight = |b|**.
- **[Tested here]** Accent as drive ×2 / ×4 / ×8 moves H1 by only −0.6 to +3.3 dB, while the
  0.6–2.6 kHz band rises +35 to +62 dB at ×2. The sub stays put and the top opens.
- **Limitation [Tested here]:** the fitted notes have almost nothing at 0.6–2.6 kHz at rest
  (−92 to −161 dB re H1). H2–H5 targets do not constrain the top. Unsolved until experiment E1.

### 4.1 Grit mechanism: three candidates for E2

Grit is one control. Its internal mechanism is chosen by experiment, and only one ships.

| Option | Mechanism | Evidence so far |
|---|---|---|
| **A — drive** | free drive k of tanh(k(x + b)) | Best static fit (0.0–3.0 dB, §4). Steep: the 0.6–2.6 kHz band rises +35 to +62 dB per doubling of k **[Tested]** |
| **B — PD knee, fixed drive** | VPS/PD knee before the saturator, k fixed | Gentle, monotonic brightening; H1 within 1.3 dB **[Tested, §3]**. Fit worse with k fixed: for k = 1.0, Babylon 2.2, Solomon 3.6, Mixman 9.0, Nomadix 0.9, TNT 3.6 dB **[Tested]** |
| **C — hybrid drive + PD knee** (kept 2026-12-16 22:03) | both before the bias stage; one Grit control follows a designed path through (knee, k) | **Not yet tested.** Option B is a restricted case of C, not a test of it |

- **[Hypothesis] for C:** low Grit uses mainly free drive k, which the round benchmarks need
  (Mixman k = 0.53, Salvation k = 0.47). Higher Grit opens the PD knee, for its gentle,
  fundamental-safe brightening. The path is a mapping, so Grit stays one control and stays
  drawable.
- **Decision rule [Hypothesis]:** choose by
  - fit to both E1 target sets (H2–H40 and ≤ 3 kHz);
  - steepness of the response under the control's mapping curve (PARAM-DESIGN-001);
  - the Salvation and Mixman fits at low Grit;
  - listening (E9).

---

## 5. Expressive limits of the core alone

| Territory | Limit | Evidence |
|---|---|---|
| Metallic, percussive FM-like | **Impossible.** A memoryless map of a periodic signal is periodic with the same period, so every partial is an integer harmonic of f0. It can be percussive (Settle), never metallic. | **[Derived** from NL-MEMLESS-001: y[n] = f(x[n]) with x periodic at P gives y periodic at P] |
| Resonant, elastic analogue-like | **Impossible.** It cannot place a spectral peak. Over a 60 (k) × 31 (b) grid (k 0.3–32, b 0–1.5), the strongest overtone is always H2 (1564 cases) or H3 (296). No harmonic H4–H40 ever rises above all the lower overtones (max −0.8 dB). Without a movable peak there's no resonance and no elastic sweep. | **[Tested here]** |
| Aggressive industrial | **Weak.** Its brightness has a ceiling: tanh tends to a square wave, and the 0.6–2.6 kHz band saturates at about −15 dB re H1 (k = 32). It has no inharmonicity, no noise and no instability. | **[Tested here]** |
| Extreme harmonic transformations | **None beyond the saturation ceiling.** More drive just gives the same square. | **[Tested here]** |
| Movement through DRAW | **Step-quantised.** Curves are sampled once per trigger, so a held TNT B0 or a legato pedal can't change timbre during the note. Movement inside a note comes only from the onset envelope. | **[Repo** CURVE_AND_OVERRIDE_SYSTEM.txt §7] |

**Conclusion:** the core is the right **centre** of the instrument (the dub benchmarks, a
steady sub, a coherent identity) and the wrong **whole**. It needs three dimensions it can't
produce (harmonicity, peak position, energy past saturation), a time model for DRAW, and a way
to protect the sub once destructive techniques are allowed.

---

## 6. Hybrid architecture: one instrument, a few independent dimensions

### 6.1 Design principles [Hypothesis]

1. **A control is a musical dimension, not a technique.** Each control answers one question
   about the sound (how even, how dense, where it peaks, how harmonic, how it moves, how
   stable). Its implementation may change technique along its range, invisibly.
2. **Independence test:** a control is admitted only if no combination of the others can reach
   what it reaches. §6.4 states the dimension each one owns.
3. **Zero is neutral.** At zero every new control disappears from the sound. The defaults sit
   in the dub core, and extreme territory is "further along the same knobs", never a mode.
4. **The sub is a contract, not a control.** The fundamental stays at its target level whatever
   the timbre does (Sub lock, §6.3).
5. **Phase-domain first.** Metal and Focus act on phase before the shaper, so they stay
   oscillator-like (no stateful filter in the timbre path). Sub lock can then be computed
   analytically, and time-varying control is free of filter-stability problems.
   **[Derived:** FILT-TIMEVAR-001 concerns stateful filters; a memoryless or phase map has no
   state to destabilise.**]**

### 6.2 Signal path [Hypothesis, built from Sheet contracts]

```
phase phi  (Tune, pitch part of Settle, Glide, slow Instability)
  |
  +--> Metal:  phase += I(Metal) * sin(2*pi*R(Metal)*phi_m)     [MOD-FMPM-001]
  +--> Focus:  phase  = g_v(phase), vector phaseshaping, d = 1/2  [SYN-VPS-001]
  |            (fast Instability: small random modulation on this upper path only)
  v
  x = -cos(2*pi*phase)
  v
Weight/Grit shaper:  saturate (tanh(k(x+b))) -> fold (sin-type) along Grit's range
                     antialiasing: ADAA and/or oversampling     [NL-ALIAS-001, ADAA-001]
  v
Sub lock:  y += (A_target - a1(params)) * sin(2*pi*phi)        [Derived, Tested here]
  v
DC + sub-audio high-pass (fixed), key-tracked TPT tone guard    [NL-MEMLESS-001, FILT-TPT-001]
  v
amplitude envelope, choke, legato (existing behaviour)
```

One carrier phase, one voice, one output. Metal's modulator is phase-locked to the carrier
ratio. It is a phase input, not a second audible oscillator.

### 6.3 Sub lock [Derived + Tested here]

- **[Derived]** For a map y = F(φ), periodic in φ, the fundamental has two quadrature
  components:
  - a₁ = 2·⟨F(φ)·sin 2πφ⟩
  - b₁ = 2·⟨F(φ)·cos 2πφ⟩
  
  both averaged over one cycle (first Fourier coefficients; DFT conventions per DFT-CONV-001).
  The lock adds (A − a₁)·sin 2πφ − b₁·cos 2πφ, which sets the fundamental to exactly
  A·sin 2πφ in amplitude **and** phase. Adding one sinusoid at f0 changes no other bin.
- **Correction (2026-12-16 21:54):** the earlier version corrected a₁ only. That is exact only
  when F has the half-wave symmetry of tanh(k(sin φ + b)), where b₁ = 0. Focus (VPS, which
  builds on −cos), Metal (a phase offset between modulator and carrier) and any phase change
  give b₁ ≠ 0. A sine-only lock would then leave a quadrature residue: the fundamental's
  level and phase would still move.
- **[Tested here, 2026-12-16]** Signal: VPS(v) → tanh(1.2·(x + 0.5)), target A = 1.
  | v | a₁ | b₁ | Sine-only lock | Quadrature lock |
  |---|---|---|---|---|
  | 0.5 | 0.000 | −0.773 | \|H1\| 1.264 (+2.0 dB), phase off by 37.7° | 1.000, phase exact |
  | 1.5 | −0.031 | −0.387 | 1.072 (+0.6 dB), off by 21.1° | 1.000, exact |
  | 2.5 | −0.002 | 0.000 | 1.000, exact | 1.000, exact |
  
  The sine-only lock is wrong even with Focus at its neutral setting. The lock must correct
  both components, and the carrier phase reference (sin vs −cos) must be fixed in one place.
- **[Tested here, sine component only]** Folder at its H1 null (sin(3.83·x), H1 −57 dB), folder at g = 6 (H1 −5 dB)
  and asymmetric tanh at k = 8, b = 0.9 (H1 −6 dB): after the lock, H1 = 0.00 dB in all three,
  and the largest change in H2–H199 is 2.2·10⁻¹⁶.
- **Why it's the enabler:** FM's fundamental hole (−18 dB), the folder's Bessel nulls
  (H1 = 2·J₁(g), which crosses zero at g ≈ 3.83: measured −0.132 at g = 4 vs 2·J₁(4) = −0.132)
  and VPS's complete H1 removal at v ≥ 2.5 (−240 dB) all stop being sub problems.
- **Implementation options (open, E6):**
  - (a) A precomputed table of (a₁, b₁) over (Weight, Grit, Focus), interpolated per sample.
    Exact for the harmonic part in steady state, no latency.
  - (b) A running single-bin correlation over the previous cycle. Generic, but one cycle late
    (32 ms at B0), so wrong during fast onsets. **(a) is preferred.**
- **Limits:**
  - With Metal at an **inharmonic** ratio, the shaped output is no longer periodic at f0, so the
    table is only approximate. The proposal bounds Metal's index so the carrier stays above
    about −3 dB before the shaper: J₀(1.0) = −2.3 dB, J₀(1.5) = −5.8 dB, J₀(2.4) = −52 dB
    **[Derived** from MOD-FMPM-001 Bessel weights when no sidebands coincide**]**. Pending E6.
  - The lock fixes **amplitude**, not pitch stability. That's why fast Instability stays off the
    carrier (§6.4).
  - **Dynamic modulation:** the table is exact only when parameters are steady. Under
    continuous DRAW, Settle, accent and fast attacks, the coefficients change within a cycle,
    so the lock is quasi-static and its error must be measured (E6).
  - **Peak headroom:** restoring the fundamental under a folded or formant-heavy waveform can
    raise the peak and the crest factor, because the added sine doesn't stay in phase with the
    waveform's peaks. Headroom before the limiter must be measured over the whole control
    space (E6).
  - Whether a locked sine under a heavily folded spectrum **fuses** perceptually is a listening
    question (PSY-GROUP-001: common onset and harmonicity favour fusion, but outcomes are
    hypotheses). It shares phase and onset with the timbre, unlike the failed Foundation layer.

### 6.4 The controls

| Control | Musical dimension it owns | Inside (technique along the range) | Zero = | Evidence | Why no other control can do it |
|---|---|---|---|---|---|
| **Weight** | Symmetry: even ↔ odd ("octave weight") | bias b of the shaper | odd only | Tested (benchmark fits) | Only the bias breaks parity |
| **Grit** | Harmonic energy / density | tanh drive → transition → sine-type folding | near-sine | Tested: grit band rises monotonically past the tanh ceiling, up to +25 dB above H1 at fold g = 32 | Only the shaper adds energy; Focus moves it, it doesn't add it |
| **Focus** | Where the energy peaks, as a ratio of the note | VPS phase map at d = 1/2, peak at (2v − 1)·f0 | off (v = 1/2, plain sine) | Sheet SYN-VPS-001 (source-verified); Tested: strongest harmonic H2, H4, H6, H10 at v = 1.5, 2.5, 3.5, 5.5 | The core can't place a peak (§5) |
| **Metal** | Harmonicity: harmonic → inharmonic | phase modulation at ratio R with index I, following one designed path: I rises from 0, then R leaves the harmonic grid | harmonic | Sheet MOD-FMPM-001; Tested: R = 1.41, I = 1 through the shaper → 86 partials below 2 kHz, 74 off the harmonic grid | Everything else is memoryless on a periodic phase, so strictly harmonic (§5) |
| **Settle** | How each note travels (signed) | + : the note starts further out on the timbre map (Grit, Focus, Metal index, a small pitch drop) and returns to the knob values. − : it starts inside and opens | static | Repo: pitch + filter onset confirmed by listening (0.3–0.8 semitone) | Static controls can't move within a note |
| **Speed** | How fast the note travels | time constant shared by all Settle motion | (default ~100 ms) | Repo: decay proven an independent axis (BASS_DUB_PRESSURE §6) | Settle owns depth, Speed owns time. **Candidate to drop** if E4 shows one fixed time is enough |
| **Instability** | Stability of the tone | low: slow pitch wander of the whole voice (today's Drift, the Solomon beating). High: fast random phase modulation on the **upper path only** (rasp, grain, noise-like bands), the carrier stays clean | stable | Repo (Drift); Hypothesis for the fast range | The only source of non-deterministic, noise-like texture |
| Tune, Length, Legato, Glide | Note, hold, connection, portamento | as now | – | Repo | – |

**Accent** is not a control: an accented note gets a fixed push of Grit, and optionally of
Settle depth. **Grit stays independently drawable** (decision 2026-12-16 21:54): a drawn Grit
curve sets each note's resting Grit (continuously, §6.5), and Accent adds its push on top.
Phrase-level grit gestures don't depend on accents, and accents still work without a curve. This keeps the measured behaviour (sub steady, top opens) **[Tested, §4]**.

**Not added, and why:**
- A second audible oscillator, unison, detune or stereo: they fail the independence test, and
  repo history shows lost cohesion.
- A user filter (cutoff and resonance): Grit plus Focus cover brightness and peak position, so
  a filter would duplicate both.
- Noise source: the fast range of Instability covers rasp. Re-examine after E5.
- Machine stage (bits and crush) on bass: it would be an independent dimension (digital
  resolution, aliasing on a grid unrelated to the pitch). It already exists as a shared block
  in the repo (SOUND_PLAN Phase 3). **Deferred:** only if E5 shows that the Metal × Grit ×
  Instability corners don't reach "industrial".
- LFOs and a modulation matrix: DRAW plus Settle cover movement (§6.5).

### 6.5 Time model: knobs, Settle, Accent, DRAW [Hypothesis]

One rule for everything that moves:

- **The knobs** (Weight, Grit, Focus, Metal, Instability) set each note's **resting point** on
  the timbre map.
- **DRAW** moves that resting point **over the phrase**.
- **Settle and Speed** move each note **relative to** its resting point, over the note's life.
- **Accent** pushes one note **further out**.

**DRAW change (approved, 2026-12-16 21:54, a major musical requirement):** for the five timbre
dimensions, evaluate the curve **continuously**, not once at trigger. The result must **not
depend on buffer size**: curves are evaluated on a fixed control grid tied to sample time, not
per audio block. See `GLOBAL_ARCHITECTURE_REVIEW.md` D5. A held B0 or a legato pedal can then open, fold or
go metallic during the note. Settle, Speed, Length, Tune and Glide stay per-note, because they
describe a note, not a phrase.

- **[Derived]** The timbre path is phase maps plus a memoryless shaper. Changing their
  parameters every block creates no filter-state instability (FILT-TIMEVAR-001 does not apply
  to stateless maps).
- Zipper noise still needs smoothing **[PARAM-DESIGN-001]**.
- ADAA's quotient assumes a fixed map between consecutive samples. Its behaviour under a
  per-sample-changing map is **not covered by the Sheet → pending**. Oversampling is the safe
  fallback.

### 6.6 Coverage of the requested territories [Hypothesis unless marked]

| Territory | How it's reached | Confidence |
|---|---|---|
| UK dub benchmarks | Weight + Grit, Settle small, others at 0 | High (Tested fits) |
| Metallic, percussive FM-like | Metal (inharmonic) + Settle + (Decaying index = DX-style percussive attack) | Medium: partials tested; percussive behaviour untested |
| Resonant, elastic analogue-like | Focus + Settle (peak sweeps down over Speed) + Grit | **Medium-low:** VPS gives a hard-sync / CZ-resonance-like formant, not a ladder filter's peak and skirt. Fallback: same Focus meaning, implemented as a key-tracked TPT resonant lowpass. Needs a lock-compatible design (E3) |
| Aggressive industrial | Grit in its fold range × Metal × fast Instability | Medium: inharmonic density tested. **Sub-audio products appear** (partials at 2, 7.5, 9.5 Hz with R = 1.41 and bias) → a fixed sub-audio high-pass is required. Machine stage deferred |
| Extreme but controllable transformations | Grit's fold range (monotonic in energy, sub-locked) × Focus × Weight | Medium-high: energy monotonicity and lock tested. Individual harmonics ripple (Bessel), which is the folder's character |
| Movement through DRAW | Continuous curves on five timbre dimensions + Settle | Design-level; needs E7 |

### 6.7 Risks and open questions

1. **Upper harmonics of the benchmarks** are still unconstrained (§4). E1.
2. **Focus technique** (VPS vs TPT resonant lowpass): character, Sub-lock compatibility,
   independence from Grit. E3.
3. **Metal's path** through (R, I): which ratios, and in which order? Half-integer ratios
   change the perceived period (R = 3.5 created a partial at f0/2, 20.5 Hz)
   **[Tested; Sheet MOD-FMPM-001: common fundamental f0 = f_c/N₁]**. The path should avoid them
   or use them on purpose.
4. **Aliasing worst case:** fold + Metal + Focus at high notes and high Grit. Oversampling factor
   from a measured budget **[NL-ALIAS-001]**. The Sheet's tanh ADAA fixture
   (`POLYLANE_ADAA_TANH_FIXTURE_V1.json`) covers the saturation range only. Fold antiderivative:
   ∫sin(gx)dx = −cos(gx)/g **[Derived]**.
5. **Sub-audio and DC:** bias, Metal and fold create sub-audio and DC components that move with
   accent and Settle. A fixed high-pass must pass B0 (31 Hz) cleanly. E5.
6. **Perceptual independence** of the seven controls is a hypothesis
   **[PSY-GROUP-001: descriptors are not complete perceptual coordinates]**. E8.
7. **Gaps between harmonics** belong to space (reverb), not to the bass **[Repo]**.

---

## 7. Retirement plan (decision of 2026-12-16: no backward compatibility)

Tag the last pre-change commit (e.g. `bass-engines-final`) for A/B comparison.

**Retire:**
- `BassEngine` (Classic, Analog, PD, FM), the Engine row, the five engine presets.
- AM mode (`useAMMode`, `amRatio`, `amDepth`, `amMakeupGain`).
- Parameters: Drive, Cutoff, Resonance, AmDepth, PitchEnvAmount, PitchEnvDecay,
  FilterEnvAmount, FilterEnvDecay, DriveTransientAmount, Warmth, Color, ColorEnv, ColorDecay,
  Sub, Ratio, Feedback, and their `BassVoicingOverrides` fields. Drift becomes Instability.
- Legacy-load tests ("legacy bass loads as Classic", "legacy bass Warmth = 0.12") and any bass
  migration code in ProjectIO.
- The append-only ordering constraint on `BassParamID` (it existed only for saved projects).
  Renumber once.
- The Chamberlin SVF in the bass path: replaced by a TPT tone guard.

**Keep (DSP safety):**
- `RawDubRegressions` and `RawDubBaseline` from `phase0/safety-net` (merged in stage 0 of
  `IMPLEMENTATION_PLAN.md`). The bass cases in `RawDubRegressions` are rewritten for the new
  voice. Golden renders are re-recorded when the bass sound intentionally changes.
- Legato section of `testBassEngines`: "legato: no dip at the note change", "no legato: choke
  dips at the note change". Rewritten against the new voice, same assertions.
- The choke (8 ms raised-cosine release before a new note, no crossfade), non-finite state
  self-heal, the DubDelay loop-gain test, every non-bass test.

**Add:**
- Finite output and bounded peak over a sweep of all seven controls × accent × pitch (B0–G2).
- Sub lock: fundamental magnitude **and phase** within tolerance across Weight, Grit and Focus,
  with Metal at its index bound, under continuous DRAW ramps and fast attacks (E6 conditions).
- Peak headroom: worst-case peak before the limiter stays under a declared ceiling over the
  full control grid.
- Continuous DRAW: identical output (within a declared tolerance) at block sizes 1, 32, 64, 511
  and 2048.
- DC and sub-audio energy after the high-pass, below declared limits. Onset DC-step size.
- Alias floor at the worst-case corner vs a high-rate reference **[NL-ALIAS-001]**.
- ADAA tanh against the Sheet fixture. ADAA fold against a high-rate reference.
- Continuous DRAW: no zipper above a declared level, block-size and sample-rate invariance,
  reset determinism.

---

## 8. Experiments (offline, no implementation)

- **E1 — Upper band targets.** From the Babylon stems (`bass` + `other`), plus Salvation and the
  other benchmarks where stems exist, measure normal and accented notes two ways:
  - **by harmonic number**, H2–H40;
  - **up to a common frequency ceiling of at least 3 kHz.**
  
  The two views differ for low notes: H40 is 1.24 kHz at B0 (31 Hz) but 2.62 kHz at 65 Hz, so a
  3 kHz ceiling means H97 at B0 and H46 at 65 Hz. The frequency view captures the accent grit
  measured at 0.6–2.6 kHz whatever the pitch. Report the residue floor per band (other
  instruments, stem leakage) so floor-level harmonics aren't fitted as bass content.
- **E2 — Grit refit.** Fit Weight/Grit against both target sets (H2–H40 and ≤ 3 kHz), with
  accent as one shared Grit push. Three candidates compared on both: Option A (drive),
  Option B (PD knee, fixed drive) and Option C (hybrid drive + PD knee, one Grit path).
  Salvation must still fit with every non-core control at zero.
- **E3 — Focus.** VPS vs TPT resonant lowpass for "elastic". Sub-lock compatibility, and
  independence from Grit (does moving Focus change grit-band energy, and how much?).
- **E4 — Settle and Speed.** Signed Settle over the whole map. Is one fixed time enough? If so,
  drop Speed.
- **E5 — Industrial corner.** Metal × fold × fast Instability: sub-audio high-pass at B0, and a
  listening check of whether "industrial" is reached without a Machine stage.
- **E6 — Sub lock** (scope set 2026-12-16 21:54). Measure the fundamental's magnitude and phase
  error with both quadrature components (a₁, b₁) corrected, against a sine-only lock, under:
  - **dynamic modulation:** continuous DRAW ramps on Weight, Grit and Focus at increasing
    rates, up to the fastest curve slope the UI allows;
  - **inharmonicity:** Metal across its path, including the ratios that create sub-harmonics
    (R = 3.5);
  - **phase changes:** Focus (VPS), a Metal modulator phase offset, Glide, Instability;
  - **fast attacks:** Settle at its fastest Speed, accent onsets, legato retriggers, the 8 ms
    choke;
  - **peak headroom:** peak and crest factor before the limiter, with and without the lock, over
    a grid of the whole control space × accent × pitch (B0–G2). Report the worst case and where
    it occurs.
  
  Also: table resolution (a) vs one-cycle-late correlation (b), and fusion by ear. Pass
  criteria to be fixed before running (e.g. |ΔH1| and phase error limits per condition).
- **E7 — Continuous DRAW.** Offline render of a held B0 and a legato pedal with drawn Grit and
  Focus curves. Zipper and alias check.
- **E8 — Independence.** For each control: descriptor change (centroid, odd/even ratio,
  inharmonicity, peak position) when moved alone, plus listening. Merge any two controls that
  move the same descriptor.
- **E10 — Tempo-locked amplitude.** In Salvation and Solomon And Sheba: separate articulation
  (gaps, per-step levels) from continuous AM, by comparing the per-16th envelope with a
  render of the same line using RawDub's step levels. Add nothing unless a residual remains.
- **E9 — Listening map.** A short offline gallery: the six benchmarks, then one corner per
  territory in §6.6, rendered on the Babylon loop and a held B0. User verdict before any code.

---

## 9. Decisions recorded

| Time | Decision |
|---|---|
| 2026-12-16 17:53 | Backward compatibility is not a requirement. Old projects may break or sound different. |
| 2026-12-16 17:53 | Retire the old bass engines if the new architecture makes them redundant. No legacy code, compatibility layers, migrations or obsolete parameters. |
| 2026-12-16 17:53 | Keep DSP safety tests. Keep the current version accessible in Git history. |
| 2026-12-16 17:53 | One expressive bass instrument, no engine selection. Additional references deferred. |
| 2026-12-16 18:01 | Versatility: the dub references are benchmarks, not boundaries. Contemporary, extreme and experimental territory is in scope. |
| 2026-12-16 18:01 | One user-facing instrument may use several internal techniques. |
| 2026-12-16 18:01 | Add a parameter only for a genuinely independent musical dimension. Goal: maximum sonic diversity per control. |
| 2026-12-16 18:12 | TNT Roots — "Salvation" added as benchmark 6 (measured in this session, §2.3). |
| 2026-12-16 21:54 | Hybrid single-instrument architecture approved **for offline prototyping**. No production implementation. |
| 2026-12-16 21:54 | Weight, Grit, Focus, Metal, Settle, Speed, Instability: promising candidates, to be confirmed by E1–E10. |
| 2026-12-16 21:54 (corrected 22:03) | Dynamic Sub lock **approved for testing, not yet validated**. E6 tests it under dynamic modulation, inharmonicity, phase changes and fast attacks, correcting both quadrature components of H1 and measuring peak headroom. Only the steady-state, sine-component lock and the steady-state quadrature lock on VPS have been tested so far (§6.3). |
| 2026-12-16 22:03 | E2 keeps a third Grit candidate: Option C, a hybrid of drive and phase distortion (§4.1). |
| 2026-12-16 21:54 | E1/E2 analyse H2–H40 **and** a common frequency ceiling of at least 3 kHz. |
| 2026-12-16 21:54 | Grit stays independently drawable; accent adds on top. |
| 2026-12-16 21:54 | Continuous DRAW is a major requirement and must not depend on buffer size (global D5). |
| 2026-12-16 21:54 | TNT Roots — Salvation is the benchmark for minimalism, sustained weight and melodic articulation. |
| 2026-12-16 21:54 | Goal unchanged: maximum musical versatility with minimum interface complexity. |
| 2026-12-16 | No production implementation yet. |

**Open:** Focus technique; Metal path; whether Speed survives; Machine stage on bass; Sub-lock
implementation; whether the fixed 3 ms attack and 100 ms release fold into Settle and Length.

---

## 10. What changes from the July 2026 position

`BASS_DUB_PRESSURE_ANALYSIS.txt` §4 listed FM operators, extra oscillators, PWM, wavetables,
LFO wobble and stereo widening as "not this instrument".

This proposal **reconsiders one item knowingly**: phase modulation returns inside **Metal**.
It comes back as a phase input under one control, with the sub locked, not as a user-facing
operator graph.

The others stay out:
- Extra audible oscillators, PWM, wavetables and stereo: no independent dimension that the
  seven controls lack.
- LFO wobble: replaced by DRAW and Settle, which are tied to the phrase and the note rather
  than to a free-running rate.

The July principle "richness from nonlinear behaviour and transient dynamics, not oscillator
complexity" still describes the core. The hybrid extends it with phase-domain behaviour, not
with more oscillators.

---

## 11. Method of the tests (reproducible)

Common settings:
- fs = 44100 Hz. One-cycle tests use a period of N = 674 samples (f0 = 65.43 Hz, integer period,
  so each DFT bin is an exact harmonic).
- Harmonics: |rfft| of one cycle after removing its mean, amplitude-normalised (unit sine = 1).
- Benchmark error: as `Tools/analysis/fit_bass.py`, the RMS of max(h, −60) − max(target, −60).

Individual tests:
1. **Benchmark fits** (§4): `scipy.optimize.differential_evolution`, seed 1, tol 1e-7,
   maxiter 300. FM with feedback uses the engine's own recursion
   (mod = sin(2πφ + 1.5·fb·mod[n−1]), x = sin(2πφ + 6·color·mod)), 30 cycles to settle, last
   cycle kept, 21 × 11 grid.
2. **Accent** (§4): fitted (k, b), drive ×2/4/8 or input +3…+12 dB. Grit band = H10–H39
   (0.6–2.6 kHz at 65.43 Hz).
3. **Peak test** (§5): grid k ∈ [0.3, 32] × 60, b ∈ [0, 1.5] × 31. Strongest of H2–H40; and
   the maximum over n = 4…40 of 20·log₁₀(Hn / max(H2…Hn−1)).
4. **Brightness ceiling and folding** (§5, §6.4): tanh(g·sin φ) vs sin(g·sin φ),
   g ∈ {0.5…32}. a₁ compared with 2·J₁(g).
5. **Sub lock** (§6.3): y + (1 − a₁)·sin φ, a₁ = 2·mean(y·sin φ). H1 and max |ΔH2–H199|.
6. **Metal** (§6.4): 2 s at fs, f0 = 41.2 Hz (E1),
   x = sin(2πf0t + 1.0·sin(2πR·f0t)), y = tanh(2(x + 0.5)), Hann window. Local maxima below
   2 kHz within 60 dB of the band maximum; "off grid" means more than 0.05 harmonic from an
   integer multiple of f0.
7. **Focus** (§6.4): VPS with d = 1/2, g(φ) = vφ/d for φ ≤ d, else v + (1 − v)(φ − d)/(1 − d),
   y = −cos(2πg).

Limits: no envelopes in the spectral tests, no aliasing model at fs (the one-cycle DFT folds
above H337), no filters, no noise. These results support design choices, not production
parameters.

Core of the benchmark fit (Python):

```python
import numpy as np
from scipy.optimize import differential_evolution
N = 674; phase = np.arange(N) / N; s = np.sin(2*np.pi*phase)
def harm_db(c, n):
    X = np.abs(np.fft.rfft(c - c.mean()))[1:n+1]
    return 20*np.log10(np.maximum(X, 1e-12) / X[0])
def err(c, t):
    h = harm_db(c, len(t)+1)[1:]
    return np.sqrt(np.mean((np.maximum(h, -60) - np.maximum(np.array(t), -60))**2))
asym = lambda p, a=1.0: np.tanh(p[0]*(a*s + p[1]))
targets = {'Babylon': [-23,-26,-35,-44], 'Solomon': [-18,-38], 'Mixman': [-20,-40,-49],
           'Nomadix': [-8,-25,-35], 'TNT': [-4.4,-30,-35]}
for r, t in targets.items():
    res = differential_evolution(lambda p: err(asym(p), t), [(0.3,12), (-1.5,1.5)],
                                 seed=1, tol=1e-7, maxiter=300)
    print(r, round(res.fun, 2), res.x)

# Sub lock, both quadrature components (the test above used the sine part only)
c = np.cos(2*np.pi*phase)
y = np.sin(3.83 * s)                    # folder at its H1 null
a1 = 2 * np.mean(y * s)                 # sine component
b1 = 2 * np.mean(y * c)                 # cosine component (0 here by symmetry, not in general)
locked = y + (1.0 - a1) * s - b1 * c    # H1 = 1.0 * sin, H2.. unchanged
```

---

## 12. Sheet claims used

| Claim | Section | State |
|---|---|---|
| MOD-FMPM-001 | §4.2 | cross-verified |
| MOD-FB-FM-001 | §4.2.1 | cross-verified |
| SYN-PD-001 | §4.4 | source-verified |
| SYN-VPS-001 | §4.4 | source-verified |
| NL-MEMLESS-001 | §5.1 | cross-verified |
| NL-ALIAS-001 | §5.3 | cross-verified |
| ADAA-001 | §5.3 | source-verified |
| FILT-TPT-001 | §6.5 | cross-verified |
| FILT-TIMEVAR-001 | §6.7 | cross-verified |
| SYN-SUB-001 | §11.1 | cross-verified |
| PHYS-MODAL-001 | §12.2 | cross-verified |
| PSY-GROUP-001 | §18.5 | source-verified |
| DFT-CONV-001, PARAM-DESIGN-001 | §9.1, §16.1 | used for convention and smoothing requirements only |

The Sheet does **not** cover: bass timbre targets, genre conventions, a "sub lock" construction
(derived here from the Fourier coefficient), ADAA under a per-sample-changing map, or how the
proposed controls are perceived. Those parts are labelled Derived, Repo or Hypothesis above.
