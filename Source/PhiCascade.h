#pragma once

#include <array>
#include <cmath>
#include <juce_core/juce_core.h>

// Golden-ratio release cascade for gain reduction.
//
// Five one-pole smoothers track the requested reduction in dB. Each is phi^2 (= phi + 1)
// slower than the one before in both attack and release: 4, 10, 27, 71 and 186 ms
// attack, 20 ms to 0.94 s release. The slower ones barely move for a brief peak but
// follow sustained loudness completely. The output is the larger of the fastest smoother
// and the mean of all five: peaks are caught at the fast attack, and the length of the
// recovery is set by how long the signal has actually been loud.
class PhiCascade
{
public:
    static constexpr int kStages = 5;
    static constexpr float kPhi = 1.6180339887f;
    static constexpr float kStep = kPhi * kPhi;

    void prepare (double sampleRate, float attackSeconds = 0.004f, float releaseSeconds = 0.020f)
    {
        for (int i = 0; i < kStages; ++i)
        {
            const float scale = std::pow (kStep, (float) i);
            attack[(size_t) i] = std::exp (-1.0f / (attackSeconds * scale * (float) sampleRate));
            release[(size_t) i] = std::exp (-1.0f / (releaseSeconds * scale * (float) sampleRate));
        }
        reset();
    }

    void reset() { state.fill (0.0f); }

    // requestedDb >= 0. Returns the reduction to apply, in dB.
    float process (float requestedDb) noexcept
    {
        float mean = 0.0f;
        for (int i = 0; i < kStages; ++i)
        {
            float& s = state[(size_t) i];
            const float c = requestedDb > s ? attack[(size_t) i] : release[(size_t) i];
            s = c * s + (1.0f - c) * requestedDb;
            mean += s;
        }
        return juce::jmax (state[0], mean / (float) kStages);
    }

private:
    std::array<float, kStages> attack {}, release {}, state {};
};
