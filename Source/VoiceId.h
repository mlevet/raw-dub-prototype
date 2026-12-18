#pragma once

namespace RawDub
{
// One id per voice, in the order the engine has always used for its
// seven instruments. Values index per-voice containers.
enum class VoiceId { Kick, Bass, Skank, Snare, HiHat, Perc, Lead };
constexpr int numVoices = 7;

// The four drum voices are drum SLOTS (D2): each owns one instance of every
// drum engine and plays the one its engine index selects. Today's slots run
// the engine of the same name.
enum class DrumEngine { Kick, Snare, HiHat, Perc, Count };
constexpr int numDrumEngines = (int) DrumEngine::Count;
constexpr int numDrumSlots = 4;
constexpr int drumSlotIndex (VoiceId v)
{
    switch (v)
    {
        case VoiceId::Kick:  return 0;
        case VoiceId::Snare: return 1;
        case VoiceId::HiHat: return 2;
        case VoiceId::Perc:  return 3;
        default: break;
    }
    return -1;
}
constexpr bool isDrumVoice (VoiceId v) { return drumSlotIndex (v) >= 0; }
constexpr VoiceId drumSlotVoice (int slot)
{
    constexpr VoiceId voices[numDrumSlots] = { VoiceId::Kick, VoiceId::Snare, VoiceId::HiHat, VoiceId::Perc };
    return voices[slot];
}
// the engine a slot runs when a project starts
constexpr DrumEngine originalDrumEngine (VoiceId v) { return (DrumEngine) drumSlotIndex (v); }
}
