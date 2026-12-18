# Bass V2: end-of-Phase-B handoff (2026-12-18)

Read this first in the next session. It supersedes `BASS_V2_HANDOFF_PRODUCTION.md` for status; that file's protocol still applies.

## Protocol (unchanged)
Stacked branches; `Tools/check.sh` before every commit; never merge; never push or open a PR unless told; never re-record goldens or baselines without consent; wait for the user after each stage; stage needing an unplanned change: stop and report. Interface stays radically simple (no engine/oversampling selector, no visible Sub Lock); no hidden limiter, pumping or dynamic gain compensation. The user's name and email stay out of external requests. Commit trailer: `Co-Authored-By: Claude Sonnet 5.5 <noreply@anthropic.com>`.

## DSP source rule
The only DSP authority is the DSP Integration Sheet bundle at `~/Downloads/DSP_Integration_Sheet_2026-08-15/` (zip beside it). Read `DSP_SOURCE_RULE.md` there before any DSP work; the canonical file is `audio-dsp-engineering/references/dsp-bible.md`. No formula, constant, coefficient, topology or range from memory, the web or unregistered sources. If the Sheet does not cover something: say so, name the sections checked, then derive (label `derived`), test (`tested`, with sample rate, block size, stimulus, tolerance) or leave it `pending`; pending never becomes production DSP silently. Ask the owner before importing outside material.

## Branch history (all local, nothing pushed)
`main` 18fd3cc <- `bass/b0-e1-e2-grit` (0596852; E1-E10 offline, findings, plan) <- `bass/p1-benchmark` (7c87267) <- `bass/p2-skeleton` (94c84f4) <- `bass/p3-cutover` (HEAD ee5c38d, then this document). Tag `bass-engines-final` = last commit with the old bass engines.
On `bass/p3-cutover`: 453fa31 P3 cut-over; 4ac05a7 legato click fix; bed4b0a approved changes (HP 4th order 25 Hz, +6 dB); 309b01a re-recorded goldens and block baseline (with consent); 7b59490 P4 lanes; 5791a4d lanes no longer cut chunks; ee66c99 P5; f2a7de3 P6; ee5c38d P7.

## What exists
BassVoice (frozen hybrid voice: asymmetric shaper, fold, PM Metal, band-limited Instability, fixed 8x oversampling, internal one-cycle Sub Lock, 25 Hz 4th-order HP with bounded +12 dB compensation, voice gain E9+6 dB). 16-parameter table; Weight, Grit, Focus, Fold, Metal, Instability are continuous (control-grid lanes every 32 samples from transport start, DRAW). Settle/Speed pitch settle; accents G3 (Metal+Fold) and G4 (Focus) with Decay, carry-over between notes. Presets Round, Edge (G3), Heavy, Metal, Glide, Bite (G4). Project format 3 (v2 refused). Per-stage notes: `BASS_V2_P3_CUTOVER.md`, `_P4_DRAW.md`, `_P5_ARTICULATION.md`, `_P6_LANES.md`, `_P7_FINAL.md`; plan and decisions D1-D11 in `BASS_V2_PRODUCTION_PLAN.md`.

## Outstanding listening decisions (user)
- D7: accent carry-over (implemented) versus cut at note end. Switch: stop the decay at note end (see P5 doc).
- D9: extra 0.5-2 ms smoothing (not implemented).
- Not yet listened to in the app: Settle/Speed, accents, Bite and the new Edge, DRAW on the six rows, the Bass page layout.
- Global gain staging (D6 criterion i): pre-master mix peaks exceed 0 dBFS in the demos even with the old bass; a mix-level question, not a bass one.

## Technical limitations and untested
x86 untested; Linux golden stale (not re-recorded after the Bass change); real-time behaviour in the app only smoke-tested (6 s launch), CPU of the whole engine with six lanes not measured in-app (P1 measured the voice alone: 0.16-0.65% of a core); denormals (flush-to-zero) not checked; sample rates other than 44.1/48/96 kHz untested; notes below about 18 Hz are attenuated by design; E7 click/zipper numbers not re-run on the C++ lanes; Skank/Hi-Hat/Perc are not chunk-size invariant (pre-existing, recorded in the block-size baseline; lanes no longer expose it); Salvation WAV from the user still awaited; Instability noise realisations differ from the offline reference (statistics match).

## Remaining acceptance checks
1. User plays the instrument (all demos, DRAW on each row, accents, Settle, presets, save/load round trip) and gives D7/D9 verdicts.
2. In-app real-time check: CPU meter and no dropouts at small buffers with six active lanes.
3. Decide gain staging (P7/D6 i) at mix level.
4. Linux/x86: re-record or run on that platform with the owner's consent.
5. Then, only on the user's word: push, PRs, or merge decisions (none done).

## Resuming
```
cd /Users/matthieulevet/PycharmProjects/RawDubPrototype
git status && git log --oneline -12 && git branch -vv
Tools/check.sh
open -n "build/RawDubPrototype_artefacts/Release/Raw Dub Prototype.app"
build/RawDubTests_artefacts/Release/RawDubTests
```
Rebuild one target: `cmake --build build --target RawDubTests -j8`. Analysis scripts need `~/.venvs/rawdub-analysis/bin/python`; offline outputs live in `~/Music/RawDub Analysis/bass_v2/`.
