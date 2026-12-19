#include "AutoGate.h"

void AutoGate::prepare (double sampleRate, int numChannels)
{
    sr = sampleRate;
    channels = numChannels;
    levelCoeff = std::exp (-1.0f / (0.010f * (float) sr));
    floorCoeff = std::exp (-1.0f / (0.300f * (float) sr));
    closeCoeff = std::exp (-1.0f / (0.060f * (float) sr));
    openCoeff = std::exp (-1.0f / (0.003f * (float) sr));
    offCoeff = std::exp (-1.0f / (0.100f * (float) sr));
    windowLength = (int) sr;
    reset();
}

void AutoGate::reset()
{
    power = 0.0f;
    gain = 1.0f;
    floor = -90.0f;
    windowMin = 0.0f;
    windowCount = 0;
    windowsSeen = 0;
    minima.fill (-90.0f);
    reductionDb = 0.0f;
    floorDb = -90.0f;
}

void AutoGate::process (juce::AudioBuffer<float>& buffer)
{
    const int numChannels = juce::jmin (buffer.getNumChannels(), channels);
    const int numSamples = buffer.getNumSamples();
    if (numChannels == 0)
        return;

    // At zero the gate first opens gently, then stops processing.
    if (amount <= 0.0f && gain > 0.999f)
    {
        gain = 1.0f;
        reductionDb = 0.0f;
        return;
    }

    const float ratio = 1.0f + 3.0f * amount;
    const float maxAttenuationDb = 15.0f * amount;

    for (int n = 0; n < numSamples; ++n)
    {
        float p = 0.0f;
        for (int ch = 0; ch < numChannels; ++ch)
        {
            const float x = buffer.getReadPointer (ch)[n];
            p += x * x;
        }
        p /= (float) numChannels;
        power = levelCoeff * power + (1.0f - levelCoeff) * p;

        const float levelDb = 10.0f * std::log10 (power + 1.0e-12f);

        // Minimum statistics over one-second windows.
        windowMin = windowCount == 0 ? levelDb : juce::jmin (windowMin, levelDb);
        if (++windowCount >= windowLength)
        {
            windowCount = 0;
            if (windowsSeen == 0)
                minima.fill (windowMin);
            else
                minima[(size_t) (windowsSeen % kWindows)] = windowMin;
            ++windowsSeen;
        }

        float target = windowsSeen == 0 ? -90.0f : *std::min_element (minima.begin(), minima.end());
        floor = floorCoeff * floor + (1.0f - floorCoeff) * target;

        float attenuationDb = 0.0f;
        if (amount > 0.0f && windowsSeen > 0)
        {
            const float thresholdDb = juce::jmin (floor + kMarginDb + makeupDb, kCeilingDb + makeupDb);
            if (levelDb < thresholdDb)
                attenuationDb = juce::jmin ((thresholdDb - levelDb) * (1.0f - 1.0f / ratio), maxAttenuationDb);
        }

        const float targetGain = juce::Decibels::decibelsToGain (-attenuationDb);
        const float coeff = targetGain < gain ? closeCoeff : (amount > 0.0f ? openCoeff : offCoeff);
        gain = coeff * gain + (1.0f - coeff) * targetGain;

        for (int ch = 0; ch < numChannels; ++ch)
            buffer.getWritePointer (ch)[n] *= gain;
    }

    reductionDb = -juce::Decibels::gainToDecibels (gain, -60.0f);
    floorDb = floor;
}
