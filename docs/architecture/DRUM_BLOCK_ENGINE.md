# Drum engine 6: Block

A wood or plastic block, and the rims, built from the Alesis HR-16 (sixteen Characters: Loblock, Hiblock, Jam Block, Synth Block, Rim, Sidestick, Gated Sidestick, Hi Picolo Rim, Hicow, Locow, Clave, Hicon, Locon, Open Conga, Conga Slap, Ambient Bongo): `Source/BlockCore.h` (voice-independent core), `BlockShapes.h` (the four fitted blocks),
`BlockSynth.h/.cpp` (musical controls, Character, declick, drive). It shares the Perc tab with the Clap rows; no existing engine, preset or golden changed.

## Model (derived, not in the DSP Integration Sheet)
The Sheet has no block recipe (closest: the modal resonator family). Per sample:

    y(t) = sum_k a_k exp(-t/tau_k) sin(2 pi f_k t + phi_k)                        2-4 damped sinusoids (the resonances)
         + click  * exp(-t/clickTau) * BP(white; clickHp, clickLp)                 1-2 ms wide-band click (the stick)
         + noise  * [(1-w2) exp(-t/n1) + w2 exp(-t/(3 n1))] * BP(white; nHp, nLp)  two-slope body noise

The partial frequencies come from the measured spectrum of each sample (first 50 ms); phases and amplitudes by least squares on the first 40 ms; decays,
click and noise by a least-squares fit on a 33-band time-frequency map (STFT 256/192, bands 150 Hz-18 kHz geometric, error on bins within 55 dB of the
peak). BP = 2nd-order high-pass + 2nd-order low-pass. Label: `derived` (fit) then `tested` (six listening rounds, below).

## Controls (all musical)
Character (Loblock, Hiblock, Jam Block, Synth Block) and Preset; Pitch (-12..+12 semitones, partials only), Decay (0.25..4x, resonances and noise),
Click (0..2x), Noise (0..2x), Drive. Five parameters: far below the 24-parameter cap.

## Listening record (tests Wood 1-6, user verdicts, 2026-12-24)
- Wood 1 (modal sines + band noise): Synth Block and Hiblock "assez rate" (no bite, too mid), Loblock "like a timpani". The 40 ms band-noise cut off above 3.7 kHz.
- Wood 2 (added the wide click, decays fitted on the STFT map): "bcp plus proche".
- Wood 3-5: small corrections bracketed by the verdicts (a verdict just under and just over means the right value is between). Final: Loblock -1 % pitch,
  Hiblock -2.25 % and decays -12 %, Jam Block partials x0.65 and click x2, Synth Block click x1.15. Loblock at -0.5 % (test 6) was less liked than -1 %.
- Wood 7 (engine renders): Hiblock ok; the other three "un rien plus aigu". Wood 8 (paired: pitch +1.5 % or click +30 %): Jam Block pitch +1.5 % ok (baked in),
  Synth Block click +30 % ok (baked in), Loblock neither. Wood 9 (Loblock pitch +4 % / +8 %): the shipped Loblock preferred, kept.
- All four blocks ok.

## Rims (Rim, Sidestick, Gated Sidestick, Hi Picolo Rim), 2026-12-24/25
Same model, fitted per sample; `Gated Sidestick` also has `gateS` (cut at 0.36 s with a 4 ms fade, the length of the sample). Ten listening rounds.
- Lessons: (1) the partial finder had a 200 Hz floor while Rim/Sidestick/Gated peak at 186-223 Hz: the models were 1.5-2x too bright (spectral centroid
  0-30 ms) and every "trop aigu" verdict was right; measure centroid and low-band share BEFORE tuning pitch by ear. (2) Verdicts of a few percent are
  at the limit of the ear: the Rim file of test 4 was byte-identical to the one judged ok in test 3 and was judged "trop aigu". Use paired blind
  comparisons (as for the kicks) or stop. (3) Gated Sidestick "pas pareil" was its envelope: a plateau at -31 dB from 70 to 250 ms, not a pitch problem.
