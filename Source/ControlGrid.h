#pragma once
#include "VoiceId.h"
#include <array>
#include <cstdint>

namespace RawDub
{
// D5 control grid. Parameters whose rate is ParamRate::continuous are
// evaluated every controlGridSize samples, counted from the transport start
// (Play), never from a block start, so their values do not depend on the
// buffer size. The engine splits its render chunks at grid points, evaluates
// each lane there at the musical position (fraction of the pattern) and
// ramps linearly per sample from the previous grid value to the new one.
constexpr int controlGridSize = 32;
constexpr int maxContinuousLanes = 16;   // D8: the bass voice uses 6

struct ContinuousLane
{
    VoiceId voice = VoiceId::Kick;
    int paramId = 0;          // engine-scope id of that voice's table
    float from = 0.0f;        // value at the start of the current grid period
    float to = 0.0f;          // value at its end (the target evaluated at its start)
    bool primed = false;      // false until the first grid point after Play
    std::array<float, controlGridSize> out {};   // this chunk's per-sample values

    // grid point: the new target; the ramp starts from where the last one ended
    void setTarget (float target)
    {
        from = primed ? to : target;
        to = target;
        primed = true;
    }
    void fill (int offsetInPeriod, int n)
    {
        for (int i = 0; i < n; ++i)
            out[(size_t) i] = from + (to - from) * (float) (offsetInPeriod + i) / (float) controlGridSize;
    }
};
}
