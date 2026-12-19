#pragma once

#include <array>
#include <juce_dsp/juce_dsp.h>
#include "DynamicEQ.h"
#include "EnvelopeDetector.h"

// Level-dependent high shelf. The shelf lifts the top octave in proportion to how
// quiet the high-frequency content currently is: quiet detail is raised, content
// that is already loud is left alone. The measurement is taken before the shelf,
// so the boost never feeds back into its own detector.
class DynamicAir
{
public:
    void prepare (double sampleRate, int numChannels);
    void reset();

    // amount: 0-1. At 0 the shelf is flat and the stage is exactly transparent.
    void setAmount (float newAmount) { amount = juce::jlimit (0.0f, 1.0f, newAmount); }

    void process (juce::AudioBuffer<float>& buffer);

    float getBoostDb() const noexcept { return boostDb.load(); }

    static constexpr float kMaxBoostDb = 7.0f;

private:
    double sr = 44100.0;
    int channels = 0;
    float amount = 0.0f;

    std::array<dyneq::TptShelf, 2> shelf;
    std::array<dyneq::Biquad, 2> highPass;
    EnvelopeDetector detector;
    float currentBoost = 0.0f, boostCoeff = 0.0f;
    int controlCounter = 0;

    std::atomic<float> boostDb { 0.0f };
};
