#pragma once

#include <array>
#include <vector>
#include <juce_dsp/juce_dsp.h>
#include "DynamicEQ.h"
#include "EnvelopeDetector.h"
#include "PhiCascade.h"

// Conjunctio: self-referencing compressor with a golden-ratio release cascade,
// followed by a slow loudness leveller.
//
// Gain reduction passes through a PhiCascade (see PhiCascade.h): a brief peak recovers
// quickly, sustained loudness recovers slowly, and the gain does not pump.
//
// The compressor threshold is not a setting: it sits a fixed distance above the
// programme's own K-weighted loudness, so the same amount of control gives the same
// result on a quiet or a hot recording. The leveller then rides the gain slowly
// toward a fixed target loudness, so everything the chain produces arrives at a
// consistent level. The loudness measurement is held while the input is silent, so a
// pause does not raise the gain under the next phrase. Both are linked across channels.
class AutoLeveler
{
public:
    void prepare (double sampleRate, int numChannels);
    void reset();

    // amount: 0-1. At 0 the stage is exactly transparent.
    void setAmount (float newAmount) { amount = juce::jlimit (0.0f, 1.0f, newAmount); }

    void process (juce::AudioBuffer<float>& buffer);

    float getCompressionDb() const noexcept { return compressionDb.load(); }
    float getLevelGainDb() const noexcept { return levelGainDb.load(); }

    static constexpr float kTargetDb = -20.0f;   // K-weighted mean-square level the leveller aims for

private:
    static constexpr float kThresholdOffsetDb = 6.0f;
    static constexpr float kKneeDb = 8.0f;
    static constexpr float kMaxLevelDb = 12.0f;
    static constexpr float kSilenceDb = -55.0f;

    double sr = 44100.0;
    int channels = 0;
    float amount = 0.0f;

    EnvelopeDetector detector, activity;   // activity: fast release, marks whether anything is playing
    dyneq::LoudnessTracker programme;
    PhiCascade cascade;
    float levelGainCoeff = 0.0f, levelGainDb_ = 0.0f, compressionReductionDb = 0.0f;
    int controlCounter = 0;
    float targetLevelDb = 0.0f;

    std::atomic<float> compressionDb { 0.0f }, levelGainDb { 0.0f };
};
