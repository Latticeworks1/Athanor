#pragma once

#include <array>
#include <memory>
#include <vector>
#include <juce_dsp/juce_dsp.h>

// Solutio: masking-referenced spectral resonance dissolver.
//
// Overlapping 1024-point frames are analysed with a Hann window. Every bin has two
// reference levels. The first is its local floor: the mean log level of the bins within
// 12 bins of it, leaving out its own window mainlobe (3 bins either side), so that a
// narrow peak is judged against what surrounds it. The second is the masking exerted by
// the rest of the spectrum. The joint spectrum is grouped into half-Bark bands at least
// four bins wide; band energy is spread across the Bark axis with Schroeder's asymmetric
// spreading function, so low-frequency energy masks the region above it far more than
// the reverse, then lowered by an offset that moves from 5.5 dB for noise-like frames to
// 14.5 dB + z for tonal ones (z is the Bark value, tonality measured by spectral
// flatness). The adjacent bands are left out of this sum because they carry the window
// leakage of the bin itself. The larger of the two references is the bin's threshold. A
// bin is pulled back only by the amount it exceeds that threshold plus a tolerance, so
// resonances, harshness and sibilance that nothing else in the signal hides are
// reduced, and peaks that a louder neighbour already masks are left alone. There are no band
// settings. The mask is computed from both channels together and applied to both, so
// the stereo image is untouched.
//
// Latency is kLatency samples (frame length minus one).
class ResonanceSuppressor
{
public:
    static constexpr int kOrder = 10;
    static constexpr int kSize = 1 << kOrder;
    static constexpr int kHop = kSize / 4;
    static constexpr int kLatency = kSize - 1;
    static constexpr int kBands = 32;

    void prepare (double sampleRate, int numChannels);
    void reset();

    // amount: 0-1. At 0 the mask is exactly unity (output is the delayed input).
    // sibilanceBoost raises the sensitivity above 4 kHz, where vocals turn harsh.
    void setAmount (float newAmount) { amount = juce::jlimit (0.0f, 1.0f, newAmount); }
    void setSibilanceBoost (bool enabled) { sibilance = enabled; }

    void process (juce::AudioBuffer<float>& buffer);

    // Mean reduction in dB (<= 0) of each of kBands log-spaced bands, for display.
    float getBandReductionDb (int band) const noexcept { return bandCut[(size_t) band].load(); }

private:
    void processFrame();

    double sr = 44100.0;
    int channels = 0;
    float amount = 0.0f;
    bool sibilance = false;

    juce::dsp::FFT fft { kOrder };
    std::vector<float> window;

    struct Channel
    {
        std::array<float, kSize> input {};
        std::array<float, kSize> output {};
        std::array<float, 2 * kSize> frame {};
    };
    std::array<Channel, 2> chan;

    long long inputCount = 0;
    int hopCounter = 0;

    static constexpr int kMaxBarkBands = 64;
    int barkBands = 0;
    std::vector<int> binBand;                       // half-Bark band of each bin
    std::vector<float> spread;                      // linear spreading gain, [maskee][masker]
    std::array<float, kMaxBarkBands> bandCentre {}, bandPower {}, thresholdDb {};
    std::array<int, kMaxBarkBands> bandBins {};

    std::array<float, kSize / 2 + 1> logPower {}, cut {}, smoothedCut {};
    std::array<float, kSize / 2 + 2> prefix {};
    std::array<int, kBands + 1> bandEdges {};

    std::array<std::atomic<float>, kBands> bandCut;
};
