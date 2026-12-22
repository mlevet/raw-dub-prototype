# RawDub parameter-control convention (small, 2026-12-22; first user: Bass Tone)

Scope: a convention for NEW parameter controls, starting with Tone. No refactor of the existing rows, no change of the graphical language (same `Slider::LinearHorizontal`, same text box on the right, same look and feel). Verified against JUCE's own source in `DDD1BassTranslator/JUCE/modules/juce_gui_basics/widgets/juce_Slider.{h,cpp}` and `juce_core/maths/juce_NormalisableRange.h`.

## Four layers, kept apart
| Layer | What it is | Where it lives | Rule |
|---|---|---|---|
| **Stored / automation value** | what the atomics, the project JSON, curves, lanes and per-note overrides hold | `std::atomic<float>` of the voice; curve/lane editors work on 0..1 of the row range | for timbre parameters a **normalised u in [0,1], continuous** (the existing "normalised slider" rows already work this way: Weight, Grit, Fold, Focus, Metal, Instability); never rounded to a UI step |
| **Physical value** | Hz, ms, dB... | **one pair of pure functions per parameter** next to the DSP maps (`BassV2Mapping.h` for the bass): `toneHz (u)`, `toneU (hz)` | the DSP and the UI call the same functions; nothing else converts |
| **Display formatting** | the text the user reads and types | `Slider::textFromValueFunction` / `valueFromTextFunction` (native hooks, which feed the value box, double-click entry, popup display and the accessibility value interface) | unit and precision rule defined once per parameter, as two pure lambdas; the normalised number is never shown |
| **Mouse / keyboard interaction** | how the slider moves | native `Slider` | see below |

## Interaction rules (all native)
- `setRange (0, 1, 0)`: **interval 0 = continuous**. JUCE then does no quantisation (`NormalisableRange::snapToLegalValue` is a no-op without an interval); the display rounds the text only. Quantise (interval > 0) only for genuinely discrete parameters (semitones, counts). The old convention "step 0.002/0.01" is an interval; Tone does not use one.
- **Precision drag:** `setVelocityModeParameters (1.0, 1, 0.0, true, juce::ModifierKeys::shiftModifier)` (native; the existing code already does this for rows with step < 0.005, selected by a heuristic; for new rows the spec carries an explicit flag). JUCE's default swap modifier is ctrl/alt/cmd; we pass Shift as in the existing rows.
- **Exact entry:** double-click on the value box opens the native text editor (the existing `ValueBoxSlider::showTextBox` logic, unchanged); the text is parsed by `valueFromTextFunction`.
- **Keyboard:** native arrow keys move by `interval` or, with interval 0, by 1 % of the range (JUCE's `getStepSize`): for Tone that is 0.01 in u = 5.2 % of the frequency, coarse but usable; precision comes from Shift-drag and typed entry. A finer keyboard step would need a custom `keyPressed` or an interval: not done.
- **Mouse wheel:** stays disabled (`setScrollWheelEnabled (false)`: the page scrolls under the mouse, existing rule).
- **Proportion mapping** (mouse position to value) uses the slider range. If a row ever needs a non-linear mapping between the mouse and the stored value, the native way is `setNormalisableRange (NormalisableRange<double> (start, end, convertFrom0To1, convertTo0To1, snapToLegalValue))` with lambdas. Tone does not need it: the stored value is already the normalised position, and the log taper sits in the physical-value layer.
- **Double-click return value** (`setDoubleClickReturnValue`) and **popup display** (`setPopupDisplayEnabled`) exist natively and may be used per parameter; not required for Tone.

## Tone (first application)
- Stored: u in [0,1], continuous, default 1.0 (Open); project and lanes unchanged in kind.
- Physical: `toneHz (u) = 80 * (12800 / 80)^(u / 0.98)` for u < 0.98; u >= 0.98 is Open (`kToneOpen`).
- Display: "Open" for u >= 0.98; below 1 kHz Hz with one decimal ("130.4 Hz": the fine region needs 0.1 Hz, because one step of 0.26 % is 0.26-0.65 Hz between 100 and 250 Hz); from 1 kHz three significant digits and kHz ("1.60 kHz"). Entry accepts "130", "130 Hz", "1.6k", "1.6 kHz", "open" (case-insensitive) and stores the equivalent u, unrounded.
- Interaction: native slider, interval 0, Shift velocity mode, double-click entry. Acceptance test (to measure on the real slider when implemented): a slow Shift-drag moves Tone in steps no larger than 0.0005 in u (0.26 %, 4.5 cents) in the 100-250 Hz zone; typed 130 returns 130.0 Hz.
- Requirement met: "0.001 or finer" is satisfied by continuity (no step), Shift-drag precision and Hz display/entry; no arbitrary quantisation.

## What genuinely requires custom implementation (everything else is native JUCE)
1. **`toneHz` / `toneU` / `kToneOpen`**: new pure functions with the Open semantic (the DSP needs them anyway).
2. **The two text lambdas for Tone** (Hz/kHz/Open formatting and parsing): custom code, hooked into the native `textFromValueFunction` / `valueFromTextFunction`.
3. **Wiring in the Bass `RowSpec`** (MainComponent.cpp): a step of 0.0 for Tone, which the existing `step < 0.005` rule already turns into the Shift velocity mode, plus the two text hooks set on the row's slider. No explicit flag was needed after all (implemented 2026-12-22).
4. **DSP** (TPT low-pass, 5 ms crossfade to Open, per-tick coefficient update): necessarily custom; no UI relevance.
5. **Verified not needed today:** no custom Slider subclass, no custom look and feel, no custom quantisation, no custom keyboard handling, no extra value-printing code (a search of `Source/` shows no other place that formats a slider value: the value box is the only display; `CurveLaneEditor.h` draws normalised curves without value text; there are no tooltips). If a future lane or override display prints values, it must call the same text function.
6. **Not native, deferred (not part of this step):** detents on chosen values (e.g. 130 and 190 Hz) would need a `Slider::snapValue` override in a subclass; **no JUCE mechanism for it without a subclass**.

## Reuse
The same convention applies to later parameters: a `ParamSpec`-like triple (physical-value functions, text lambdas, interaction flags) is enough; do not generalise further until a second parameter needs it. Other engines (drums, perc, skank, lead) can adopt it row by row without a UI refactor.

## Implemented (2026-12-22)
`Source/ParamText.h` (`paramtext::toneText` / `toneFromText`), `BassV2Mapping.h` (`toneHz`, `toneU`, `kToneOpen`), `TptLowpass4.h` (generic filter), `BassParamID::Tone` (index 16, default 1.0 = Open, continuous lane). Checks: 14 bass renders byte-identical to the pre-Tone build with Tone Open; `Tools/check.sh` all PASS (goldens unchanged). The slider-level behaviour (interval 0, Shift drag) is verified from the JUCE source, not by an automated GUI test (RawDubTests does not link the GUI module).
