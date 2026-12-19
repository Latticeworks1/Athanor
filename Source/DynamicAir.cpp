#include "DynamicAir.h"

namespace
{
    // RBJ second-order high-pass.
    dyneq::Biquad::Coeffs makeHighPass (double f0, double q, double fs)
    {
        const double w0 = juce::MathConstants<double>::twoPi * f0 / fs;
        const double alpha = std::sin (w0) / (2.0 * q), cw = std::cos (w0), a0 = 1.0 + alpha;
        dyneq::Biquad::Coeffs c;
        c.b0 = (1.0 + cw) * 0.5 / a0;
        c.b1 = -(1.0 + cw) / a0;
        c.b2 = c.b0;
        c.a1 = -2.0 * cw / a0;
        c.a2 = (1.0 - alpha) / a0;
        return c;
    }
}

void DynamicAir::prepare (double sampleRate, int numChannels)
{
    sr = sampleRate;
    channels = juce::jlimit (1, 2, numChannels);
    for (int ch = 0; ch < 2; ++ch)
    {
        shelf[(size_t) ch].prepare (sr, dyneq::TptShelf::Type::high, 9000.0, 0.707);
        highPass[(size_t) ch].c = makeHighPass (6000.0, 0.707, sr);
    }
    detector.prepare (sr, 0.010f, 0.010f, 0.150f);
    boostCoeff = std::exp (-1.0f / (0.030f * (float) sr));
    reset();
}

void DynamicAir::reset()
{
    for (int ch = 0; ch < 2; ++ch)
    {
        shelf[(size_t) ch].prepare (sr, dyneq::TptShelf::Type::high, 9000.0, 0.707);
        highPass[(size_t) ch].reset();
    }
    detector.reset();
    currentBoost = 0.0f;
    controlCounter = 0;
    boostDb = 0.0f;
}

void DynamicAir::process (juce::AudioBuffer<float>& buffer)
{
    const int numChannels = juce::jmin (buffer.getNumChannels(), channels);
    const int numSamples = buffer.getNumSamples();

    // At zero the shelf is left running until its boost has glided to nothing.
    if (amount <= 0.0f && currentBoost < 0.01f)
    {
        currentBoost = 0.0f;
        boostDb = 0.0f;
        return;
    }

    for (int n = 0; n < numSamples; ++n)
    {
        float peak = 0.0f;
        for (int ch = 0; ch < numChannels; ++ch)
            peak = juce::jmax (peak, std::abs ((float) highPass[(size_t) ch].process (buffer.getReadPointer (ch)[n])));

        const float highDb = juce::Decibels::gainToDecibels (detector.pushSample (peak), -100.0f);

        // Full boost when the top octave sits at or below -60 dB, none at or above -35 dB.
        const float quiet = juce::jlimit (0.0f, 1.0f, (-35.0f - highDb) / 25.0f);
        const float target = kMaxBoostDb * amount * quiet;
        currentBoost = boostCoeff * currentBoost + (1.0f - boostCoeff) * target;

        const bool update = controlCounter-- <= 0;
        if (update)
            controlCounter = 15;

        for (int ch = 0; ch < numChannels; ++ch)
        {
            if (update)
                shelf[(size_t) ch].setGainDb (currentBoost);
            auto* data = buffer.getWritePointer (ch);
            data[n] = (float) shelf[(size_t) ch].process ((double) data[n]);
        }
    }

    boostDb = currentBoost;
}
