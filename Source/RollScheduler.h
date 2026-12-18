#pragma once
#include "VoiceId.h"
#include <array>

namespace RawDub
{
// D3: the later hits of rolled steps, waiting for their sample. Fixed
// capacity, no allocation. 128 = 16 voices x 8 hits in one step; a push
// beyond that is refused and counted (it never overwrites a pending hit).
// Hits are kept ordered by due sample, equal samples in arrival order.
class RollScheduler
{
public:
    static constexpr int capacity = 128;
    struct Hit { long long due = 0; VoiceId voice = VoiceId::Kick; int step = 0; };

    bool push (const Hit& h)
    {
        if (count >= capacity)
        {
            ++refused;
            return false;
        }
        int j = count++;
        while (j > 0 && hits[(size_t) j - 1].due > h.due)
        {
            hits[(size_t) j] = hits[(size_t) j - 1];
            --j;
        }
        hits[(size_t) j] = h;
        return true;
    }

    bool pending() const { return count > 0; }
    long long nextDue() const { return hits[0].due; }
    int size() const { return count; }
    int refusedCount() const { return refused; }
    void clear() { count = 0; }

    // calls fn (voice, step) for every hit due at or before `now`, oldest first
    template <typename Fn>
    void fireDue (long long now, Fn&& fn)
    {
        int n = 0;
        while (n < count && hits[(size_t) n].due <= now)
            ++n;
        if (n == 0)
            return;
        const auto fired = hits;   // fn may not push, but keep the ring safe if it ever does
        for (int i = n; i < count; ++i)
            hits[(size_t) (i - n)] = hits[(size_t) i];
        count -= n;
        for (int i = 0; i < n; ++i)
            fn (fired[(size_t) i].voice, fired[(size_t) i].step);
    }

private:
    std::array<Hit, capacity> hits {};
    int count = 0;
    int refused = 0;
};
}
