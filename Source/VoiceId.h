#pragma once

namespace RawDub
{
// One id per voice, in the order the engine has always used for its
// seven instruments. Values index per-voice containers.
enum class VoiceId { Kick, Bass, Skank, Snare, HiHat, Perc, Lead };
constexpr int numVoices = 7;
}
