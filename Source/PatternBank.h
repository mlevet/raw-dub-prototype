#pragma once
#include <JuceHeader.h>
#include "StepPattern.h"
#include "SkankPatternSlot.h"
#include <atomic>
#include <vector>

namespace RawDub
{
// One id per voice, in the order the engine has always used for its
// seven instruments. Values index per-voice containers.
enum class VoiceId { Kick, Bass, Skank, Snare, HiHat, Perc, Lead };
constexpr int numVoices = 7;

// The StepPattern inside a bank slot (Skank's slot wraps one).
inline StepPattern& stepsOf (StepPattern& p)            { return p; }
inline const StepPattern& stepsOf (const StepPattern& p) { return p; }
inline StepPattern& stepsOf (SkankPatternSlot& s)            { return s.steps; }
inline const StepPattern& stepsOf (const SkankPatternSlot& s) { return s.steps; }

struct BankSpec
{
    int bankSize;
    int patternLength;     // initial and reset active length of every slot
    int clipboardLength;   // initial size of the clipboard slot
};

// Everything the engine used to keep seven times per instrument: the
// fixed-size slot bank, the selected index (atomic: set from the UI
// thread, read every step from the audio thread), the copy/paste
// clipboard, find-empty and fork-into-free-slot. Slot is StepPattern, or
// SkankPatternSlot for Skank. Fixed size after construction.
template <typename Slot>
class PatternBank
{
public:
    explicit PatternBank (const BankSpec& spec)
        : patternLength (spec.patternLength), clipboard (spec.clipboardLength)
    {
        slots.reserve ((size_t) spec.bankSize);
        for (int i = 0; i < spec.bankSize; ++i)
            slots.emplace_back (spec.patternLength);
    }

    int size() const { return (int) slots.size(); }
    Slot& operator[] (size_t i) { return slots[i]; }
    const Slot& operator[] (size_t i) const { return slots[i]; }
    auto begin() { return slots.begin(); }
    auto end() { return slots.end(); }
    auto begin() const { return slots.begin(); }
    auto end() const { return slots.end(); }

    int getCurrentIndex() const { return currentIndex.load(); }
    void setCurrentIndex (int index) { currentIndex.store (juce::jlimit (0, size() - 1, index)); }
    Slot& current() { return slots[(size_t) currentIndex.load()]; }
    const Slot& current() const { return slots[(size_t) currentIndex.load()]; }

    // First slot with no notes on, or -1. Banks have no "used" flag.
    int findEmptySlot() const
    {
        for (int i = 0; i < size(); ++i)
            if (slots[(size_t) i].isEmpty())
                return i;
        return -1;
    }

    // Copies the current slot into a free one and selects it. Returns the
    // new index, or -1 if the bank is full. (The Global Pattern rewiring
    // that goes with it is the engine's job.)
    int forkCurrentIntoFreeSlot()
    {
        int from = getCurrentIndex();
        int freeSlot = findEmptySlot();
        if (freeSlot < 0)
            return -1;
        slots[(size_t) freeSlot].copyFrom (slots[(size_t) from]);
        setCurrentIndex (freeSlot);
        return freeSlot;
    }

    void copyCurrentToClipboard() { clipboard.copyFrom (current()); clipboardHasContent = true; }
    bool hasClipboard() const { return clipboardHasContent; }
    void pasteClipboardToCurrent() { if (clipboardHasContent) current().copyFrom (clipboard); }

    // Clears every slot and selects slot 0. The clipboard is left alone.
    void resetToDefaults()
    {
        for (auto& s : slots)
        {
            stepsOf (s).clearAll();
            stepsOf (s).setActiveLength (patternLength);
        }
        currentIndex.store (0);
    }

private:
    std::vector<Slot> slots;
    int patternLength;
    std::atomic<int> currentIndex { 0 };
    Slot clipboard;
    bool clipboardHasContent = false;
};
}