- Final state (test 10, user): "la plupart sont proches": Rim a touch high, Sidestick a bit low and dry, Gated a bit high, Hi Picolo a bit high. Frozen as
  approximate presets (errors the user qualifies as slight); further pitch nudges oscillated.

## Cowbells (Hicow, Locow), 2026-12-25
Same model, `blockMaxModes` raised from 4 to 8. Hicow: 4 partials, "presque parfait" at the first test. Locow: with 4 resonators the user missed "un peu d'aigu dans
la resonnance" and neither +3 dB on the upper partials nor +2 % pitch helped; the cause, found by listing the peaks of the late spectrum (40-120 ms), was
that the sample rings with at least eight partials (415, 903, 1158, 1463, 2151, 2481, 2967, 3700 Hz) and 903 Hz (-13 dB) was missing. Fitted with eight modes
chosen by spectral height in the attack AND the late window: "nailed it". Lesson: before adjusting a level or a pitch, compare the partial lists of the
late spectrum of the sample and the model.

## Clave, 2026-12-25
HR16A Clave only. Falls 20 dB by 18 ms. The 0-20 ms spectrum shows one peak (2594 Hz); the late spectrum shows a cluster 2.4-3.2 kHz including a beating pair
2547/2628 Hz. The partial finder merged peaks closer than 3 %: lowered to 0.6 %, partial floor 1500 Hz, window 30 ms, eight modes (2373, 2455, 2548, 2594, 2667,
2740, 3164, 6169 Hz). First listening round: "parfait".

## Congas (Hicon, Locon, Open Conga, Conga Slap, Ambient Bongo), 2026-12-25
Measured first: the pitch of the main partial is constant from the first millisecond (289, 229, 346 Hz; Conga Slap changes dominant partial 797 -> 1024 Hz without
a glide), so the fixed-resonance model fits and the Sweep core is not needed. Eight modes each, partial finder on the 0-50 ms and 50-200 ms windows, merge 1.5 %,
floor 100 Hz, centroid and low-band penalties in the fit. Band error 3.75-4.7 dB. First listening round: "parfaits". 

## Ambient Bongo, 2026-12-25
Pitch constant near 800 Hz (no glide), -20 dB by 19 ms. Eight modes, windows 0-20 and 12-60 ms, band error 4.5 dB, centroid equal. Known gap: the late spectrum of the
sample has 366 Hz at -9 dB where the model has -21 dB, and no 641, 2913, 3486 Hz. First listening round: "ok". Timba is not done (family unclear).

## Level and noise realisation
Each Character has a fixed noise seed (chosen among 60 by the time-frequency error against the approved offline model), so every hit is identical, like a
sampler. outGain is the geometric mean of the RMS-matching and the peak-matching gains (the model is peakier than the sample at equal RMS, 2-4 dB apart);
peaks at the default fader are about 1.3 and the master limiter handles them.

## Lessons
- RawDubRender writes the buffer unnormalised and clips above 0 dBFS: to calibrate level, render at volume=0.2 and multiply by 4.
- 4 ms declick (the others use 2 ms): with 2 ms the x8 roll contract test (worst jump <= 110 % of the unrolled pattern) failed at 110.3 %.
- Stand-alone engines own their layers on the heap (`std::unique_ptr<DrumLayers>`): 16 slots x one more synth with an inline DrumLayers pushed sizeof(AudioEngine)
  past the stack budget of the tests.

## Open
- The user also wants the same diversity as the HR-16 itself: next families (one at a time, never mixed): rim and sidestick, cowbell (Hicow, Locow), clave,
  conga and bongo (see `drums-sound-study-state`). Pipe and Clave are not blocks.
- The noise realisations differ from the numpy ones the user approved offline (6-9 dB band error from the realisation alone): the user must hear the engine renders (Wood_test_7).
