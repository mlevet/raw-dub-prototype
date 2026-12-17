# Verification and listening

The two results below come from isolated calculations on b9d0793. Neither represents output dBFS. The full JUCE app and callback performance were not tested in this audit.

## 1. Perc filter regression

[PercSynth.cpp](../Source/PercSynth.cpp#L64-L119) uses a state-variable filter below 19999 Hz. The parameter range includes 16000 Hz. Run the following offline with Python 3. Never audition the unbounded output.

```python
from math import sin, pi, sqrt
for sr in (44100, 48000, 96000):
    for fc in (10000, 16000):
        f = min(1.9, 2*sin(pi*min(fc, .45*sr)/sr))
        q = .7
        low = band = peak = 0.
        for n in range(64):
            high = float(n == 0) - low - q*band
            band += f*high
            low += f*band
            peak = max(peak, abs(low))
        print(sr, fc, peak, f < sqrt(q*q+4)-q)
```

| Sample rate | Peak at 10 kHz | Peak at 16 kHz |
| --- | ---: | ---: |
| 44100 | 1.709 | 2.69e27 |
| 48000 | 1.482 | 2.01e23 |
| 96000 | 0.470 | 1.000 |

For positive fixed coefficients in this recurrence, strict stability requires f² + 2fq < 4. At damping q = 0.7 the bound is about 1.419. A cap of 1.9 can allow runaway while values remain finite. This derivation does not establish time-varying stability.

Add a production-path regression to [RawDubTests](../Tools/RawDubTests.cpp). Capture pre-drive low, band and high states. For this unit impulse at q = 0.7, proposed checks are finite state, peak below 10 and residual below 0.001 after one second. Sweep intermediate cutoffs, rapid changes and the bypass boundary. Check related recurrences in Kick, Snare, Hi-Hat, Bass and Skank against their own reachable ranges. Only Perc was reproduced here.

## 2. Modal restrike

Run inside a C++17 test including Resonator.h, algorithm, cmath and iostream. The isolated run used the source class with equivalent standard helpers for JUCE min/max bounds and pi.

```cpp
for (int sr : {44100, 48000, 96000})
    for (int target : {440, 110, 60}) {
        RawDub::ModalBank m;
        m.prepare(sr);
        m.strike(2, 440., .25, 1.);
        for (int i=0; i<sr/10; ++i) m.process();
        m.strike(2, target, .25, 1.);
        double peak=0.;
        for (int i=0; i<sr/10; ++i)
            peak=std::max(peak, std::abs(m.process()));
        std::cout << sr << " " << target << " " << peak << std::endl;
    }
```

At 48 kHz, the next 100 ms peak at 3.701, 7.131 and 10.974 respectively. The final case is about 9.4 dB above the first. This depends on phase and strike spacing. Compare retained state with a short crossfade when retuning. Preserve repeated strikes at a fixed pitch. Test Wood → Block → Wood for old mode states reappearing.

## 3. Native checks and playing tests

Use [build instructions](../README.md) with the sibling JUCE checkout required by CMake. Build the RawDubTests target and run the resulting executable. Record the revision and actual test output. Keep previous JSON projects for round trips.

- Try 44.1, 48 and 96 kHz with 64, 256 and 1024 sample buffers. Track maximum callback time, overruns and state resets during live changes. At 48 kHz and 64 frames the entire block lasts 1.33 ms.
- Write a two-bar phrase at 149 BPM. Draw both directions, align repeated notes by guide, undo the entire stroke, change span and verify pitches. Edit Vel and Length across rests.
- Compare a repeated pitch, a tie and a deliberate gap at two tempos. Check the loop seam.
- Place eight 1/32 hits in one quarter note. Change resolution and verify existing timestamps and the next downbeat.
- Record dry stems, pre-master sum and final mix. Keep raw levels for diagnostics and matched copies for listening. Throw one hit, mute its source and recall the pattern with the return ringing.
