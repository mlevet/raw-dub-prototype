# Drum engine 5: Clap (ClapCore)

A hand clap with its gated tail inside the voice. Added 2026-12-24 after the Sweep engines; same method: measure the HR-16 samples, derive a model, check it by ear, then port.

## Sources and status of the maths

The DSP Integration Sheet has no hand-clap recipe (the "clap" hits are applause and clapper). Closest: SYN-IMPACT-BARK-001 (stochastic broadband excitation with shaped resonances) and PROC-PHISEM-001 (random event trains). The model below is **derived** (not from the Sheet) and **tested** against two samples: Alesis HR16A `Clap.wav` and HR16B `Gated Claps.wav` (the recordings stay on the machine, never in the repository).

```
out(t) = gate(t) * [ e0(t) Snap(w) + sqrt(sum_{i>=1} e_i(t)^2) Body(w) + tail(t) Tail(w) ]
e_i(t) = a_i exp(-(t - i*spacing)/bodyTau)          one burst per hand
tail(t) = level exp(-(t - tailStart)/tailTau)
gate(t) = clamp((gateTime - t)/4 ms, 0, 1)
```
Snap, Body, Tail are three spectral stages applied to three independent white-noise streams: high-pass 4th order 90 Hz, low-pass 2nd order 14 kHz, thirteen peaking filters (centres 140 ... 9000 Hz, Q 1.5). The gains per stage and per Character were solved by least squares on the Welch (Blackman-Harris) smoothed spectrum of the matching part of the sample (snap 0-8 ms, body 10-60 ms, tail 100-190 ms); each stage is scaled to unit power in 0.8-9 kHz so the envelopes alone set the levels. Bursts after the first share one stream (independent noises add in power, hence the square root).

## Controls (ClapParamID) and Character

Color (-1..+1 octave shift of the peaking filters), Hands (1-6), Spread (ms between hands), Body (ms, burst decay), Tail (level), Tail Length (ms), Gate (ms; the top of the range, 500, = no cut), Drive. Character (0 Clap, 1 Gated) is a switch like the other engines' (project key `engine`) and holds the spectra, the burst pattern, where the tail starts and the noise seed. Every hit is the same noise (like a sampler); only the controls change it. The Clap rows share the Perc tab; a voice is added from the DRUMS board menu ("Clap") or by choosing "Clap engine" in a slot's engine box.

Presets: Clap (Hands 6, Spread 10.45, Body 3.63, Tail 0.276, Tail Length 51, Gate 196) and Gated (Spread 5.66, Body 8.08, Tail 0.343, Tail Length 49.4, Gate 236).

## What was learned fitting it

- A fit that compared octave bands from 250 Hz up said "close" while the ear said "III instead of AAA": the model had 12-23 dB too much below 300 Hz and dips at 0.6-0.9 and 1.7-2.2 kHz. The ear was right; fit on a smoothed spectrum that includes the low end.
- Changes of 1-3 dB per octave band are inaudible; the same filters with two noise seeds differ by 3-5 dB per band. Fit smoothed spectra, not noise realisations; pick a seed among 40 by band error (Clap seed 14, Gated seed 9).
- The first hand is a bright snap, the following ones a mid body: one filter for all bursts gave a clap that was too bright.

## Level and cost

outGain matches the sample's RMS (Clap) at the default fader; Gated is held to the same peak as Clap. Measured render cost: about 270x real time per sounding voice (about 0.4% of a core).

## Open

Aswad double clap (two claps one 16th apart, the second -15 dB), a reverb "space", and presets beyond these two samples. Not measured against other clap-like samples (Fsnap, Rim, Stick are different sounds).
