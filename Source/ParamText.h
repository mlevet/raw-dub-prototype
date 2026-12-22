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

// Bass engine names (the Engine row shows a name, not a number) and engine D's reading of the rows it shares with A (Bass V3).
namespace RawDub::paramtext
{
inline juce::String engineName (int index)
{
    static const char* const names[] = { "A  plucked", "D  saw / pulse", "F  (not built)", "C  (not built)" };
    return names[juce::jlimit (0, 3, index)];
}
inline juce::String dRowName (int bassParamId)
{
    switch ((BassParamID) bassParamId)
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
        default:                       return {};
    }
}
// text of a stored value in D's units; empty = this row has no D-specific text (show the plain number)
inline juce::String dRowText (int bassParamId, double u)
{
    switch ((BassParamID) bassParamId)
    {
        case BassParamID::Weight:
        {
            const double hz = bassv2::dCutoffHz (u);
            return hz < 1000.0 ? juce::String (hz, hz < 100.0 ? 1 : 0) + " Hz" : juce::String (hz / 1000.0, 2) + " kHz";
        }
        case BassParamID::Grit:        return juce::String (bassv2::dSweepOct (u), 2) + " oct";
        case BassParamID::Focus:       return juce::String (juce::roundToInt (100.0 * u)) + " %";
        case BassParamID::Fold:        return juce::String (bassv2::dResonance (u), 2);
        case BassParamID::Metal:       return juce::String (juce::roundToInt (100.0 * bassv2::dWidth (u))) + " %";
        case BassParamID::Instability: return juce::String (bassv2::dWidthSweep (u), 2);
        default:                       return {};
    }
}
// typed entry in D's units back to the stored value; negative = not a D-specific row (read the plain number)
inline double dRowFromText (int bassParamId, const juce::String& text)
{
    const auto t = text.trim().toLowerCase().removeCharacters (" ");
    const double x = t.retainCharacters ("0123456789.").getDoubleValue();
    auto u01 = [] (double v) { return juce::jlimit (0.0, 1.0, v); };
    switch ((BassParamID) bassParamId)
    {
        case BassParamID::Weight:      return u01 (bassv2::dCutoffU (t.contains ("k") ? x * 1000.0 : x));
        case BassParamID::Grit:        return u01 (x / 3.0);
        case BassParamID::Focus:       return u01 (x / 100.0);
        case BassParamID::Fold:        return u01 (x / 0.8);
        case BassParamID::Metal:       return u01 ((x / 100.0 - 0.05) / 0.45);
        case BassParamID::Instability: return u01 (x / 0.3);
        default:                       return -1.0;
    }
}
}
