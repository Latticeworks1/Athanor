#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include "AutoEq.h"
#include "AutoGate.h"
#include "AutoLeveler.h"
#include "DynamicAir.h"
#include "Ferment.h"
#include "ResonanceSuppressor.h"
#include "Space.h"
#include "VocalLimiter.h"

// The whole automatic chain behind two macro controls.
//
//   Solve    removes what does not belong: noise between phrases, resonances, and moments
//            of boom, boxiness or harshness.
//   Coagula  binds what remains: levelling, compression, warmth, air.
//
// A third control, Space, adds echo and reverb that duck under the voice (see Space.h).
//
// The chain follows the seven classical operations: Calcinatio (gate), Solutio (resonance
// dissolver), Separatio (compressor), Conjunctio (leveller), Fermentatio (harmonic stage),
// Distillatio (air) and Coagulatio (limiter). Calcinatio and Solutio belong to Solve,
// the rest to Coagula; the leveller's gain is fed back to the gate so noise is not
// raised along with the signal.
// Every stage is exactly transparent at zero, and the chain reports the sum of the
// suppressor, harmonic-stage and limiter latencies.
class AthanorDSP
{
public:
    enum class Vessel { voice, mix };

    struct Parameters
    {
        float solve = 0.0f;     // 0-1
        float coagula = 0.0f;   // 0-1
        float space = 0.0f;     // 0-1, ducked echo and reverb
        float grit = 0.0f;      // 0-1, level-matched soft clipping
        double tempoBpm = 120.0;
        Vessel vessel = Vessel::voice;
    };

    static constexpr float kCeilingDb = -1.0f;
    static constexpr int kBands = ResonanceSuppressor::kBands;
    static constexpr int kChunk = 64;

    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset();
    void setParameters (const Parameters&);
    void processBlock (juce::AudioBuffer<float>& buffer);
    void processBypassed (juce::AudioBuffer<float>& buffer);

    int getLatencySamples() const noexcept { return ResonanceSuppressor::kLatency + ferment.getLatencySamples() + limiter.getLatencySamples(); }

    // Telemetry for the display, safe to read from any thread.
    float getGateReductionDb() const noexcept { return gate.getReductionDb(); }
    float getCompressionDb() const noexcept { return leveler.getCompressionDb(); }
    float getLevelGainDb() const noexcept { return leveler.getLevelGainDb(); }
    float getAirBoostDb() const noexcept { return air.getBoostDb(); }
    float getBandReductionDb (int band) const noexcept { return suppressor.getBandReductionDb (band); }
    float getOutputDb() const noexcept { return outputDb.load(); }

private:
    AutoGate gate;
    ResonanceSuppressor suppressor;
    AutoEq eq;
    AutoLeveler leveler;
    Ferment ferment;
    DynamicAir air;
    Space space;
    VocalLimiter limiter;

    // Keeps the last getLatencySamples() of input, so host bypass stays time aligned.
    void delayDry (juce::AudioBuffer<float>& buffer, bool replace);
    juce::AudioBuffer<float> dryRing;
    int dryPosition = 0;

    bool prepared = false;

    std::atomic<float> outputDb { -100.0f };
};
