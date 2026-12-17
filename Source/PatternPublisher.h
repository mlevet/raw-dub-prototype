#pragma once
#include <array>
#include <atomic>

namespace RawDub
{
// When the audio thread applies a published change (D11). Only Step exists:
// the next step boundary, which is also today's timing for pattern selection.
// Reserved as the hook for class 3 (quantised changes at a bar or cycle end),
// which would add values here and coalesce the same way: latest request wins.
enum class ChangeBoundary { Step };

// D11 class 2: step-boundary publication of one voice's playing pattern.
//
// Three preallocated buffers of the pattern type (StepPattern, or
// SkankPatternSlot for Skank, whose chord quality the audio thread needs too):
//   active  - owned by the audio thread, the only one it reads,
//   spare   - owned by the message thread, where the next copy is built,
//   middle  - the exchange slot, holding the third buffer and a "fresh" bit.
//
// publish() (message thread) copies the voice's playing pattern FROM THE
// MODEL into the spare buffer, then exchanges spare with middle. If an older
// publication was never taken, it comes back as the new spare, so the latest
// publication wins; each one is a complete copy, never a diff, so it contains
// every earlier edit. takePending() (audio thread, at a step boundary) swaps
// middle with active only if the fresh bit is set. Nothing blocks, nothing is
// allocated after construction, and the audio thread never sees a half-built
// copy or a mix of two edits.
//
// loadPlayingFromModel() is the audio thread reading the model itself, for the
// two moments no message-thread publication exists: transport start, and a
// song section switch it makes on its own.
template <typename Slot>
class PatternPublisher
{
public:
    explicit PatternPublisher (int initialLength)
        : buffers { Slot (initialLength), Slot (initialLength), Slot (initialLength) }
    {
    }

    // ---- message thread ----
    void publish (const Slot& model, ChangeBoundary = ChangeBoundary::Step)
    {
        buffers[(size_t) spare].copyFrom (model);
        const int old = middle.exchange (spare | freshBit);
        spare = old & indexMask;
        publications.fetch_add (1, std::memory_order_relaxed);
    }

    // ---- audio thread ----
    // True if a fresher pattern was swapped in.
    bool takePending()
    {
        if ((middle.load (std::memory_order_acquire) & freshBit) == 0)
            return false;
        const int old = middle.exchange (active);
        active = old & indexMask;
        swaps.fetch_add (1, std::memory_order_relaxed);
        return true;
    }

    const Slot& playing() const { return buffers[(size_t) active]; }

    // Drops any pending publication and takes the model as it is right now.
    // A publication racing in after this was built from the same model.
    void loadPlayingFromModel (const Slot& model)
    {
        takePending();
        buffers[(size_t) active].copyFrom (model);
    }

    // test and diagnostics counters
    int getPublicationCount() const { return publications.load (std::memory_order_relaxed); }
    int getSwapCount() const { return swaps.load (std::memory_order_relaxed); }

private:
    static constexpr int freshBit = 4, indexMask = 3;
    std::array<Slot, 3> buffers;
    int active = 0;                       // audio thread
    int spare = 1;                        // message thread
    std::atomic<int> middle { 2 };        // buffer index | freshBit
    std::atomic<int> publications { 0 }, swaps { 0 };
};
}
