#include "BassVoice.h"
#include <algorithm>
#include <cmath>

namespace RawDub
{
void BassVoice::resetToDefaults()
{
    for (int i = 0; i < (int) BassParamID::Count; ++i)
        knobs[(size_t) i].store (defaultOf ((BassParamID) i));
    legato.store (false);
    noteOv.fill (unsetParam);
    active = choking = false;
    accentOn = false;
    tickPos = bassv2::kTick;
    driftValue = driftTarget = driftCountdown = 0.0;
    rng = 0x2545F4914F6CDD1Dull;
}

void BassVoice::prepare (double sr)
{
    sampleRate = sr;
    voice.prepare (sr);
    dVoice.prepare (sr);
    cVoice.prepare (sr);
    fVoice.prepare (sr);
    eVoice.prepare (sr);
    active = choking = false;
    tickPos = bassv2::kTick;
}

double BassVoice::nextUni()
{
    rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17;
    return ((rng >> 11) + 0.5) * (1.0 / 9007199254740992.0);
}

void BassVoice::startAccent()
{
    accentOn = true;
    accentAge = 0.0;
    accentMF = std::clamp (knob (BassParamID::AccentMetalFold), 0.0f, 1.0f);
    accentF = std::clamp (knob (BassParamID::AccentFocus), 0.0f, 1.0f);
    accentG = kAccentGrit * std::min (1.0f, kAccentGritRamp * std::max (accentMF, accentF));
    accentTau = std::max (0.005, (double) knob (BassParamID::AccentDecay) / 1000.0);
}

void BassVoice::trigger (int semitoneOffset, float levelGain, const BassVoicingOverrides& overrides, bool accent)
{
    if (active)
    {
        // Legato: the previous note is still holding - keep the voice (and its lock) running, move to the new pitch (Glide), restart the hold.
        if (legato.load() && ! choking && t < attackTau + holdSeconds)
        {
            snapshot (semitoneOffset, levelGain, overrides);
            if (t > attackTau)
                t = attackTau;                     // restart the hold; a retrigger inside the attack keeps its place (no envelope jump)
            // the step level moves to its new value over the attack time: an instant switch is a gain step inside a held waveform (audible click)
            gainStep = (triggerGain - gainNow) / (attackTau * sampleRate);
            if (accent)
                startAccent();
            return;
        }
        // monophonic stop-then-start: choke the current note out, start the new one when it is silent (values remembered now, not re-read later)
        choking = true;
        chokeStartAmp = currentAmpEnv;
        chokeT = 0.0;
        pendingSemitone = semitoneOffset;
        pendingLevel = levelGain;
        pendingOv = overrides;
        pendingAccent = accent;
        return;
    }
    applyTrigger (semitoneOffset, levelGain, overrides, accent);
}

void BassVoice::applyTrigger (int semitoneOffset, float levelGain, const BassVoicingOverrides& ov, bool accent)
{
    active = true;
    choking = false;
    t = 0.0;
    voice.reset();            // fresh lock state per note, as in the offline renders
    dVoice.restartNote();
    cVoice.restartNote();
    fVoice.restartNote();
    eVoice.restartNote();
    toneFilter.reset();       // the filter state belongs to the signal of the note; its Open/closed position is re-read at the first tick
    toneMix = -1.0;           // sentinel: snapped to the target at the first tick (a new note has no earlier filtered signal to crossfade from)
    smoothPrimed.fill (false);   // knob smoothing starts on the knob's value
    tickPos = bassv2::kTick;
    snapshot (semitoneOffset, levelGain, ov);
    engineNow = bassv2::engineIndex (knob (BassParamID::Engine));
    noteAge = 0.0;
    if (accent)
        startAccent();
    gainNow = triggerGain;
    gainStep = 0.0;
    glideFreq = freq;         // a fresh note starts on its pitch: Glide is for legato only
}

void BassVoice::snapshot (int semitoneOffset, float levelGain, const BassVoicingOverrides& ov)
{
    noteOv = ov.v;
    lanesNow = nullptr;                            // the per-note values below (Tune, Length, Glide, Drift, ratio) are never lane-driven
    freq = std::clamp ((double) knob (BassParamID::Tune) * std::pow (2.0, semitoneOffset / 12.0), 10.0, 4000.0);
    holdSeconds = std::max (0.02, (double) knob (BassParamID::Length) / 1000.0);
    glideSeconds = std::max (0.0, (double) knob (BassParamID::Glide) / 1000.0);
    driftCents = std::clamp ((double) knob (BassParamID::Drift), 0.0, 100.0);
    ratio = std::clamp ((double) knob (BassParamID::MetalRatio), 1.0, 8.0);
    settleCents = std::clamp ((double) knob (BassParamID::Settle), -100.0, 100.0);
    settleTau = std::max (0.005, (double) knob (BassParamID::Speed) / 1000.0);
    releaseTau = std::clamp ((double) knob (BassParamID::Release) / 1000.0, 0.02, 0.4);
    decayDbPerSec = std::clamp ((double) knob (BassParamID::Decay), 0.0, 60.0);
    triggerGain = (double) levelGain;
}

void BassVoice::runTick()
{
    const double dt = (double) bassv2::kTick / sampleRate;
    if (glideFreq != freq)
        glideFreq += (freq - glideFreq) * (glideSeconds > 0.0 ? 1.0 - std::exp (-dt / (glideSeconds / 3.0)) : 1.0);
    double f0 = glideFreq;
    if (settleCents != 0.0)
        f0 *= std::pow (2.0, settleCents * std::exp (-noteAge / settleTau) / 1200.0);
    noteAge += dt;
    if (driftCents > 0.0)
    {
        driftCountdown -= dt;
        if (driftCountdown <= 0.0) { driftTarget = (nextUni() * 2.0 - 1.0) * driftCents; driftCountdown = 0.4 + 0.8 * nextUni(); }
        driftValue += (driftTarget - driftValue) * (dt / 0.5);
        f0 *= std::pow (2.0, driftValue / 1200.0);
    }
    bassv2::Targets tg;
    tg.f0 = f0;
    // Register (engine A): Weight and Grit move with the note, by a slope per octave above kRegisterRefHz (0 = the rows as they are, bit-exact with V2)
    const float regW = knob (BassParamID::RegisterWeight), regG = knob (BassParamID::RegisterGrit);
    const double octaves = (regW != 0.0f || regG != 0.0f) ? std::log2 (glideFreq / kRegisterRefHz) : 0.0;
    tg.b = bassv2::weightBias (regW != 0.0f ? (float) std::clamp (contKnob (BassParamID::Weight) + (double) regW * octaves, 0.0, 1.0) : contKnob (BassParamID::Weight));
    tg.g = std::clamp (regG != 0.0f ? (float) (contKnob (BassParamID::Grit) + (double) regG * octaves) : contKnob (BassParamID::Grit), 0.0f, 1.0f);
    tg.w = bassv2::foldDepth (contKnob (BassParamID::Fold));
    tg.f = bassv2::focusDepth (contKnob (BassParamID::Focus));
    tg.I = bassv2::metalIndex (contKnob (BassParamID::Metal));
    tg.sigma = bassv2::instability (contKnob (BassParamID::Instability));
    tg.R = (float) ratio;
    float accentNow = 0.0f;   // the accent envelope this tick (0 when none): engine D reads it too
    if (accentOn)
    {
        const float d = (float) std::exp (-accentAge / accentTau);
        accentNow = d;
        tg.I += kAccentMetal * accentMF * d;
        tg.w += kAccentFold * accentMF * d;
        tg.f += kAccentFocus * accentF * d;
        tg.g = std::min (1.0f, tg.g + accentG * d);
        accentAge += dt;
        if (d < 1.0e-4f) accentOn = false;
    }
    switch (engineNow)          // the one place that picks the generator; engine 0 = A. The frame (envelope, glide, accents, Tone, gains) is outside this switch.
    {
        case bassv2::kEngineD:
        {
            // the six continuous rows are D's controls (BassV2Mapping.h); accents do not act on D yet
            bassv2::SawPulseControls c;
            c.f0 = f0;
            c.tn = noteAge - dt;
            // accents on D: "Accent Open" lifts the cutoff by up to kAccentOpenOct octaves, "Accent Pulse" pushes the saw toward the pulse; both decay with Accent Decay
            c.cut = bassv2::dCutoffHz (contKnob (BassParamID::Weight)) * std::pow (2.0, (double) (kAccentOpenOct * accentMF * accentNow));
            c.famt = bassv2::dSweepOct (contKnob (BassParamID::Grit));
            c.sawMix = bassv2::dSawMix (contKnob (BassParamID::Focus) + kAccentPulse * accentF * accentNow);
            c.res = bassv2::dResonance (contKnob (BassParamID::Fold));
            c.pw = bassv2::dWidth (contKnob (BassParamID::Metal));
            c.pwAmt = bassv2::dWidthSweep (contKnob (BassParamID::Instability));
            c.fdec = std::clamp (settleTau, 0.02, 0.5);   // Speed row = sweep time
            dVoice.tick (c, tickBuf);
            for (int i = 0; i < bassv2::kTick; ++i) tickBuf[i] *= kEngineDGain;
            break;
        }
        case bassv2::kEngineC:
        {
            // the rows are C's controls (BassV2Mapping.h); accents as on D: Accent Open lifts the cutoff, Accent Square pushes the triangle toward the square
            bassv2::SawPulseControls c;
            c.f0 = f0;
            c.tn = noteAge - dt;
            c.triangle = true;
            c.cut = bassv2::dCutoffHz (contKnob (BassParamID::Weight)) * std::pow (2.0, (double) (kAccentOpenOct * accentMF * accentNow));
            c.famt = bassv2::dSweepOct (contKnob (BassParamID::Grit));
            c.sawMix = bassv2::dSawMix (contKnob (BassParamID::Focus) + kAccentPulse * accentF * accentNow);
            c.res = bassv2::dResonance (contKnob (BassParamID::Fold));
            c.keyTrack = bassv2::cKeyTrack (contKnob (BassParamID::Metal));
            c.pw = 0.5; c.pwAmt = 0.0;
            c.fdec = std::clamp (settleTau, 0.02, 0.5);
            cVoice.tick (c, tickBuf);
            for (int i = 0; i < bassv2::kTick; ++i) tickBuf[i] *= kEngineCGain;
            break;
        }
        case bassv2::kEngineF:
        {
            // the six continuous rows are F's controls (BassV2Mapping.h); accents brighten it: Accent Open lifts the rolloff, Accent Bright lowers the tilt
            bassv2::AdditiveControls c;
            c.f0 = f0;
            c.tn = noteAge - dt;
            c.tilt = std::max (0.0, bassv2::fTiltDb (contKnob (BassParamID::Weight)) - (double) (kAccentBrightDb * accentF * accentNow));
            c.evenDb = bassv2::fEvenDb (contKnob (BassParamID::Grit));
            c.hiDecay = bassv2::fHiDecayDbS (contKnob (BassParamID::Focus));
            c.roHz = bassv2::fRolloffHz (contKnob (BassParamID::Fold)) * std::pow (2.0, (double) (kAccentOpenOct * accentMF * accentNow));
            c.hiDelayS = bassv2::fHiDelayMs (contKnob (BassParamID::Metal)) * 0.001;
            c.roK = bassv2::fRolloffTrack (contKnob (BassParamID::Instability));
            fVoice.tick (c, tickBuf);
            for (int i = 0; i < bassv2::kTick; ++i) tickBuf[i] *= kEngineFGain;
            break;
        }
        case bassv2::kEngineE:
        {
            // the rows are E's controls (BassV2Mapping.h); the accent adds index (Accent Index), fading with Accent Decay
            bassv2::FmControls c;
            c.f0 = f0;
            c.tn = noteAge - dt;
            c.idx0 = bassv2::eIndex (contKnob (BassParamID::Weight));
            c.idxS = bassv2::eSustain (contKnob (BassParamID::Grit));
            c.ratio = bassv2::eRatio (contKnob (BassParamID::Focus));
            c.idxDecS = bassv2::eDecayMs (contKnob (BassParamID::Fold)) * 0.001;
            c.idxKey = bassv2::eKeyTrack (contKnob (BassParamID::Metal));
            c.idxAdd = (double) (kAccentIndex * accentMF * accentNow);
            eVoice.tick (c, tickBuf);
            for (int i = 0; i < bassv2::kTick; ++i) tickBuf[i] *= kEngineEGain;
            break;
        }
        case bassv2::kEngineA:
        default: voice.tick (tg, tickBuf); break;
    }
    {
        // Tone: low-pass after the lock and the 25 Hz compensation (the lock must see the unfiltered signal). Open: samples untouched (bit-exact); the filter keeps running
        // so it is warm when Tone is closed, and a closing/opening move is a 5 ms crossfade.
        const float u = contKnob (BassParamID::Tone);
        toneFilter.set (bassv2::toneHz ((double) u), sampleRate);
        const double target = bassv2::toneIsOpen (u) ? 0.0 : 1.0, step = 1.0 / (0.005 * sampleRate);
        if (toneMix < 0.0) toneMix = target;
        for (int i = 0; i < bassv2::kTick; ++i)
        {
            toneMix += std::clamp (target - toneMix, -step, step);
            const double dry = (double) tickBuf[i], wet = toneFilter.tick (dry);
            if (toneMix >= 1.0)    tickBuf[i] = (float) wet;
            else if (toneMix > 0.0) tickBuf[i] = (float) (dry + toneMix * (wet - dry));
        }
    }
    tickPos = 0;
}

void BassVoice::renderAdd (float* out, int numSamples, double vol, const BassLaneView* lanes)
{
    if (! active)
    {
        lanesNow = nullptr;
        if (accentOn)                                   // the accent keeps decaying through silence (carry-over)
            accentAge += (double) numSamples / sampleRate;
        return;
    }
    lanesNow = lanes;
    const double dt = 1.0 / sampleRate;
    for (int i = 0; i < numSamples; ++i)
    {
        if (tickPos >= bassv2::kTick)
        {
            laneIndex = i;
            runTick();
        }
        const double y = (double) tickBuf[tickPos++];

        if (choking)
        {
            // same oscillator, amplitude forced to silence with a raised cosine from wherever the envelope was: never a jump
            currentAmpEnv = chokeStartAmp * (0.5 + 0.5 * std::cos (juce::MathConstants<double>::pi * (chokeT / chokeTau)));
            out[i] += (float) (y * currentAmpEnv * gainNow * voiceGain * vol);
            chokeT += dt;
            if (chokeT >= chokeTau)
            {
                applyTrigger (pendingSemitone, pendingLevel, pendingOv, pendingAccent);
                lanesNow = lanes;                  // applyTrigger -> snapshot cleared it
            }
            continue;
        }

        double env;
        if (t < attackTau)
        {
            const double x = t / attackTau;
            env = (0.5 - 0.5 * std::cos (juce::MathConstants<double>::pi * x)) * decayGain (t);    // 3 ms raised cosine, as in E9
        }
        else if (t < attackTau + holdSeconds)
            env = decayGain (t);
        else if (t < attackTau + holdSeconds + releaseTau)
            env = decayGain (attackTau + holdSeconds) * (0.5 + 0.5 * std::cos (juce::MathConstants<double>::pi * ((t - attackTau - holdSeconds) / releaseTau)));
        else
            env = 0.0;
        currentAmpEnv = env;
        if (gainStep != 0.0)
        {
            gainNow += gainStep;
            if ((gainStep > 0.0) == (gainNow >= triggerGain)) { gainNow = triggerGain; gainStep = 0.0; }
        }
        out[i] += (float) (y * env * gainNow * voiceGain * vol);
        t += dt;
        if (t >= attackTau + holdSeconds + releaseTau)
        {
            active = false;
            break;
        }
    }
    lanesNow = nullptr;
}
}
