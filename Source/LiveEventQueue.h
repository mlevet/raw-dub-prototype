#pragma once
#include "VoiceId.h"
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace RawDub
{
// D11 class 1: discrete performance gestures (manual triggers, mute) that
// must reach the audio thread without locks or allocation and must never
// be lost silently.
enum class LiveEventType : std::uint8_t { Trigger, Mute, Audition };

struct LiveEvent
{
    // Samples from the start of the NEXT audio block the event takes
    // effect. 0 = as soon as the block starts (what the UI uses). Values
    // beyond the block are clamped to its last sample.
    int sampleOffset = 0;
    VoiceId voice = VoiceId::Kick;
    LiveEventType type = LiveEventType::Trigger;
    float value = 0.0f;   // Mute: 0 = unmute, otherwise mute; Audition: the semitone offset of the note to sound
    std::int8_t level = 1; // Audition: the step level (StepLevel: 0 ghost, 1 normal, 2 accent)
    std::int8_t extra = -1; // Audition of a Skank chord: 0 major, 1 minor, -1 the global quality
};

// Fixed-capacity single-producer / single-consumer ring: one producer
// thread (the UI/message thread) calls push, the audio thread calls pop.
// Wait-free, no allocation after construction. When full, push() refuses
// the event and increments a counter the UI can read: events already in
// the queue are untouched and the queue stays consistent.
class LiveEventQueue
{
public:
    static constexpr std::size_t capacity = 256;

    bool push (const LiveEvent& e)
    {
        const auto w = writeIndex.load (std::memory_order_relaxed);
        const auto r = readIndex.load (std::memory_order_acquire);
        if (w - r >= capacity)
        {
            overflowCount.fetch_add (1, std::memory_order_relaxed);
            return false;
        }
        slots[w % capacity] = e;
        writeIndex.store (w + 1, std::memory_order_release);
        return true;
    }

    bool pop (LiveEvent& out)
    {
        const auto r = readIndex.load (std::memory_order_relaxed);
        const auto w = writeIndex.load (std::memory_order_acquire);
        if (r == w)
            return false;
        out = slots[r % capacity];
        readIndex.store (r + 1, std::memory_order_release);
        return true;
    }

    // Number of events refused because the queue was full, since construction.
    std::uint32_t getOverflowCount() const { return overflowCount.load (std::memory_order_relaxed); }

private:
    std::array<LiveEvent, capacity> slots {};
    std::atomic<std::size_t> writeIndex { 0 };   // monotonically increasing; slot = index % capacity
    std::atomic<std::size_t> readIndex { 0 };
    std::atomic<std::uint32_t> overflowCount { 0 };
};
}
