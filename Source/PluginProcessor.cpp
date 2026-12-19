#include "PluginProcessor.h"
#include "PluginEditor.h"

AthanorAudioProcessor::AthanorAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMETERS", createParameterLayout())
{
}

juce::AudioProcessorValueTreeState::ParameterLayout AthanorAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { solveId, 1 }, "Solve", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 30.0f,
        juce::AudioParameterFloatAttributes().withLabel ("%")));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { coagulaId, 1 }, "Coagula", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 30.0f,
        juce::AudioParameterFloatAttributes().withLabel ("%")));
    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { vesselId, 1 }, "Vessel", juce::StringArray { "Voice", "Mix" }, 0));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { spaceId, 2 }, "Space", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 25.0f,
        juce::AudioParameterFloatAttributes().withLabel ("%")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { gritId, 2 }, "Grit", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 25.0f,
        juce::AudioParameterFloatAttributes().withLabel ("%")));

    return { params.begin(), params.end() };
}

void AthanorAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    dsp.prepare (sampleRate, samplesPerBlock, getTotalNumInputChannels());
    setLatencySamples (dsp.getLatencySamples());
}

void AthanorAudioProcessor::releaseResources()
{
    dsp.reset();
}

bool AthanorAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return in == out;
}

void AthanorAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    AthanorDSP::Parameters p;
    p.solve = apvts.getRawParameterValue (solveId)->load() / 100.0f;
    p.coagula = apvts.getRawParameterValue (coagulaId)->load() / 100.0f;
    p.vessel = (int) apvts.getRawParameterValue (vesselId)->load() == 1 ? AthanorDSP::Vessel::mix : AthanorDSP::Vessel::voice;
    p.space = apvts.getRawParameterValue (spaceId)->load() / 100.0f;
    p.grit = apvts.getRawParameterValue (gritId)->load() / 100.0f;
    if (auto* playHead = getPlayHead())
        if (auto position = playHead->getPosition())
            if (auto bpm = position->getBpm())
                p.tempoBpm = *bpm;
    dsp.setParameters (p);
    dsp.processBlock (buffer);

    if (buffer.getNumChannels() > 0)
        analyzerFifo.push (buffer.getReadPointer (0),
                           buffer.getNumChannels() > 1 ? buffer.getReadPointer (1) : nullptr,
                           buffer.getNumSamples());
}

void AthanorAudioProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    dsp.processBypassed (buffer);
}

juce::AudioProcessorEditor* AthanorAudioProcessor::createEditor()
{
    return new AthanorAudioProcessorEditor (*this);
}

void AthanorAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void AthanorAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes));
    if (xml != nullptr && xml->hasTagName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new AthanorAudioProcessor();
}
