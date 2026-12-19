#include "AthanorDSP.h"
#include "Sanitize.h"

void AthanorDSP::prepare (double sampleRate, int maxBlockSize, int numChannels)
{
    const int channels = juce::jlimit (1, 2, numChannels);
    gate.prepare (sampleRate, channels);
    suppressor.prepare (sampleRate, channels);
    eq.prepare (sampleRate, channels);
    leveler.prepare (sampleRate, channels);
    ferment.prepare (sampleRate, channels);
    air.prepare (sampleRate, channels);
    space.prepare (sampleRate);
    limiter.prepare (sampleRate, maxBlockSize, channels);
    limiter.setCeilingDb (kCeilingDb);
    dryRing.setSize (channels, getLatencySamples());
    dryRing.clear();
    dryPosition = 0;
    prepared = true;
}

void AthanorDSP::reset()
{
    gate.reset();
    suppressor.reset();
    eq.reset();
    leveler.reset();
    ferment.reset();
    air.reset();
    space.reset();
    limiter.reset();
    dryRing.clear();
    dryPosition = 0;
}

void AthanorDSP::setParameters (const Parameters& p)
{
    const float solve = juce::jlimit (0.0f, 1.0f, p.solve);
    const float coagula = juce::jlimit (0.0f, 1.0f, p.coagula);
    const bool voice = p.vessel == Vessel::voice;

    gate.setAmount (voice ? solve : 0.0f);
    suppressor.setAmount (solve);
    suppressor.setSibilanceBoost (voice);
    eq.setAmount (solve);
    leveler.setAmount (coagula);
    ferment.setAmount (0.6f * coagula);
    ferment.setGrit (p.grit);
    air.setAmount (coagula);
    space.setAmount (p.space);
    space.setTempo (p.tempoBpm);
}

void AthanorDSP::processBlock (juce::AudioBuffer<float>& buffer)
{
    if (! prepared)
        return;

    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        sanitizeInput (buffer.getWritePointer (ch), buffer.getNumSamples());

    delayDry (buffer, false);

    // Work in fixed chunks so that the result never depends on the host's block size
    // (the gate reads the leveller's gain once per chunk).
    for (int start = 0; start < buffer.getNumSamples(); start += kChunk)
    {
        const int length = juce::jmin (kChunk, buffer.getNumSamples() - start);
        juce::AudioBuffer<float> chunk (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), start, length);

        gate.setMakeupCompensationDb (leveler.getLevelGainDb());
        gate.process (chunk);
        suppressor.process (chunk);
        eq.process (chunk);
        leveler.process (chunk);
        ferment.process (chunk);
        air.process (chunk);
        space.process (chunk);
        limiter.process (chunk);
    }

    outputDb = juce::Decibels::gainToDecibels (buffer.getMagnitude (0, buffer.getNumSamples()), -100.0f);
}

void AthanorDSP::processBypassed (juce::AudioBuffer<float>& buffer)
{
    if (prepared)
        delayDry (buffer, true);
}

void AthanorDSP::delayDry (juce::AudioBuffer<float>& buffer, bool replace)
{
    const int length = dryRing.getNumSamples();
    const int numChannels = juce::jmin (buffer.getNumChannels(), dryRing.getNumChannels());

    for (int ch = 0; ch < numChannels; ++ch)
    {
        float* data = buffer.getWritePointer (ch);
        float* ring = dryRing.getWritePointer (ch);
        for (int n = 0, at = dryPosition; n < buffer.getNumSamples(); ++n, at = (at + 1) % length)
        {
            const float delayed = ring[at];
            ring[at] = data[n];
            if (replace)
                data[n] = delayed;
        }
    }
    dryPosition = (dryPosition + buffer.getNumSamples()) % length;
}
