# Development order

This is a proposal for review. Work in small changes with a runnable musical example. Use [Tests](TESTS.md) for acceptance and [Decisions](DECISIONS.md) to record changes in direction.

## 1. Stabilise Perc

Reproduce the 16 kHz case in the actual voice before drive. Compare a damping-aware bound with a prewarped filter. Keep ordinary settings audible in an A/B comparison. Check bypass transitions and report the usable cutoff range. Keep this patch independent of UI and project migration.

## 2. Make a bassline easy to write

Prototype the [bar gestures](INTERFACE.md) with existing events first. Preserve the old project on load. Then test explicit gate, repeat and tie on the same two pitches. Define serialization and legacy defaults before persisting a new property.

## 3. Make the fill land

Introduce finer entry resolution over a fixed duration. Test a one-beat roll, an immediate silence and a clean downbeat. Compare modal restrikes in the same pattern. Decide separately whether retuning should preserve existing resonances.

## 4. Share one sound component

Prototype a resonant body in Kick and Bass. Capture isolated attacks, repeated notes and a full phrase. Keep the experiment if one gesture delivers distinct usable sounds in both roles without confusing articulation.

## 5. Play a version

Test a dry skank, a thrown chord, a sustained lead and a ringing percussion tail through a pattern change. Rehearse a return to the original state without losing time. Record two complete passes from the same material. Use the result to decide which mix controls need permanent access.

## Review handoff

For each change, report the base commit, paths touched, musical gesture, test commands, observed results and unresolved listening choices. Keep raw renders and level-matched copies distinguishable. Use recordings and DSP references locally unless redistribution is authorised.
