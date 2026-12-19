#include "ResonanceSuppressor.h"

namespace
{
    double barkOf (double hz)
    {
        return 13.0 * std::atan (0.00076 * hz) + 3.5 * std::atan ((hz / 7500.0) * (hz / 7500.0));
    }

    // Schroeder spreading function in dB; dz = maskee Bark minus masker Bark.
    double spreadDb (double dz)
    {
        return 15.81 + 7.5 * (dz + 0.474) - 17.5 * std::sqrt (1.0 + (dz + 0.474) * (dz + 0.474));
    }

    constexpr float kToleranceDb = 10.0f;
    constexpr float kMaxCutDb = 14.0f;
    constexpr float kDepth = 0.85f;
    constexpr double kLowHz = 150.0;
}

void ResonanceSuppressor::prepare (double sampleRate, int numChannels)
{
    sr = sampleRate;
    channels = juce::jlimit (1, 2, numChannels);

    window.resize ((size_t) kSize);
    for (int i = 0; i < kSize; ++i)
        window[(size_t) i] = (float) (0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * i / kSize));

    // Display bands: log-spaced from 40 Hz to the top of the spectrum.
    const double binHz = sr / kSize;
    for (int b = 0; b <= kBands; ++b)
    {
        const double hz = 40.0 * std::pow (sr * 0.5 / 40.0, (double) b / kBands);
        bandEdges[(size_t) b] = juce::jlimit (1, kSize / 2, (int) std::round (hz / binHz));
    }

    // Half-Bark bands over the bins, at least four bins wide, and the spreading matrix.
    const int bins = kSize / 2 + 1;
    binBand.assign ((size_t) bins, 0);
    barkBands = 0;
    bandBins.fill (0);
    int bandStart = 0, bandIndex = 0, halfBarkOfBand = 0;
    std::array<double, kMaxBarkBands> zSum {};
    for (int k = 0; k < bins; ++k)
    {
        const int halfBark = (int) (2.0 * barkOf (k * binHz));
        if (k > 0 && halfBark > halfBarkOfBand && k - bandStart >= 4 && bandIndex < kMaxBarkBands - 1)
        {
            ++bandIndex;
            bandStart = k;
        }
        if (k == bandStart)
            halfBarkOfBand = halfBark;
        binBand[(size_t) k] = bandIndex;
        zSum[(size_t) bandIndex] += barkOf (k * binHz);
        bandBins[(size_t) bandIndex]++;
    }
    barkBands = bandIndex + 1;
    for (int b = 0; b < barkBands; ++b)
        bandCentre[(size_t) b] = (float) (zSum[(size_t) b] / bandBins[(size_t) b]);

    spread.assign ((size_t) (barkBands * barkBands), 0.0f);
    for (int b = 0; b < barkBands; ++b)
        for (int j = 0; j < barkBands; ++j)
            if (std::abs (j - b) > 1)   // adjacent bands carry the window leakage of the bin itself
                spread[(size_t) (b * barkBands + j)] = (float) std::pow (10.0, spreadDb (bandCentre[(size_t) b] - bandCentre[(size_t) j]) / 10.0);

    reset();
}

void ResonanceSuppressor::reset()
{
    for (auto& c : chan)
    {
        c.input.fill (0.0f);
        c.output.fill (0.0f);
        c.frame.fill (0.0f);
    }
    inputCount = 0;
    hopCounter = 0;
    cut.fill (0.0f);
    smoothedCut.fill (0.0f);
    for (auto& b : bandCut)
        b = 0.0f;
}

void ResonanceSuppressor::process (juce::AudioBuffer<float>& buffer)
{
    const int numChannels = juce::jmin (buffer.getNumChannels(), channels);
    const int numSamples = buffer.getNumSamples();

    for (int n = 0; n < numSamples; ++n)
    {
        const int writeIndex = (int) (inputCount % kSize);
        for (int ch = 0; ch < numChannels; ++ch)
            chan[(size_t) ch].input[(size_t) writeIndex] = buffer.getReadPointer (ch)[n];

        ++inputCount;
        if (++hopCounter >= kHop)
        {
            hopCounter = 0;
            processFrame();
        }

        // Output position inputCount - kSize is complete once the frame ending here is added.
        const int readIndex = (int) (((inputCount - kSize) % kSize + kSize) % kSize);
        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto& c = chan[(size_t) ch];
            buffer.getWritePointer (ch)[n] = inputCount >= kSize ? c.output[(size_t) readIndex] : 0.0f;
            c.output[(size_t) readIndex] = 0.0f;
        }
    }
}

