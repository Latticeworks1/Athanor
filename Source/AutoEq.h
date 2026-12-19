#pragma once

#include <array>
#include <atomic>
#include <cmath>
#include <juce_audio_basics/juce_audio_basics.h>
#include "DynamicEQ.h"

// Dynamic equaliser with no thresholds to set: boom, boxiness and harshness.
//
// Each band compares its own energy with the energy of everything else, and keeps a slow
// average of that balance while the voice is sounding. A bell cuts only when the balance
// jumps above its own average, so a steady tone colour is left as it is, the result does
// not depend on the input level, and a sustained excess is gradually accepted as normal.
// The band placements and time constants are convention-carried, not swept.
// At zero the stage is exactly transparent.
class AutoEq
{
public:
    static constexpr int kBands = 3;

    void prepare (double sampleRate, int numChannels)
    {
        sr = sampleRate;
        channels = juce::jlimit (1, 2, numChannels);
        energyCoeff = smoothing (0.025);
        referenceCoeff = smoothing (3.0);
        attackCoeff = (float) smoothing (0.005);
        releaseCoeff = (float) smoothing (0.100);
        warmUp = (int) (0.5 * sr);
        for (int b = 0; b < kBands; ++b)
            bands[(size_t) b].side.c = dyneq::makeBandPass (kFrequency[(size_t) b], kQ[(size_t) b], sr);
        reset();
    }

    void reset()
    {
        for (auto& band : bands)
        {
            band.side.reset();
            band.inside = band.outside = 0.0;
            band.reference = 0.0;
            band.cut = 0.0f;
        }
        resetBells();
        total = 0.0;
        heard = 0;
        running = false;
        for (auto& c : cutDb)
            c = 0.0f;
    }

    void setAmount (float newAmount) { amount = juce::jlimit (0.0f, 1.0f, newAmount); }

    float getCutDb (int band) const noexcept { return cutDb[(size_t) band].load(); }

    void process (juce::AudioBuffer<float>& buffer)
    {
        const int numChannels = juce::jmin (buffer.getNumChannels(), channels);
        if (numChannels == 0)
            return;

        for (int n = 0; n < buffer.getNumSamples(); ++n)
        {
            float mono = 0.0f;
            for (int ch = 0; ch < numChannels; ++ch)
                mono += buffer.getReadPointer (ch)[n];
            mono /= (float) numChannels;

            total = energyCoeff * total + (1.0 - energyCoeff) * (double) mono * mono;
            const bool active = total > kSilencePower;
            if (active && heard < warmUp)
                ++heard;

            float largestCut = 0.0f;
            for (auto& band : bands)
            {
                const double part = band.side.process (mono);
                const double rest = mono - part;   // the complement of a band-pass is the matching notch
                band.inside = energyCoeff * band.inside + (1.0 - energyCoeff) * part * part;
                band.outside = energyCoeff * band.outside + (1.0 - energyCoeff) * rest * rest;

                float target = 0.0f;
                if (active)
                {
                    const double balance = juce::jlimit (-40.0, 20.0, 10.0 * std::log10 ((band.inside + 1.0e-12) / (band.outside + 1.0e-12)));
                    // A plain running mean until the warm-up is over, a slow average afterwards.
                    const double step = heard < warmUp ? 1.0 / heard : 1.0 - referenceCoeff;
                    band.reference += step * (balance - band.reference);
                    if (heard >= warmUp)
                        target = juce::jlimit (0.0f, kMaxCutDb * amount, kSlope * (float) (balance - band.reference - kMarginDb));
                }

                const float c = target > band.cut ? attackCoeff : releaseCoeff;
                band.cut = c * band.cut + (1.0f - c) * target;
                largestCut = juce::jmax (largestCut, band.cut);
            }

            if (amount <= 0.0f && largestCut < 0.01f)
            {
                if (running)
                    resetBells();
                running = false;
                continue;
            }
            running = true;

            for (int ch = 0; ch < numChannels; ++ch)
            {
                auto* data = buffer.getWritePointer (ch);
                double x = data[n];
                for (auto& band : bands)
                    x = band.bell[(size_t) ch].process (x, -band.cut);
                data[n] = (float) x;
            }
        }

        for (int b = 0; b < kBands; ++b)
            cutDb[(size_t) b] = bands[(size_t) b].cut;
    }

private:
    static constexpr std::array<double, kBands> kFrequency { 160.0, 450.0, 3500.0 };
    static constexpr std::array<double, kBands> kQ { 0.9, 1.1, 1.0 };
    static constexpr float kMarginDb = 3.0f;
    static constexpr float kSlope = 0.8f;
    static constexpr float kMaxCutDb = 9.0f;
    static constexpr double kSilencePower = 1.0e-5;   // -50 dBFS

    struct Band
    {
        dyneq::Biquad side;
        std::array<dyneq::DynamicBellTPT, 2> bell;
        double inside = 0.0, outside = 0.0, reference = 0.0;
        float cut = 0.0f;
    };

    void resetBells()
    {
        for (int b = 0; b < kBands; ++b)
            for (auto& bell : bands[(size_t) b].bell)
            {
                bell.prepare (sr, 0.002);
                bell.setFrequencyAndQ (kFrequency[(size_t) b], kQ[(size_t) b]);
            }
    }

    double smoothing (double seconds) const { return std::exp (-1.0 / (seconds * sr)); }

    double sr = 44100.0, total = 0.0;
    double energyCoeff = 0.0, referenceCoeff = 0.0;
    float attackCoeff = 0.0f, releaseCoeff = 0.0f, amount = 0.0f;
    int channels = 0, heard = 0, warmUp = 0;
    bool running = false;

    std::array<Band, kBands> bands;
    std::array<std::atomic<float>, kBands> cutDb {};
};
