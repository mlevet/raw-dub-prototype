#pragma once

namespace RawDub
{
// One id per voice, in the order the engine has always used for its
// seven instruments. Values index per-voice containers.
enum class VoiceId { Kick, Bass, Skank, Snare, HiHat, Perc, Lead,
                     // D1: drum slots 4..15 (the first four drum slots are Kick, Snare, HiHat, Perc)
                     Drum4, Drum5, Drum6, Drum7, Drum8, Drum9, Drum10, Drum11, Drum12, Drum13, Drum14, Drum15 };
constexpr int numVoices = 19;
// the seven voices of every project written before S14
constexpr int numLegacyVoices = 7;

// The four drum voices are drum SLOTS (D2): each owns one instance of every
// drum engine and plays the one its engine index selects. Today's slots run
// the engine of the same name.
enum class DrumEngine { Kick, Snare, HiHat, Perc, Clap, Block, Shaker, Hat, Cymbal, Count };
constexpr int numDrumEngines = (int) DrumEngine::Count;
// the engines the extra slots (4..15) cycle through when a project starts: Clap, Block, Shaker, Hat and Cymbal are never among them, so projects written before them start as they always did
constexpr int numOriginalDrumEngines = 4;
constexpr int numDrumSlots = 16;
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
    if ((int) v >= numLegacyVoices)
        return 4 + ((int) v - numLegacyVoices);
    return -1;
}
constexpr bool isDrumVoice (VoiceId v) { return drumSlotIndex (v) >= 0; }
constexpr VoiceId drumSlotVoice (int slot)
{
    constexpr VoiceId first[4] = { VoiceId::Kick, VoiceId::Snare, VoiceId::HiHat, VoiceId::Perc };
    return slot < 4 ? first[slot] : (VoiceId) (numLegacyVoices + slot - 4);
}
// the engine a slot runs when a project starts
// (slots 4..15 cycle Kick, Snare, HiHat, Perc)
constexpr DrumEngine originalDrumEngine (VoiceId v) { return (DrumEngine) (drumSlotIndex (v) % numOriginalDrumEngines); }
}
