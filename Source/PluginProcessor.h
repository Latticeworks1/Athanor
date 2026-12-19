#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "AnalyzerFifo.h"
#include "AthanorDSP.h"

class AthanorAudioProcessor : public juce::AudioProcessor
{
public:
    AthanorAudioProcessor();
    ~AthanorAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    const AthanorDSP& getDsp() const noexcept { return dsp; }
    int getReportedLatency() const noexcept { return dsp.getLatencySamples(); }

    juce::AudioProcessorValueTreeState apvts;
    AnalyzerFifo analyzerFifo;

    static constexpr auto solveId = "solve";
    static constexpr auto coagulaId = "coagula";
    static constexpr auto spaceId = "space";
    static constexpr auto gritId = "grit";
    static constexpr auto vesselId = "vessel";

private:
    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    AthanorDSP dsp;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AthanorAudioProcessor)
};
