#pragma once

#include "BrassLookAndFeel.h"
#include "DialView.h"
#include "PluginProcessor.h"
#include "VesselButton.h"

class AthanorAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit AthanorAudioProcessorEditor (AthanorAudioProcessor&);
    ~AthanorAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override { repaint (0, 480, layout::windowW, layout::windowH - 480); }
    void drawValueWindow (juce::Graphics&, juce::Point<int> knobCentre, const juce::String& text) const;

    AthanorAudioProcessor& audioProcessor;
    BrassLookAndFeel lookAndFeel;

    DialView dial;
    juce::Slider solveSlider, coagulaSlider, spaceSlider, gritSlider;
    VesselButton voiceButton, mixButton;

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    std::unique_ptr<SliderAttachment> solveAttachment, coagulaAttachment, spaceAttachment, gritAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AthanorAudioProcessorEditor)
};
