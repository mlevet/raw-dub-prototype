// RawDubTests - checks that don't need the GUI. Run after building:
//   build/RawDubTests_artefacts/RawDubTests
// Exit code 0 = all passed.
//
// Covers the layered-kick project format (SOUND_PLAN.txt Phase 1): a
// project saved by the pre-layers kick must load as the same sound, and a
// current project must round-trip untouched. The DSP side of that promise
// (migrated params render sample-identical) was checked separately by
// rendering both builds with RawDubRender.

#include <JuceHeader.h>
#include "../Source/AudioEngine.h"
#include "../Source/ProjectIO.h"
#include "../Source/InstrumentPreset.h"

#include <iostream>

using namespace RawDub;

namespace
{
int failures = 0;

void expectNear (const juce::String& what, double actual, double expected, double tolerance = 1e-4)
{
    bool ok = std::abs (actual - expected) <= tolerance;
    if (! ok)
        ++failures;
    std::cout << (ok ? "  ok   " : "  FAIL ") << what << ": " << actual << (ok ? "" : " (expected " + juce::String (expected) + ")") << "\n";
}

constexpr int tuneId = (int) KickParamID::Tune;
constexpr int decayId = (int) KickParamID::Decay;

// Pre-layers project: save with today's code, then strip what the old code
// never wrote (the kick format version and the new kick keys).
void writeLegacyProject (const juce::File& file)
{
    AudioEngine engine;
    engine.kick.tuneHz.store (60.0f);    // old meaning: sweep START pitch, range 30-150
    engine.kick.decayMs.store (220.0f);  // old range 50-800

    auto& tuneCurve = engine.kickBank[0].getOrCreateCurve (tuneId, 0.25f);   // 0.25 of 30-150 = 60 Hz
    tuneCurve.setPointValue (tuneCurve.getPointCount() - 1, 1.0f);           // 150 Hz
    auto& decayCurve = engine.kickBank[0].getOrCreateCurve (decayId, 0.0f);  // 50 ms
    decayCurve.setPointValue (decayCurve.getPointCount() - 1, 1.0f);         // 800 ms

    auto& tuneOverride = AudioEngine::getOrCreateOverride (engine.globalPatterns[0].kickOverrides, tuneId);
    tuneOverride.active.store (true);
    tuneOverride.value.store (90.0f);    // old Hz

    ProjectIO::save (engine, file);

    auto root = juce::JSON::parse (file);
    auto* kick = root.getProperty ("kick", {}).getDynamicObject();
    kick->removeProperty ("version");
    auto* params = kick->getProperty ("params").getDynamicObject();
    for (auto key : { "sweep", "attack", "hold", "knockLevel", "knockTune", "knockDecay", "click", "asym" })
        params->removeProperty (key);
    file.replaceWithText (juce::JSON::toString (root));
}

void testLegacyKickMigration (const juce::File& file)
{
    std::cout << "legacy kick project migrates to the same sound\n";
    writeLegacyProject (file);

    AudioEngine engine;
    ProjectIO::load (engine, file);
    auto& kick = engine.kick;
    expectNear ("body Tune = old Tune / 2", kick.tuneHz.load(), 30.0);
    expectNear ("Sweep = one octave", kick.sweepSemitones.load(), 12.0);
    expectNear ("Attack off", kick.attackMs.load(), 0.0);
    expectNear ("Hold off", kick.holdMs.load(), 0.0);
    expectNear ("Knock off", kick.knockLevel.load(), 0.0);
    expectNear ("Click off", kick.clickLevel.load(), 0.0);
    expectNear ("Asym off", kick.asym.load(), 0.0);
    expectNear ("Decay unchanged", kick.decayMs.load(), 220.0, 1e-3);

    auto* tuneCurve = engine.kickBank[0].findCurve (tuneId);
    auto* decayCurve = engine.kickBank[0].findCurve (decayId);
    if (tuneCurve == nullptr || decayCurve == nullptr)
    {
        ++failures;
        std::cout << "  FAIL curves missing after load\n";
        return;
    }
    // new ranges: Tune 15-120, Decay 10-800
    expectNear ("Tune curve 60 Hz start -> 30 Hz body", tuneCurve->getPointValue (0), (30.0 - 15.0) / 105.0);
    expectNear ("Tune curve 150 Hz start -> 75 Hz body", tuneCurve->getPointValue (tuneCurve->getPointCount() - 1), (75.0 - 15.0) / 105.0);
    expectNear ("Decay curve 50 ms kept", decayCurve->getPointValue (0), (50.0 - 10.0) / 790.0);
    expectNear ("Decay curve 800 ms kept", decayCurve->getPointValue (decayCurve->getPointCount() - 1), 1.0);
    expectNear ("Tune section override 90 Hz start -> 45 Hz body", engine.globalPatterns[0].kickOverrides[(size_t) tuneId].value.load(), 45.0);
}

void testCurrentKickRoundTrip (const juce::File& file)
{
    std::cout << "current kick project round-trips untouched\n";
    AudioEngine engine;
    applyPreset (engine.kick, kickPresets()[2]);
    engine.kick.knockHz.store (333.0f);
    auto& tuneCurve = engine.kickBank[0].getOrCreateCurve (tuneId, 0.4f);
    ProjectIO::save (engine, file);

    AudioEngine loaded;
    ProjectIO::load (loaded, file);
    for (int id = 0; id < (int) KickParamID::Count; ++id)
        if (auto* param = loaded.kick.getParam ((KickParamID) id))
            expectNear ("param " + juce::String (id), param->load(), engine.kick.getParam ((KickParamID) id)->load());
    auto* loadedCurve = loaded.kickBank[0].findCurve (tuneId);
    expectNear ("Tune curve not rescaled", loadedCurve != nullptr ? loadedCurve->getPointValue (0) : -1.0, tuneCurve.getPointValue (0));
}

void testDelaySync (const juce::File& file)
{
    std::cout << "delay tempo sync\n";
    AudioEngine engine;
    engine.setTempoBpm (149.0);
    engine.delay.syncDivision.store (5); // dotted quarter = 6 sixteenths
    expectNear ("1/4. at 149 BPM", engine.resolveDelayTimeMs(), 6 * 60000.0 / 149.0 / 4.0, 1e-3);
    engine.delay.syncDivision.store (0);
    engine.delay.timeMs.store (333.0f);
    expectNear ("Free uses the Time knob", engine.resolveDelayTimeMs(), 333.0, 1e-3);

    // a project saved before sync existed has no "sync" key - it must stay on its Time knob
    engine.delay.syncDivision.store (3);
    ProjectIO::save (engine, file);
    auto root = juce::JSON::parse (file);
    root.getProperty ("delay", {}).getDynamicObject()->removeProperty ("sync");
    file.replaceWithText (juce::JSON::toString (root));
    AudioEngine loaded;
    ProjectIO::load (loaded, file);
    expectNear ("legacy delay loads as Free", loaded.delay.syncDivision.load(), 0.0);
}
}

int main()
{
    juce::TemporaryFile temp (".json");
    testLegacyKickMigration (temp.getFile());
    testCurrentKickRoundTrip (temp.getFile());
    testDelaySync (temp.getFile());

    std::cout << (failures == 0 ? "\nall tests passed\n" : "\n" + std::to_string (failures) + " FAILED\n");
    return failures == 0 ? 0 : 1;
}
