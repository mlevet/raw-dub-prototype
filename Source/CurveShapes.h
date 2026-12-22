#pragma once
#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

// Ready-made curve shapes for the DRAW lanes: saw up, saw down, stairs up, stairs down. Pure (no JUCE): the result is the point list of a PointCurve
// (positions 0..1, first at 0 and last at 1, values 0..1). A PointCurve holds at most 136 points, so a saw can have up to 68 cycles and a staircase
// up to 68 steps in all. The sharp edge of a saw / stairs is two points kEdge apart (the closest PointCurve::setPointPosition allows).
namespace RawDub::curveshapes
{
enum class Shape { sawUp, sawDown, stairsUp, stairsDown };
inline constexpr float kEdge = 0.001f;
inline constexpr int kMaxPoints = 136;   // = PointCurve::maxPoints (asserted in RawDubTests)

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

// ---- operations on an existing curve (any curve, drawn or generated) ----

// The curve moved later in time by delta (a fraction of the pattern, wrapping: what leaves on the right comes back on the left).
// Returns an empty list if the result would not fit.
inline Points shifted (const Points& p, float delta)
{
    const size_t n = p.size();
    delta -= std::floor (delta);
    if (n < 2 || delta < 1.0e-6f || delta > 1.0f - 1.0e-6f)
        return p;
    auto at = [&p] (float x)
    {
        for (size_t i = 0; i + 1 < p.size(); ++i)
            if (x >= p[i].first && x <= p[i + 1].first)
                return p[i + 1].first > p[i].first ? p[i].second + (p[i + 1].second - p[i].second) * (x - p[i].first) / (p[i + 1].first - p[i].first) : p[i + 1].second;
        return p.back().second;
    };
    const float vStart = p.front().second, vEnd = p.back().second, g0 = at (1.0f - delta);   // the new first and last values (the curve is read as periodic)
    Points mid;
    for (size_t i = 1; i + 1 < n; ++i)
    {
        float q = p[i].first + delta;
        if (q >= 1.0f) q -= 1.0f;
        if (q > 0.0f && q < 1.0f)
            mid.emplace_back (q, p[i].second);
    }
    if (std::abs (vEnd - vStart) > 1.0e-4f)
    {
        mid.emplace_back (delta - kEdge, vEnd);                // the old end meets the old start where the curve used to wrap
        mid.emplace_back (delta, vStart);
    }
    else
        mid.emplace_back (delta, vStart);
    std::stable_sort (mid.begin(), mid.end(), [] (const auto& a, const auto& b) { return a.first < b.first; });
    Points out { { 0.0f, g0 } };
    for (const auto& pt : mid)                                   // positions must be strictly increasing, an edge pair is kEdge apart
    {
        if (pt.first - out.back().first < 0.5f * kEdge || 1.0f - pt.first < 0.5f * kEdge)
            continue;
        out.push_back (pt);
    }
    out.emplace_back (1.0f, g0);
    Points pruned { out.front() };   // drop the points on the straight line between their neighbours (keeps repeated shifts from piling points up)
    for (size_t i = 1; i + 1 < out.size(); ++i)
    {
        const auto& a = pruned.back();
        const auto& c = out[i + 1];
        const float t = (out[i].first - a.first) / (c.first - a.first);
        if (std::abs (a.second + (c.second - a.second) * t - out[i].second) > 5.0e-3f)   // 0.5 % of the range: the ramps either side of an edge differ by about that much in slope
            pruned.push_back (out[i]);
    }
    pruned.push_back (out.back());
    if (pruned.size() > (size_t) kMaxPoints)
        return {};
    return pruned;
}

// The values scaled by k around the middle of their range ((min + max) / 2): k < 1 flatter, k > 1 steeper (clipped to 0..1).
inline Points scaled (const Points& p, float k)
{
    if (p.empty())
        return p;
    float lo = 1.0f, hi = 0.0f;
    for (const auto& pt : p) { lo = std::min (lo, pt.second); hi = std::max (hi, pt.second); }
    const float c = 0.5f * (lo + hi);
    Points out = p;
    for (auto& pt : out) pt.second = std::clamp (c + (pt.second - c) * k, 0.0f, 1.0f);
    return out;
}
}
