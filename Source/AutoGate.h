#pragma once

#include <array>
#include <juce_dsp/juce_dsp.h>

// A downward expander whose threshold follows the measured noise floor.
//
// The floor is the minimum of the short-term level over a sliding set of
// one-second windows (minimum statistics), so the gate needs no threshold from
// the user: it sits a fixed margin above whatever the quietest recent material
// was, and never above a level that speech or sustained notes would reach.
// Detection is linked across channels so the stereo image does not move.
class AutoGate
{
public:
    void prepare (double sampleRate, int numChannels);
    void reset();

    // amount: 0-1. At 0 the gate is exactly transparent.
    void setAmount (float newAmount) { amount = juce::jlimit (0.0f, 1.0f, newAmount); }

    // Gain that a later stage will add, in dB. Noise below the threshold is raised by the
    // same amount, so the threshold rises with it and the gate keeps the noise where it was.
    void setMakeupCompensationDb (float db) { makeupDb = juce::jmax (0.0f, db); }

    void process (juce::AudioBuffer<float>& buffer);

    float getReductionDb() const noexcept { return reductionDb.load(); }
    float getFloorDb() const noexcept { return floorDb.load(); }

private:
    static constexpr int kWindows = 6;
    static constexpr float kMarginDb = 10.0f;
    static constexpr float kCeilingDb = -35.0f;   // the threshold never rises above this

    double sr = 44100.0;
    int channels = 0;
    float amount = 0.0f, makeupDb = 0.0f;

    float levelCoeff = 0.0f, floorCoeff = 0.0f, closeCoeff = 0.0f, openCoeff = 0.0f, offCoeff = 0.0f;
    float power = 0.0f, gain = 1.0f, floor = -90.0f;
    float windowMin = 0.0f;
    int windowCount = 0, windowLength = 0, windowsSeen = 0;
    std::array<float, kWindows> minima {};

    std::atomic<float> reductionDb { 0.0f }, floorDb { -90.0f };
};
