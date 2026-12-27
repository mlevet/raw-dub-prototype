#pragma once
#include <JuceHeader.h>
#include "BassV2Mapping.h"
#include "ParamID.h"

// Display text and typed entry of parameters whose stored value is a normalised position and whose physical value is something else
// (convention: docs/architecture/RAWDUB_PARAMETER_CONTROL_CONVENTION.md). Pure functions, hooked into juce::Slider::textFromValueFunction /
// valueFromTextFunction. No JUCE widget state in here.
namespace RawDub::paramtext
{
// Bass Tone: "Open"; below 1 kHz Hz with one decimal ("130.4 Hz": the 100-250 Hz zone moves 0.26-0.65 Hz per 0.0005 of u); from 1 kHz three significant digits ("1.60 kHz", "12.8 kHz").
inline juce::String toneText (double u)
{
    if (bassv2::toneIsOpen ((float) u))
        return "Open";
    const double hz = bassv2::toneHz (u);
    if (juce::String (hz, 1).getDoubleValue() < 1000.0)
        return juce::String (hz, 1) + " Hz";
    const double k = hz / 1000.0;
    return juce::String (k, k < 10.0 ? 2 : 1) + " kHz";
}

// "open", "130", "130 Hz", "1.6k", "1.6 kHz" (case-insensitive; a bare number is Hz). Returns the normalised value, unrounded; anything unreadable returns fallback.
inline double toneFromText (const juce::String& text, double fallback)
{
    const auto t = text.trim().toLowerCase().removeCharacters (" ");
    if (t.isEmpty())
        return fallback;
    if (t == "open")
        return 1.0;
    if (! t.containsAnyOf ("0123456789"))
        return fallback;
    double hz = t.retainCharacters ("0123456789.").getDoubleValue();
    if (t.contains ("k"))
        hz *= 1000.0;
    if (hz >= (double) bassv2::kToneHiHz)
        return 1.0;
    return std::clamp (bassv2::toneU (hz), 0.0, (double) bassv2::kToneOpen);
}
}