void ResonanceSuppressor::processFrame()
{
    const int numChannels = channels;
    const int bins = kSize / 2 + 1;

    // Window the last kSize samples (oldest first) and transform.
    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto& c = chan[(size_t) ch];
        for (int i = 0; i < kSize; ++i)
            c.frame[(size_t) i] = c.input[(size_t) ((inputCount + i) % kSize)] * window[(size_t) i];
        std::fill (c.frame.begin() + kSize, c.frame.end(), 0.0f);
        fft.performRealOnlyForwardTransform (c.frame.data(), true);
    }

    // Joint log power spectrum.
    for (int k = 0; k < bins; ++k)
    {
        float p = 0.0f;
        for (int ch = 0; ch < numChannels; ++ch)
        {
            const float re = chan[(size_t) ch].frame[(size_t) (2 * k)], im = chan[(size_t) ch].frame[(size_t) (2 * k + 1)];
            p += re * re + im * im;
        }
        logPower[(size_t) k] = 10.0f * std::log10 (p / (float) numChannels + 1.0e-10f);
    }

    // Spectral flatness of the frame decides how tonal it is.
    const int firstBin = (int) std::ceil (kLowHz / (sr / kSize));
    double logSum = 0.0, linSum = 0.0;
    prefix[0] = 0.0f;
    for (int k = 0; k < bins; ++k)
    {
        prefix[(size_t) k + 1] = prefix[(size_t) k] + logPower[(size_t) k];
        if (k >= firstBin)
        {
            logSum += logPower[(size_t) k];
            linSum += std::pow (10.0, logPower[(size_t) k] * 0.1);
        }
    }
    const double used = juce::jmax (1, bins - firstBin);
    const double flatnessDb = logSum / used - 10.0 * std::log10 (linSum / used + 1.0e-20);
    const float tonality = juce::jlimit (0.0f, 1.0f, (float) (flatnessDb / -60.0));

    // Band energy (the arithmetic mean power a band exerts as a masker) and its spread.
    bandPower.fill (0.0f);
    for (int k = 0; k < bins; ++k)
        bandPower[(size_t) binBand[(size_t) k]] += std::pow (10.0f, 0.1f * logPower[(size_t) k]);
    for (int b = 0; b < barkBands; ++b)
        bandPower[(size_t) b] /= (float) bandBins[(size_t) b];

    for (int b = 0; b < barkBands; ++b)
    {
        float maskers = 0.0f;
        for (int j = 0; j < barkBands; ++j)
            maskers += bandPower[(size_t) j] * spread[(size_t) (b * barkBands + j)];
        const float offsetDb = tonality * (14.5f + bandCentre[(size_t) b]) + (1.0f - tonality) * 5.5f;
        thresholdDb[(size_t) b] = 10.0f * std::log10 (maskers + 1.0e-12f) - offsetDb;
    }

    const float maxCut = kMaxCutDb * amount;
    const float depth = kDepth * amount;
    const double sibilanceStartBin = 4000.0 / (sr / kSize);

    for (int k = 0; k < bins; ++k)
    {
        float target = 0.0f;
        if (amount > 0.0f && k >= firstBin && k < bins - 1)
        {
            const float tolerance = kToleranceDb - (sibilance && k > sibilanceStartBin ? 2.5f : 0.0f);
            const int lo = juce::jmax (0, k - 12), hi = juce::jmin (bins - 1, k + 12);
            const int innerLo = juce::jmax (0, k - 3), innerHi = juce::jmin (bins - 1, k + 3);
            const int count = (hi - lo + 1) - (innerHi - innerLo + 1);
            if (count >= 6)
            {
                const float sum = (prefix[(size_t) hi + 1] - prefix[(size_t) lo]) - (prefix[(size_t) innerHi + 1] - prefix[(size_t) innerLo]);
                const float floorDb = sum / (float) count;
                const float reference = juce::jmax (floorDb, thresholdDb[(size_t) binBand[(size_t) k]]);
                const float excess = logPower[(size_t) k] - reference - tolerance;
                if (excess > 0.0f)
                    target = -juce::jmin (maxCut, depth * excess);
            }
        }

        // Instant attack, release over a few frames.
        float& c = cut[(size_t) k];
        c = target < c ? target : c + (target - c) * 0.35f;
    }

    // Smooth the mask across frequency so single-bin dips do not ring.
    for (int k = 0; k < bins; ++k)
    {
        const float a = cut[(size_t) juce::jmax (0, k - 1)], b = cut[(size_t) k], d = cut[(size_t) juce::jmin (bins - 1, k + 1)];
        smoothedCut[(size_t) k] = 0.25f * a + 0.5f * b + 0.25f * d;
    }

    // Apply, return to the time domain, window again and overlap-add.
    const float scale = 1.0f / 1.5f;   // sum of squared Hann windows at 75 % overlap
    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto& c = chan[(size_t) ch];
        for (int k = 0; k < bins; ++k)
        {
            const float g = juce::Decibels::decibelsToGain (smoothedCut[(size_t) k]);
            c.frame[(size_t) (2 * k)] *= g;
            c.frame[(size_t) (2 * k + 1)] *= g;
        }

        fft.performRealOnlyInverseTransform (c.frame.data());

        for (int i = 0; i < kSize; ++i)
        {
            const size_t slot = (size_t) ((inputCount + i) % kSize);
            c.output[slot] += c.frame[(size_t) i] * window[(size_t) i] * scale;
        }
    }

    for (int b = 0; b < kBands; ++b)
    {
        const int lo = bandEdges[(size_t) b], hi = juce::jmax (lo + 1, bandEdges[(size_t) b + 1]);
        float sum = 0.0f;
        for (int k = lo; k < hi; ++k)
            sum += smoothedCut[(size_t) k];
        bandCut[(size_t) b] = sum / (float) (hi - lo);
    }
}
