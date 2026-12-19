#include "Ferment.h"

void Ferment::prepare (double sampleRate, int numChannels)
{
    channels = juce::jlimit (1, 2, numChannels);

    oversampler.initProcessing ((size_t) kMaxBlock);
    latency = (int) std::lround (oversampler.getLatencyInSamples());

    for (auto& e : envelope)
        e.prepare (sampleRate * 2.0, 0.003f, 0.003f, 0.060f);

    amountCoeff = std::exp (-1.0f / (0.05f * (float) sampleRate));
    dcCoeff = std::exp (-juce::MathConstants<float>::twoPi * 12.0f / (float) (sampleRate * 2.0));

    for (auto& r : dryRing)
        r.assign ((size_t) (latency + kMaxBlock + 1), 0.0f);

    reset();
}

void Ferment::reset()
{
    oversampler.reset();
    for (auto& e : envelope)
        e.reset();
    dcIn.fill (0.0f);
    dcOut.fill (0.0f);
    for (auto& r : dryRing)
        std::fill (r.begin(), r.end(), 0.0f);
    ringPosition = 0;
    smoothedAmount = amount;
    smoothedGrit = grit;
}

void Ferment::setGrit (float newGrit)
{
    newGrit = juce::jlimit (0.0f, 1.0f, newGrit);
    if (juce::exactlyEqual (newGrit, grit))
        return;

    grit = newGrit;
    if (grit <= 0.0f)
        return;   // keep the curve while the blend glides out

    gritDrive = 1.0f + 3.0f * grit;
    double sum = 0.0;
    constexpr int points = 64;
    for (int i = 0; i < points; ++i)
    {
        const double y = std::tanh (gritDrive * std::sin (juce::MathConstants<double>::twoPi * (i + 0.5) / points)) / std::tanh ((double) gritDrive);
        sum += y * y;
    }
    gritMakeup = (float) std::sqrt (0.5 * points / sum);
}

void Ferment::process (juce::AudioBuffer<float>& buffer)
{
    for (int start = 0; start < buffer.getNumSamples(); start += kMaxBlock)
        processChunk (buffer, start, juce::jmin (kMaxBlock, buffer.getNumSamples() - start));
}

void Ferment::processChunk (juce::AudioBuffer<float>& buffer, int start, int length)
{
    const int numChannels = juce::jmin (buffer.getNumChannels(), channels);
    const int ringSize = (int) dryRing[0].size();

    // Per-sample amount, smoothed, and the delayed dry signal.
    for (int n = 0; n < length; ++n)
    {
        smoothedAmount = amountCoeff * smoothedAmount + (1.0f - amountCoeff) * amount;
        amountTrack[(size_t) n] = smoothedAmount;
        smoothedGrit = amountCoeff * smoothedGrit + (1.0f - amountCoeff) * grit;
        gritTrack[(size_t) n] = smoothedGrit;
    }

    std::array<std::array<float, kMaxBlock>, 2> dryDelayed {};
    for (int n = 0; n < length; ++n)
    {
        const int write = (ringPosition + n) % ringSize;
        const int read = ((ringPosition + n - latency) % ringSize + ringSize) % ringSize;
        for (int ch = 0; ch < numChannels; ++ch)
        {
            dryRing[(size_t) ch][(size_t) write] = buffer.getReadPointer (ch)[start + n];
            dryDelayed[(size_t) ch][(size_t) n] = dryRing[(size_t) ch][(size_t) read];
        }
    }
    ringPosition = (ringPosition + length) % ringSize;

    // Shape at twice the sample rate.
    float* pointers[2] = { buffer.getWritePointer (0) + start, numChannels > 1 ? buffer.getWritePointer (1) + start : nullptr };
    juce::dsp::AudioBlock<float> block (pointers, (size_t) numChannels, (size_t) length);
    auto up = oversampler.processSamplesUp (block);

    for (int ch = 0; ch < numChannels; ++ch)
    {
        float* data = up.getChannelPointer ((size_t) ch);
        for (size_t i = 0; i < up.getNumSamples(); ++i)
        {
            const float a = amountTrack[i / 2];
            const float drive = 1.0f + 2.0f * a;
            const float x = data[i];
            const float level = juce::jmin (1.0f, envelope[(size_t) ch].pushSample (std::abs (x)));
            const float bias = kMaxBias * a * level;

            const float sech2 = 1.0f / (std::cosh (bias) * std::cosh (bias));
            const float shaped = (std::tanh (drive * x + bias) - std::tanh (bias)) / (drive * sech2);

            const float blocked = shaped - dcIn[(size_t) ch] + dcCoeff * dcOut[(size_t) ch];
            dcIn[(size_t) ch] = shaped;
            dcOut[(size_t) ch] = blocked;
            const float mix = gritTrack[i / 2];
            const float reference = juce::jmax (0.003f, level);
            const float clipped = reference * gritMakeup * std::tanh (gritDrive * x / reference) / std::tanh (gritDrive);
            data[i] = x + a * (blocked - x) + mix * (clipped - x);
        }
    }
    oversampler.processSamplesDown (block);

    // Blend the wet signal against the delayed dry signal.
    for (int ch = 0; ch < numChannels; ++ch)
        for (int n = 0; n < length; ++n)
        {
            const float dry = dryDelayed[(size_t) ch][(size_t) n];
            float& out = buffer.getWritePointer (ch)[start + n];
            const float active = juce::jmin (1.0f, 50.0f * juce::jmax (amountTrack[(size_t) n], gritTrack[(size_t) n]));
            out = dry + active * (out - dry);
        }
}
