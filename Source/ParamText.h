#pragma once
#include <JuceHeader.h>
#include "BassV2Mapping.h"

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
