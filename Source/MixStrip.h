#pragma once
#include "VoiceId.h"
#include <array>
#include <atomic>

namespace RawDub
{
// Number of FX returns. Return 0 = DubDelay, return 1 = reserved and inert
// (no processing, zero output). See AudioEngine::renderInstrumentsAndDelay
// for the (documented, not coded) ordering rule between returns.
constexpr int numReturns = 2;

// Shipped default fader level per voice (what each synth's own `volume`
// defaulted to before S4). Single source for the strips and for tools that
// render a synth on its own.
constexpr float defaultMixLevel (VoiceId v)
{
    switch (v)
    {
        case VoiceId::Kick:  return 1.0f;
        case VoiceId::Bass:  return 1.0f;
        case VoiceId::Skank: return 1.0f;
        case VoiceId::Snare: return 0.8f;
        case VoiceId::HiHat: return 0.7f;
        case VoiceId::Perc:  return 0.8f;
        case VoiceId::Lead:  return 0.7f;
        default: break;
    }
    return 1.0f;
}

// Shipped default send to return 0 (DubDelay): off, except Lead
// ("melodies are what dub delays are for").
constexpr float defaultSendToDelay (VoiceId v) { return v == VoiceId::Lead ? 0.25f : 0.0f; }

// Per-voice mix state, owned by the engine (the synths hold none).
// level and mute are read live every block. sends[r] is the base amount
// the user sets for return r; resolvedSends[r] is what the step loop
// resolved from the send's curve/override (base value when none), read
// once per block. Mute silences the dry output AND the sends: the engine
// passes the synth gain 0, so its scratch buffer, and everything derived
// from it, is zero.
struct MixStrip
{
    std::atomic<float> level { 1.0f };
    std::atomic<bool> mute { false };
    std::array<std::atomic<float>, numReturns> sends {};
    std::array<std::atomic<float>, numReturns> resolvedSends {};

    // Restores what each synth's resetToDefaults used to restore: fader,
    // mute and the delay send.
    void setShippedDefaults (VoiceId v)
    {
        level.store (defaultMixLevel (v));
        mute.store (false);
        sends[0].store (defaultSendToDelay (v));
    }

    // Gain handed to the synth's renderAdd.
    double gain() const { return mute.load() ? 0.0 : (double) level.load(); }
};
}
