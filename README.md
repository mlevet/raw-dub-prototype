# Raw Dub Prototype

A standalone Mac instrument for composing and performing dub. The design test is simple. *Does this help finish a dub track?*

## Design and development

Start with [Vision](docs/VISION.md) and [Development order](docs/ROADMAP.md).
For editing gestures see [Interface](docs/INTERFACE.md). For audio changes read
[Sound architecture](docs/DSP_ARCHITECTURE.md) and [Tests](docs/TESTS.md).
[Decisions](docs/DECISIONS.md) distinguishes working code from prototype preferences and open questions.

## Status

Early prototype. Working through the project's own priority order:

1. **Low end (Kick + Bass) — in progress.** Both voices exist and are
   playable; currently in a deliberate listening-and-tuning phase before
   moving on (see "Bass synthesis" below).
2. Delay — not started.
3. Reverb — not started.
4. Snare, Hat, other percussion — not started.
5. Pattern variations / arrangement — not started.

## Sound engines (December 2026)

Built against measured reference tracks - see `SOUND_PLAN.txt` (roadmap
and outcomes) and `REFERENCE_MEASUREMENTS.txt` (the targets):

- **Kick** in layers (body sweep, knock, click, asym) with presets fitted
  to the references; **Snare** Classic or Modal (struck resonators:
  Wood, Ring...); **Hi-Hat**; **Perc** (tuned blocks, rims, bongos...).
  Every drum has a Sample layer (your own files, referenced by path) and a
  Machine stage (bit depth, sample-rate crush).
- **Bass** engines Classic / Analog / PD / FM with Legato, Glide, Drift.
- **Skank** engines Classic / Sampler / FM piano / Organ, open voicing.
- **Lead** (melody, horns) Analog / FM / Sampler, legato, vibrato.
- **Delay** tempo-synced. **Presets** row on each instrument.
- `demos/Steppers149.json`: a starter song to open (Open... in the app).
- Tools: `RawDubRender` (offline instrument render), `RawDubTests`,
  `RawDubDemo`, `Tools/analysis/` (measure + fit) - see
  `Tools/analysis/README.md`.

## What's built

- **Standalone JUCE app** (`AudioAppComponent`, not a plugin) with a single
  window: transport, a 16-step sequencer, and per-voice controls. Black and
  white throughout, on purpose.
- **Transport & clock**: sample-accurate 16th-note stepping. All transport
  state changes (play/stop) are posted as atomic commands from the GUI
  thread and applied only on the audio thread - no locks.
- **Uniform step model** (`StepPattern`): every step has on/off, a musical
  **level** (Ghost / Normal / Accent - not raw MIDI velocity), and a pitch
  offset. The same shape is used for every voice; what differs per voice is
  how much of it the UI exposes.
- **Shared step widget** (`StepButton`): click to activate, horizontal drag
  to cycle Ghost/Normal/Accent, vertical drag to bend pitch (only on voices
  where pitch means something - see below). Accent affects level *and*
  drives the synthesis harder pre-saturation, so it's real harmonic weight,
  not just volume.
- **KickSynth**: sine oscillator + exponential pitch envelope + exponential
  amp decay + saturation (Drive). No pitch editing exposed (rhythm role,
  not melodic).
- **BassSynth**: sawtooth oscillator -> saturation (Drive) -> resonant
  lowpass filter -> pluck-style envelope. Pitch is exposed and **scale-
  locked** to natural minor degrees relative to the voice's own Tune (see
  `Source/Scale.h`) rather than free chromatic - continuous chromatic
  pitch made basslines unreadable as a shape at a glance.
- **Bass synthesis is tuned toward early UK digidub character**, not
  generic electronic bass: filter defaults keep the fundamental intact
  (higher cutoff, low resonance - the filter is tone colour, not the main
  expressive gesture), and output gain is deliberately kept under the
  synth's own internal headroom so the master limiter doesn't flatten
  dynamics before they're heard.

## Deliberately not built yet

Preset browser, project/file management, plugin formats, MIDI learn,
automation lanes, modulation matrix, scripting, AI generation, complex
routing, portamento/glide, octave-range handling on the pitch UI, a
song-wide Key concept (Bass's Tune currently acts as its own root). All of
these are real ideas, just not needed yet - see `MELODIC_EDITOR_DESIGN.txt`
for the reasoning behind several of these deferrals.

## Building

Requires the JUCE checkout at `../DDD1BassTranslator/JUCE` (shared with
sibling projects, not vendored here).

```
cmake -S . -B build
cmake --build build --target RawDubPrototype
```

Output app is at
`build/RawDubPrototype_artefacts/Raw Dub Prototype.app`.

The checks below are console tools and also build on Linux. They were last
run against JUCE `70ab2dbca5af` (v9.0.7), gcc 13.3.0, Release (`-O3`);
`RawDubBaseline` prints the exact fingerprint of the build it ran from.

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target RawDubTests RawDubRegressions RawDubBaseline
build/RawDubTests_artefacts/Release/RawDubTests                    # project format
build/RawDubRegressions_artefacts/Release/RawDubRegressions        # DSP contract (must pass)
build/RawDubRegressions_artefacts/Release/RawDubRegressions known-failures   # open DSP defects
build/RawDubBaseline_artefacts/Release/RawDubBaseline check demos Tools/baseline/golden-linux-x86_64.txt
```

`RawDubBaseline` renders the three demos through the full engine at 44.1,
48 and 96 kHz (512-frame blocks, 60 s). Hashes must match under the same
build fingerprint; under another build or platform, peak and RMS are
compared within 1e-3 relative. It fails on an empty or missing demos
folder, a project that does not load or has no song, a silent or
non-finite render, and any baseline entry without a matching project.
Record a Mac baseline with
`RawDubBaseline render demos Tools/baseline/golden-mac-arm64.txt`.
`RawDubBaseline timing demos` measures per-callback render time at 64,
256 and 1024 frames; `RawDubBaseline blocks demos` compares block sizes.

## Further reading

- `IMPLEMENTATION_NOTES.txt` - detailed walkthrough of the original
  kick-only harness (transport/concurrency model, DSP formulas).
- `MELODIC_EDITOR_DESIGN.txt` - the design reasoning behind the melodic
  step editor (scale-locked bar grid, why chromatic pitch and a discrete
  piano-roll were rejected, open sub-problems left for later).