// Bass engine names (the Engine row shows a name, not a number) and the engines' reading of the rows they share with A (Bass V3). engine = bassv2::engineIndex.
namespace RawDub::paramtext
{
inline juce::String engineName (int index)
{
    static const char* const names[] = { "A  plucked", "D  saw / pulse", "F  additive", "C  triangle / square", "E  FM" };
    return names[juce::jlimit (0, 4, index)];
}
// the row's name on that engine; empty = keep engine A's name
inline juce::String engineRowName (int engine, int bassParamId)
{
    const auto id = (BassParamID) bassParamId;
    if (engine == bassv2::kEngineD)
        switch (id)
        {
            case BassParamID::Weight:      return "Cutoff";
            case BassParamID::Grit:        return "Sweep";
            case BassParamID::Focus:       return "Pulse";
            case BassParamID::Fold:        return "Resonance";
            case BassParamID::Metal:       return "Width";
            case BassParamID::Instability: return "Width sweep";
            case BassParamID::Speed:       return "Sweep time";
            case BassParamID::AccentMetalFold: return "Accent Open";
            case BassParamID::AccentFocus: return "Accent Pulse";
            default: break;
        }
    if (engine == bassv2::kEngineC)
        switch (id)
        {
            case BassParamID::Weight:      return "Cutoff";
            case BassParamID::Grit:        return "Sweep";
            case BassParamID::Focus:       return "Square";
            case BassParamID::Fold:        return "Resonance";
            case BassParamID::Metal:       return "Key track";
            case BassParamID::Speed:       return "Sweep time";
            case BassParamID::AccentMetalFold: return "Accent Open";
            case BassParamID::AccentFocus: return "Accent Square";
            default: break;
        }
    if (engine == bassv2::kEngineE)
        switch (id)
        {
            case BassParamID::Weight:      return "Index";
            case BassParamID::Grit:        return "Sustain";
            case BassParamID::Focus:       return "Ratio";
            case BassParamID::Fold:        return "Index decay";
            case BassParamID::Metal:       return "Key track";
            case BassParamID::AccentMetalFold: return "Accent Index";
            default: break;
        }
    if (engine == bassv2::kEngineF)
        switch (id)
        {
            case BassParamID::Weight:      return "Tilt";
            case BassParamID::Grit:        return "Even";
            case BassParamID::Focus:       return "Hi decay";
            case BassParamID::Fold:        return "Rolloff";
            case BassParamID::Metal:       return "Hi delay";
            case BassParamID::Instability: return "Rolloff track";
            case BassParamID::AccentMetalFold: return "Accent Open";
            case BassParamID::AccentFocus: return "Accent Bright";
            default: break;
        }
    return {};
}
inline juce::String hzText (double hz) { return hz < 1000.0 ? juce::String (hz, hz < 100.0 ? 1 : 0) + " Hz" : juce::String (hz / 1000.0, 2) + " kHz"; }
// text of a stored value in the engine's units; empty = this row has no engine-specific text (show the plain number)
inline juce::String engineRowText (int engine, int bassParamId, double u)
{
    const auto id = (BassParamID) bassParamId;
    if (engine == bassv2::kEngineD)
        switch (id)
        {
            case BassParamID::Weight:      return hzText (bassv2::dCutoffHz (u));
            case BassParamID::Grit:        return juce::String (bassv2::dSweepOct (u), 2) + " oct";
            case BassParamID::Focus:       return juce::String (juce::roundToInt (100.0 * u)) + " %";
            case BassParamID::Fold:        return juce::String (bassv2::dResonance (u), 2);
            case BassParamID::Metal:       return juce::String (juce::roundToInt (100.0 * bassv2::dWidth (u))) + " %";
            case BassParamID::Instability: return juce::String (bassv2::dWidthSweep (u), 2);
            default: break;
        }
    if (engine == bassv2::kEngineC)
        switch (id)
        {
            case BassParamID::Weight:      return hzText (bassv2::dCutoffHz (u));
            case BassParamID::Grit:        return juce::String (bassv2::dSweepOct (u), 2) + " oct";
            case BassParamID::Focus:       return juce::String (juce::roundToInt (100.0 * u)) + " %";
            case BassParamID::Fold:        return juce::String (bassv2::dResonance (u), 2);
            case BassParamID::Metal:       return juce::String (bassv2::cKeyTrack (u), 2);
            default: break;
        }
    if (engine == bassv2::kEngineE)
        switch (id)
        {
            case BassParamID::Weight:      return juce::String (bassv2::eIndex (u), 2);
            case BassParamID::Grit:        return juce::String (bassv2::eSustain (u), 2);
            case BassParamID::Focus:       return juce::String (bassv2::eRatio (u), 3);
            case BassParamID::Fold:        return juce::String (juce::roundToInt (bassv2::eDecayMs (u))) + " ms";
            case BassParamID::Metal:       return juce::String (bassv2::eKeyTrack (u), 2);
            default: break;
        }
    if (engine == bassv2::kEngineF)
        switch (id)
        {
            case BassParamID::Weight:      return juce::String (bassv2::fTiltDb (u), 1) + " dB/oct";
            case BassParamID::Grit:        return juce::String (bassv2::fEvenDb (u), 1) + " dB";
            case BassParamID::Focus:       return juce::String (bassv2::fHiDecayDbS (u), 1) + " dB/s";
            case BassParamID::Fold:        return hzText (bassv2::fRolloffHz (u));
            case BassParamID::Metal:       return juce::String (juce::roundToInt (bassv2::fHiDelayMs (u))) + " ms";
            case BassParamID::Instability: return juce::String (bassv2::fRolloffTrack (u), 2);
            default: break;
        }
    return {};
}
// typed entry in the engine's units back to the stored value; negative = not an engine-specific row (read the plain number)
inline double engineRowFromText (int engine, int bassParamId, const juce::String& text)
{
    const auto t = text.trim().toLowerCase().removeCharacters (" ");
    const bool negative = t.startsWith ("-");
    const double x = t.retainCharacters ("0123456789.").getDoubleValue() * (negative ? -1.0 : 1.0);
    auto u01 = [] (double v) { return juce::jlimit (0.0, 1.0, v); };
    const auto id = (BassParamID) bassParamId;
    if (engine == bassv2::kEngineD)
        switch (id)
        {
            case BassParamID::Weight:      return u01 (bassv2::dCutoffU (t.contains ("k") ? x * 1000.0 : x));
            case BassParamID::Grit:        return u01 (x / 3.0);
            case BassParamID::Focus:       return u01 (x / 100.0);
            case BassParamID::Fold:        return u01 (x / 0.8);
            case BassParamID::Metal:       return u01 ((x / 100.0 - 0.05) / 0.45);
            case BassParamID::Instability: return u01 (x / 0.3);
            default: break;
        }
    if (engine == bassv2::kEngineC)
        switch (id)
        {
            case BassParamID::Weight:      return u01 (bassv2::dCutoffU (t.contains ("k") ? x * 1000.0 : x));
            case BassParamID::Grit:        return u01 (x / 3.0);
            case BassParamID::Focus:       return u01 (x / 100.0);
            case BassParamID::Fold:        return u01 (x / 0.8);
            case BassParamID::Metal:       return bassv2::cKeyTrackU (x);
            default: break;
        }
    if (engine == bassv2::kEngineE)
        switch (id)
        {
            case BassParamID::Weight:      return u01 (x / 8.0);
            case BassParamID::Grit:        return u01 (x / 4.0);
            case BassParamID::Focus:       return u01 (bassv2::eRatioU (x));
            case BassParamID::Fold:        return u01 (bassv2::eDecayU (x));
            case BassParamID::Metal:       return u01 (x / 1.2);
            default: break;
        }
    if (engine == bassv2::kEngineF)
        switch (id)
        {
            case BassParamID::Weight:      return u01 (x / 40.0);
            case BassParamID::Grit:        return u01 (bassv2::fEvenU (x));
            case BassParamID::Focus:       return u01 (x / 40.0);
            case BassParamID::Fold:        return u01 (bassv2::fRolloffU (t.contains ("k") ? x * 1000.0 : x));
            case BassParamID::Metal:       return u01 (x / 200.0);
            case BassParamID::Instability: return u01 (x);
            default: break;
        }
    return -1.0;
}
}
