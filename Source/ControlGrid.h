#pragma once
#include "VoiceId.h"
#include <array>
#include <cstdint>
#include <vector>

namespace RawDub
{
// D5 control grid. Parameters whose rate is ParamRate::continuous are
// evaluated every controlGridSize samples, counted from the transport start
// (Play), never from a block start, so their values do not depend on the
// buffer size. The engine evaluates each lane at every grid point inside a
// render chunk, at the musical position (fraction of the pattern), and ramps
// linearly per sample from the previous grid value to the new one, writing the
// per-sample values of the whole chunk. Chunks are NOT cut at grid points: a
// voice that does not read a lane renders exactly as it would without lanes.
constexpr int controlGridSize = 32;
constexpr int maxContinuousLanes = 16;   // D8: the bass voice uses 6

struct ContinuousLane
{
    VoiceId voice = VoiceId::Kick;
    int paramId = 0;          // engine-scope id of that voice's table
    float from = 0.0f;        // value at the start of the current grid period
    float to = 0.0f;          // value at its end (the target evaluated at its start)
    bool primed = false;      // false until the first grid point after Play
    float knobState = 0.0f;   // one-pole smoother state for a lane that follows the live knob (Bass only, investigation: RAWDUB_BASS_SMOOTH_MS)
    bool knobPrimed = false;  // false while the lane follows a curve or override, or before the first knob grid point
    std::vector<float> out;   // this chunk's per-sample values (capacity: the largest render call, grown by the engine)

    // grid point: the new target; the ramp starts from where the last one ended
    void setTarget (float target)
    {
        from = primed ? to : target;
        to = target;
        primed = true;
    }
    // n <= controlGridSize samples of one grid period, starting offsetInPeriod into it, written to dst
    void fill (int offsetInPeriod, int n, float* dst) const
    {
        for (int i = 0; i < n; ++i)
            dst[i] = from + (to - from) * (float) (offsetInPeriod + i) / (float) controlGridSize;
    }
};
}
