#pragma once

#include <array>
#include <vector>
#include <juce_dsp/juce_dsp.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "BrassLookAndFeel.h"
#include "PluginProcessor.h"

// The glass dial: a radial spectrum of the output, mirrored left and right, with the part
// Solutio dissolved drawn as teal tips beyond each line, a frequency scale engraved on the
// ring, and a jewel lamp on the bezel for each of the seven operations.
class DialView : public juce::Component, private juce::Timer
{
public:
    DialView (AthanorAudioProcessor&, BrassLookAndFeel&);
    ~DialView() override { stopTimer(); }

    void paint (juce::Graphics&) override;

private:
    static constexpr int kFftOrder = 11;
    static constexpr int kFftSize = 1 << kFftOrder;
    static constexpr int kLines = 60;   // per side
    static constexpr float kFloorDb = 78.0f;
    static constexpr int kOperations = 7;
    static constexpr double kLowHz = 30.0, kHighHz = 18000.0;

    void timerCallback() override;
    void analyse (double sampleRate);
    std::array<float, kOperations> operationActivity() const;

    AthanorAudioProcessor& processor;
    BrassLookAndFeel& lnf;

    juce::dsp::FFT fft { kFftOrder };
    juce::dsp::WindowingFunction<float> window { (size_t) kFftSize, juce::dsp::WindowingFunction<float>::hann };
    std::vector<float> history, fftData, scratch;

    std::array<float, kLines> level {}, peak {}, dissolved {};
    std::array<int, kLines> peakHold {};
    std::array<float, kOperations> lamp {};
    float pulse = 0.0f;
};
