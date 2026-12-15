# Sound architecture

Baseline [b9d0793](https://github.com/mlevet/raw-dub-prototype/tree/b9d0793). Read alongside [Sound plan](../SOUND_PLAN.txt). This document separates existing paths from experiments.

| Voice | Existing path | Experiment |
| --- | --- | --- |
| [Kick](../Source/KickSynth.cpp) | Swept sine, knock, click, sample layer | Compare an impulse-driven resonator at matched loudness. Check a second strike after 50 ms. |
| [Bass](../Source/BassSynth.cpp) | Classic, Analog, PD, FM. Glide depends on legato and hold. | Try the same resonator with sustained excitation. Test explicit gate independently of timbre. Measure the sub below 20 Hz on low notes. |
| [Snare](../Source/SnareSynth.cpp) | Classic or modal body plus noise and transient | Preserve the three accents through a dense roll. |
| [Hi-Hat](../Source/HiHatSynth.cpp) | Filtered noise, decay and drive | Compare band-limited inharmonic excitation against noise alone. |
| [Perc](../Source/PercSynth.cpp) | Shared modal bank, crack, noise and optional filter | Validate the filter first. Vary high-mode damping without moving the fundamental. |
| [Skank](../Source/SkankSynth.cpp) | Chord voicing, Classic, Sampler, FM piano and Organ | Combine a short PCM attack with a tuned FM body. Check polarity, chord gain and collective release. |
| [Lead](../Source/LeadSynth.cpp) | Analog, FM and Sampler. PCM playback speed updates per block. | Compare tied and detached octave jumps at several buffer sizes. Check legato after a sample ends. |
| [Delay](../Source/DubDelay.cpp) | Integer read offset, feedback capped at 0.95 | Compare crossfaded taps for clean jumps with fractional moving reads for pitch bends. |

## Boundaries

Keep oscillator utilities, coefficient calculation, smoothing, PCM reading and [modal processing](../Source/Resonator.h) reusable. Each instrument owns articulation, voice allocation, retrigger state and mute behaviour. Introduce a shared implementation only after comparing at least two real uses.

For 808-like behaviour, study excitation and resonant decay. For 909-like attacks, test pitch sweep and transient independently. For HR-16-like colours, start with authorised PCM. Bit reduction cannot supply the source timbre. Keep existing presets available for comparison.

[AudioEngine](../Source/AudioEngine.cpp) splits rendering at step boundaries and applies tanh to the mono sum before copying it to other channels. Inspect signals before saturation. Resolve trigger-time parameters separately from controls that should act on ringing tails. Preallocate state, keep file access and logging outside the callback, and measure peak callback time during transitions.

## Local DSP references

Use the shared DSP Integration Sheet snapshot dated 2026-08-15. Find each ID under audio-dsp-engineering/references/source-cards/. Check the evidence and caveats before implementing. The bundle stays outside the repository.

| Card | Question |
| --- | --- |
| DAFX2014-57-SVF-KMETHOD-001 | How does a time-varying filter handle prewarp and state changes? Its stability conditions belong to that topology. |
| DAFX2014-70-TR808-BASS-CIRCUIT-001 | How do pulse shaping, bridged-T resonance and feedback interact? The included arithmetic check does not establish a perceptual match. |
| DAFX2014-67-SNARE-DRUM-COLLISION-FDTD-001 | What does wire contact add to a membrane? Evaluate computational cost separately. |
| DAFX2017-22-CARILLON-MODAL-001 | How can measured partials guide modal decay? |
| SYN-GPU-MODAL-CYMBAL-001 | Which cymbal behaviours could a small CPU bank approximate? |
| DAFX2017-79-EPIANO-FD-001 | Which parts of the electric piano attack matter to a short chord? |
| DAFX2018-09-TAPE-SPEED-DELAY-001 | What distinguishes tape speed from a changing delay length? |
| VA-STATEFUL-ADAA-001 | How does anti-aliasing alter state updates and effective delay? |

See [Tests](TESTS.md) for the two isolated findings and limits of the audit.
