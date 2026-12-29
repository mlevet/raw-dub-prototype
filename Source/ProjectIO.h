#pragma once
#include <JuceHeader.h>
#include "AudioEngine.h"

namespace RawDub
{
// Minimal multi-file project save/load - projects are individual JSON
// files, chosen via a normal file chooser (Save/Save As/Open/New in
// MainComponent). No browser, no presets, no arrangement - just enough
// to branch ideas and come back to them without overwriting anything.
namespace ProjectIO
{
    // legacy fixed location from the single-slot era - kept only so an
    // existing save there is still found and auto-loaded on first launch
    juce::File getDefaultProjectFile();
    bool save (AudioEngine& engine, const juce::File& file);

    // The personal sound library (DrumCatalogue.h userSounds()): one JSON file beside the projects, written whole on
    // every change. Knobs are stored by name, so a table that gains a parameter later still reads old sounds.
    juce::File getUserSoundsFile();
    bool saveUserSounds (const juce::File& file);
    // Adds the file's sounds to the library (ids already present are skipped); false if the file is missing or damaged.
    bool loadUserSounds (const juce::File& file);
    // The version this build writes and the only one it reads (D7): older
    // files are refused, never migrated.
    constexpr int formatVersion = 4;

    // False if the file is missing, damaged or not formatVersion 4; the
    // reason goes to errorMessage, and the engine is left untouched (the
    // whole file is checked before the first change).
    bool load (AudioEngine& engine, const juce::File& file, juce::String* errorMessage = nullptr);
}
}
