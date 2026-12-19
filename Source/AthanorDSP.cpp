#include "AthanorDSP.h"
#include "Sanitize.h"

void AthanorDSP::prepare (double sampleRate, int maxBlockSize, int numChannels)
{
    const int channels = juce::jlimit (1, 2, numChannels);
    gate.prepare (sampleRate, channels);
    suppressor.prepare (sampleRate, channels);
    leveler.prepare (sampleRate, channels);
    ferment.prepare (sampleRate, channels);
    air.prepare (sampleRate, channels);
    limiter.prepare (sampleRate, maxBlockSize, channels);
    limiter.setCeilingDb (kCeilingDb);
    prepared = true;
}

void AthanorDSP::reset()
{
    gate.reset();
    suppressor.reset();
    leveler.reset();
    ferment.reset();
    air.reset();
    limiter.reset();
}

void AthanorDSP::setParameters (const Parameters& p)
{
    const float solve = juce::jlimit (0.0f, 1.0f, p.solve);
    const float coagula = juce::jlimit (0.0f, 1.0f, p.coagula);
    const bool voice = p.vessel == Vessel::voice;

    gate.setAmount (voice ? solve : 0.0f);
    suppressor.setAmount (solve);
    suppressor.setSibilanceBoost (voice);
    leveler.setAmount (coagula);
    ferment.setAmount (0.6f * coagula);
    air.setAmount (coagula);
}

void AthanorDSP::processBlock (juce::AudioBuffer<float>& buffer)
{
    if (! prepared)
        return;

    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        sanitizeInput (buffer.getWritePointer (ch), buffer.getNumSamples());

    // Work in fixed chunks so that the result never depends on the host's block size
    // (the gate reads the leveller's gain once per chunk).
    for (int start = 0; start < buffer.getNumSamples(); start += kChunk)
    {
        const int length = juce::jmin (kChunk, buffer.getNumSamples() - start);
        juce::AudioBuffer<float> chunk (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), start, length);

        gate.setMakeupCompensationDb (leveler.getLevelGainDb());
        gate.process (chunk);
        suppressor.process (chunk);
        leveler.process (chunk);
        ferment.process (chunk);
        air.process (chunk);
        limiter.process (chunk);
    }

    outputDb = juce::Decibels::gainToDecibels (buffer.getMagnitude (0, buffer.getNumSamples()), -100.0f);
}
