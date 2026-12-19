#pragma once

#include <array>
#include <vector>
#include <juce_dsp/juce_dsp.h>
#include "EnvelopeDetector.h"

// Fermentatio: level-driven asymmetric harmonic stage.
//
// The shaper is y = (tanh(d x + b) - tanh(b)) / (d sech^2(b)), where d is a drive that
// grows with the amount and b is a bias proportional to the signal's own envelope.
// Because b follows the envelope, even-order harmonics appear in proportion to how hard
// the signal is playing and vanish as it falls quiet, while the tanh supplies odd orders.
// Dividing by d sech^2(b) makes the small-signal gain exactly one, so adding the stage
// does not change level; a one-pole high-pass removes the DC that the asymmetry creates.
//
// The shaper runs at twice the sample rate through a linear-phase half-band filter pair,
// so the harmonics it creates above the original Nyquist frequency are removed instead of
// folding back into the audible band. The dry signal is delayed by the filters' latency
// and the wet signal is blended in by the amount, so the stage is exactly the delayed
// input at zero.
//
// Grit is a second, stronger soft clip in the same oversampled path. It is applied
// relative to the signal's own envelope, so a quiet voice and a loud one break up
// alike, and it is scaled so that a sine keeps its RMS level.
class Ferment
{
public:
    static constexpr int kMaxBlock = 64;
    static constexpr float kMaxBias = 0.35f;

    void prepare (double sampleRate, int numChannels);
    void reset();

    void setAmount (float newAmount) { amount = juce::jlimit (0.0f, 1.0f, newAmount); }

    void setGrit (float newGrit);

    // Processes any block length; the stage works internally in chunks of kMaxBlock.
    void process (juce::AudioBuffer<float>& buffer);

    int getLatencySamples() const noexcept { return latency; }

private:
    void processChunk (juce::AudioBuffer<float>& buffer, int start, int length);

    int channels = 0, latency = 0;
    float amount = 0.0f, smoothedAmount = 0.0f, amountCoeff = 0.0f, dcCoeff = 0.0f;

    juce::dsp::Oversampling<float> oversampler { 2, 1, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true };
    std::array<EnvelopeDetector, 2> envelope;
    std::array<float, 2> dcIn {}, dcOut {};

    std::array<std::vector<float>, 2> dryRing;
    int ringPosition = 0;
    std::array<float, kMaxBlock> amountTrack {};
    float grit = 0.0f, smoothedGrit = 0.0f, gritDrive = 1.0f, gritMakeup = 1.0f;
    std::array<float, kMaxBlock> gritTrack {};
};
