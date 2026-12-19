#include "AutoLeveler.h"

void AutoLeveler::prepare (double sampleRate, int numChannels)
{
    sr = sampleRate;
    channels = numChannels;
    detector.prepare (sr, 0.004f, 0.001f, 0.12f);
    programme.prepare (sr, 0.4);
    levelGainCoeff = std::exp (-1.0f / (1.2f * (float) sr));
    cascade.prepare (sr);
    reset();
}

void AutoLeveler::reset()
{
    detector.reset();
    programme.prepare (sr, 0.4);
    levelGainDb_ = 0.0f;
    cascade.reset();
    compressionReductionDb = 0.0f;
    controlCounter = 0;
    targetLevelDb = 0.0f;
    compressionDb = 0.0f;
    levelGainDb = 0.0f;
}

void AutoLeveler::process (juce::AudioBuffer<float>& buffer)
{
    const int numChannels = juce::jmin (buffer.getNumChannels(), channels);
    const int numSamples = buffer.getNumSamples();
    if (numChannels == 0)
        return;

    if (amount <= 0.0f)
    {
        // Keep the programme measurement running so engaging the stage does not start from silence.
        for (int n = 0; n < numSamples; ++n)
        {
            float mono = 0.0f;
            for (int ch = 0; ch < numChannels; ++ch)
                mono += buffer.getReadPointer (ch)[n];
            programme.process (mono / (float) numChannels);
        }
        levelGainDb_ = 0.0f;
        cascade.reset();
        compressionReductionDb = 0.0f;
        compressionDb = 0.0f;
        levelGainDb = 0.0f;
        return;
    }

    const float ratio = 1.0f + 3.5f * amount;

    for (int n = 0; n < numSamples; ++n)
    {
        float peak = 0.0f, mono = 0.0f;
        for (int ch = 0; ch < numChannels; ++ch)
        {
            const float x = buffer.getReadPointer (ch)[n];
            peak = juce::jmax (peak, std::abs (x));
            mono += x;
        }
        mono /= (float) numChannels;

        const float envelopeDb = juce::Decibels::gainToDecibels (detector.pushSample (peak), -100.0f);
        const float loudnessDb = (float) programme.getDb();
        const float thresholdDb = loudnessDb + kThresholdOffsetDb;

        // Soft-knee gain computer.
        const float over = envelopeDb - thresholdDb;
        float reductionDb = 0.0f;
        if (over > 0.5f * kKneeDb)
            reductionDb = over * (1.0f - 1.0f / ratio);
        else if (over > -0.5f * kKneeDb)
            reductionDb = (1.0f - 1.0f / ratio) * (over + 0.5f * kKneeDb) * (over + 0.5f * kKneeDb) / (2.0f * kKneeDb);

        compressionReductionDb = cascade.process (reductionDb);
        const float compressionGain = juce::Decibels::decibelsToGain (-compressionReductionDb);

        // Slow leveller, steered from the programme loudness measured at the input.
        if (controlCounter-- <= 0)
        {
            controlCounter = 63;
            if (loudnessDb > kSilenceDb)
                targetLevelDb = juce::jlimit (-kMaxLevelDb, kMaxLevelDb, amount * (kTargetDb - loudnessDb));
        }
        levelGainDb_ = levelGainCoeff * levelGainDb_ + (1.0f - levelGainCoeff) * targetLevelDb;
        const float levelGain = juce::Decibels::decibelsToGain (levelGainDb_);

        // The measurement sees the signal before gain is applied, so the threshold
        // does not chase its own gain reduction.
        programme.process (mono);

        for (int ch = 0; ch < numChannels; ++ch)
            buffer.getWritePointer (ch)[n] *= compressionGain * levelGain;
    }

    compressionDb = compressionReductionDb;
    levelGainDb = levelGainDb_;
}
