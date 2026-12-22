# Bass V3 step 1: Tone (design in the lab, 2026-12-22; nothing in production changed)

Approved by the listener: Tone first; default Open. This note is the design; implementation in production needs a separate go-ahead.

## What Tone is
One continuous slider on the A path: a 4th-order low-pass after the Sub Lock and the 25 Hz compensation, before the envelope and gains (same place as the lab's `lp_post_hz`, which produced the "superbe" sounds of tests 38-40). It is a brightness control: tests 38-42 show it changes the openness and not the nature of the sound.
- **Taper:** normalised slider u in [0, 1]; fc = 80 Hz * (12800 / 80)^(u / 0.98) for u < 0.98; **u >= 0.98 is Open = the filter is not in the signal path** (today's sound, bit-exact). So 130 Hz (L130 anchor) is u = 0.094, 190.9 Hz (R1) 0.168, 400 Hz 0.311, 800 Hz 0.445, 1.6 kHz 0.578, 3.2 kHz 0.712, 6.4 kHz 0.846, 12.8 kHz 0.980 (the last filtered position is just below 0.98).
- **Default Open (u = 1).** Old projects therefore sound exactly as before.
- **Resolution and display (listener's requirements, 2026-12-22):** fine resolution in the 100-250 Hz region (100 Hz is u = 0.043, 250 Hz is u = 0.220: 18 % of the travel), **continuous** (no step: slider interval 0, see `RAWDUB_PARAMETER_CONTROL_CONVENTION.md`), which satisfies and exceeds the requested 0.001 step; the figures below are the resolution of a 0.0005 / 0.001 move, Shift-drag precision, display and entry in **Hz, never the normalised value**. Per step: 0.001 = 0.52 % (9.0 cents): 0.52 Hz at 100 Hz, 0.67 Hz at 130, 0.99 Hz at 190.9, 1.3 Hz at 250; **0.0005 = 0.26 % (4.5 cents)**: 0.26 / 0.34 / 0.49 / 0.65 Hz; 0.0002 = 0.10 % (1.8 cents). A step of 0.0005 is far below any audible difference of a 4th-order cutoff and keeps Shift-drag meaningful. The log taper already gives constant relative resolution; no extra warping of the 100-250 Hz zone is needed.
- **No pitch tracking** (test 39: the tracking variant was "timide").

## Filter structure (decided by measurement, `Tools/analysis/arch_tone_design.py`, `arch_tone_lab_check.py`)
- **TPT (Zavalishin) state-variable pair**, two sections with 1/Q = 1.8478 and 0.7654 (4th-order Butterworth), coefficient g = tan(pi fc / fs) recomputed once per 32-sample tick (both sections share it). Same transfer function as the lab biquads: static agreement with the biquad pair is better than -140 dB re peak at 90 Hz - 3.2 kHz, and the L130 anchor through Tone differs from the frozen anchor by -158.7 dB re peak (inside the -120 dB gate).
- **Why not the biquad pair** (Direct form II transposed, per-tick coefficients, as `lp_post_hz` and `Biquad` in BassV2Dsp.h): on a large downward step (6.4 kHz -> 130 Hz) it produced a +14 dB peak versus the ideal per-sample update; the TPT pair stayed 0.7 dB (peak -4.4 dB equal to the static 130 Hz result in the lab path, no HF burst: -116 dB above 2.5 kHz after the change).
- **Open switch:** the filter at 12.8 kHz is not transparent on content-rich sounds (Wreck: -7.7 dB re RMS, mostly HF phase), so a hard bypass would click. A 5 ms linear crossfade (filtered <-> dry) is used when u crosses 0.98; measured largest sample-to-sample jump around the crossfade equals the open sound's own (-4.5 dB re peak). In the lab the filter always runs; in production it may be skipped while Open if it is primed (about 30 ms of input) before a crossfade starts.
- **Moving Tone:** a lane or per-note override step is rendered without extra artefacts (tested 6.4k -> 130, 130 -> 6.4k, 130 -> Open, Open -> 130). Live knob: through the existing 5 ms one-pole smoother (`contKnob`) in the u domain.
- **Cost:** two `tan`-free updates per tick (one `tan`, a few flops) + two TPT sections per sample while filtered: negligible.
- **Extremes:** u = 0, 0.5, 0.979, 0.98, 1: finite, no NaN.

## Lab implementation (done, untracked like the rest of the lab)
`Tools/RawDubBassLab.cpp` (copy before Tone in the scratch area; after: `docs/architecture/anchors/lab_snapshot/Tools__RawDubBassLab_with_tone.cpp`), binary `build/lab/RawDubBassLab_tone` built with `clang++ -O2 -std=c++17 -I Tools Tools/RawDubBassLab.cpp -o build/lab/RawDubBassLab_tone`. Globals: `tone` (u), `tone_to`, `tone_t0`, `tone_dur`, `tone_smooth_ms`. Absent = no Tone. The original binary (`RawDubBassLab`) is untouched so the six anchors still check bit-exact: `arch_anchor.py check`.

## Production plan (for a later go-ahead; files checked on 2026-12-22)
1. `Source/ParamID.h`: append `Tone` to `BassParamID` after `AccentDecay` (16 -> 17 of the 24-parameter cap); `Source/ParamInfo.h`: `kBassParams` row `contRow ("Tone", 0.0f, 1.0f)`; `BassVoice::defaultOf (Tone)` = **1.0** (the generic default of the others is 0.0).
2. `Source/BassV2Mapping.h`: `toneHz (u)` and `kToneOpen = 0.98` beside the other slider maps (frozen once a project format ships, as the file says). A small generic header for the TPT low-pass pair, independent of the bass (so Lead, drums, skank can reuse it later; no bass logic inside).
3. `Source/BassVoice.*`: one filter instance + crossfade state; per tick `contKnob (Tone)` (lane > per-note value > smoothed knob) sets g; applied to the voice output before the envelope and gains. Reset at note start only if the filter is Open.
4. UI: slider in the Bass panel (`MainComponent.cpp` list at the Bass timbre sliders and the lane list that already enumerates the six continuous rows); Tone becomes the seventh continuous row, so the control-grid lane count and the lane editor row list need one more entry (to be checked when implementing; first version could ship Tone as knob + per-note override and lane later).
5. Project format: **no version change**, but loading must give Tone = 1.0 when the key is absent. `ProjectIO.cpp` reads missing params with the CURRENT live value (`getProperty (name, p->load())`), so an old project loaded after a session where Tone was closed would keep the filter on: the loader must reset the Bass to defaults first or special-case Tone (to verify and cover by a test).
6. Presets: unchanged (Tone Open); new "colour" presets (e.g. Round dark at u 0.094) added with the listener's approval.

## Tests and gates
- Production Open path bit-exact with the current build: RawDubBassParity renders of the existing gallery/versatility projects and the goldens unchanged (Tone = default must not alter a single sample).
- Tone vs lab: production render at several u (0.094, 0.168, 0.446, 0.846, 0.979) against `RawDubBassLab_tone` within the anchor tolerances; L130 and R1 anchors reproduced through Tone (signature gate, ideally bit-near).
- Open crossfade, moving Tone (step/sweep) and extremes as in `arch_tone_lab_check.py`; project round trip old -> new -> old; lane/override behaviour if Tone becomes a lane.
- The six historical anchors stay the regression gate throughout (`Tools/analysis/arch_anchor.py check` after any lab change).

## UI requirements for Tone (listener, 2026-12-22)
- Native `Slider`, interval 0 (continuous), Shift velocity-mode drag (`setVelocityModeParameters`, native), double-click exact entry (existing `ValueBoxSlider` logic); the convention, the list of what is native and the short list of what needs custom code are in `docs/architecture/RAWDUB_PARAMETER_CONTROL_CONVENTION.md`. Acceptance: a slow Shift-drag moves Tone in steps no larger than 0.0005 in u in the 100-250 Hz zone.
- **Hz display and entry:** the slider's text functions show `toneHz (u)` ("130 Hz", "190 Hz", "1.6 kHz", "12.8 kHz") and **"Open"** for u >= 0.98; typing accepts "130", "130 Hz", "1.6k", "open" (stored as the equivalent u). The same text functions are used wherever the value is shown: slider value box, curve/lane editor (`CurveLaneEditor.h`), per-note override display, tooltips. The normalised number is never shown to the user; the project stores the normalised u.
- Hz rounding in the display: 0.1 Hz resolution below 1 kHz (so that the 0.26-0.65 Hz steps are visible between 100 and 250 Hz), three significant digits above.
- Test: a Tone step in the 100-250 Hz zone changes the displayed Hz by the expected amount and a typed 130 Hz comes back as 130 Hz.

## Accents
**Tone is independent of accents** (listener, 2026-12-22): no accent amount pushes Tone; the accent code (`AccentMetalFold`, `AccentFocus`, `AccentDecay`, the Grit push) is not touched and Tone is not part of the pushed rows. May be revisited later.

## Open questions for the listener
- Top of the range (12.8 kHz) and the 0.98 Open threshold: fine as is, or Open exactly at the end of the slider with a detent?
