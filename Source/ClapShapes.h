#pragma once
#include "ClapCore.h"

namespace RawDub
{
// The two claps of the Alesis HR-16 (HR16A "Clap", HR16B "Gated Claps"), fitted offline: see docs/architecture/DRUM_CLAP_ENGINE.md. Generated from the fit files; the seed picks, among 40, the noise realisation whose band levels are closest to the sample. outGain: Clap matches the sample's RMS over its first 200 ms at the default fader; Gated is held to the same peak as Clap (the sample itself is near full scale), 2.4 dB below its RMS.
inline constexpr ClapShape clapShapes[2] =
{
    // Clap
    { {
        { -1.66, 1.51, 0.41, 2.35, -3.03, 18.09, 0.43, 1.11, 16.33, -6.02, 8.42, 0.83, 0.48 },
        { -0.01, -5.97, 8.19, 6.59, 4.34, 15.59, 3.33, 6.52, 5.82, 2.18, 4.11, 5.67, -0.80 },
        { -4.91, -5.30, -2.85, 4.93, -3.62, 7.76, 2.27, 6.50, 3.61, -1.39, -1.01, 1.44, -12.33 },
      },
      { 1.000, 0.146, 0.407, 1.110, 0.371, 1.003 }, 2.0976, 0.834, 14ull },
    // Gated
    { {
        { -0.82, 2.81, 4.87, 6.75, 4.52, 6.10, 10.16, 13.33, 8.42, -9.22, 13.35, 2.77, -0.44 },
        { -0.06, -1.85, -3.23, 7.85, -1.28, 7.75, 3.24, 4.64, 3.40, 0.33, -0.35, 1.58, -9.39 },
        { -1.01, 1.82, -0.24, 6.23, 3.99, 10.01, 3.00, 3.12, 2.28, 0.48, -1.31, -0.44, -15.48 },
      },
      { 1.000, 0.419, 1.144, 0.002, 0.609, 0.945 }, 6.0929, 1.02, 9ull },
};
}
