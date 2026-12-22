#pragma once
#include <algorithm>
#include <utility>
#include <vector>

// Ready-made curve shapes for the DRAW lanes: saw up, saw down, stairs up, stairs down. Pure (no JUCE): the result is the point list of a PointCurve
// (positions 0..1, first at 0 and last at 1, values 0..1). A PointCurve holds at most 16 points, so a saw can have up to 8 cycles and a staircase
// up to 8 steps in all. The sharp edge of a saw / stairs is two points kEdge apart (the closest PointCurve::setPointPosition allows).
namespace RawDub::curveshapes
{
enum class Shape { sawUp, sawDown, stairsUp, stairsDown };
inline constexpr float kEdge = 0.001f;
inline constexpr int kMaxPoints = 16;

using Points = std::vector<std::pair<float, float>>;

// cycles: repeats across the pattern. steps: levels per cycle (stairs only, >= 2). lo/hi: the value range, 0..1 (saw up / stairs up go lo -> hi, the down shapes hi -> lo).
// Returns an empty list when the shape does not fit in 16 points or the arguments make no sense.
inline Points make (Shape shape, int cycles, int steps, float lo, float hi)
{
    lo = std::clamp (lo, 0.0f, 1.0f);
    hi = std::clamp (hi, 0.0f, 1.0f);
    const bool down = shape == Shape::sawDown || shape == Shape::stairsDown;
    if (down)
        std::swap (lo, hi);                         // "lo" is now the START value of every cycle, "hi" the END value
    Points p;
    if (cycles < 1)
        return p;
    const bool stairs = shape == Shape::stairsUp || shape == Shape::stairsDown;
    if (! stairs)
    {
        if (2 * cycles > kMaxPoints)
            return p;
        p.emplace_back (0.0f, lo);
        for (int k = 1; k < cycles; ++k)
        {
            const float x = (float) k / (float) cycles;
            p.emplace_back (x - kEdge, hi);         // the ramp ends...
            p.emplace_back (x, lo);                 // ...and falls back at once
        }
        p.emplace_back (1.0f, hi);
        return p;
    }
    if (steps < 2)
        return p;
    const int total = cycles * steps;
    if (2 * total > kMaxPoints)
        return p;
    for (int j = 0; j < total; ++j)
    {
        const float v = lo + (hi - lo) * (float) (j % steps) / (float) (steps - 1);
        p.emplace_back (j == 0 ? 0.0f : (float) j / (float) total, v);                                  // the plateau starts...
        p.emplace_back (j == total - 1 ? 1.0f : (float) (j + 1) / (float) total - kEdge, v);            // ...and holds until just before the next
    }
    return p;
}

// The range of a fill: a window of the given depth (1 = the whole 0..1) centred on the current value, kept inside 0..1.
inline std::pair<float, float> window (float centre, float depth)
{
    depth = std::clamp (depth, 0.01f, 1.0f);
    const float lo = std::clamp (centre - 0.5f * depth, 0.0f, 1.0f - depth);
    return { lo, lo + depth };
}
}
