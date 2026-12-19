#include "PluginEditor.h"
#include "Layout.h"

namespace
{
    void setupKnob (juce::Slider& s, const char* name, juce::Component& parent)
    {
        s.setName (name);
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
        parent.addAndMakeVisible (s);
    }
}

AthanorAudioProcessorEditor::AthanorAudioProcessorEditor (AthanorAudioProcessor& p)
    : juce::AudioProcessorEditor (&p), audioProcessor (p), dial (p, lookAndFeel),
      voiceButton (p.apvts, AthanorAudioProcessor::vesselId, 0, "VOICE"),
      mixButton (p.apvts, AthanorAudioProcessor::vesselId, 1, "MIX")
{
    setLookAndFeel (&lookAndFeel);

    addAndMakeVisible (dial);
    setupKnob (solveSlider, "solve", *this);
    setupKnob (coagulaSlider, "coagula", *this);
    setupKnob (spaceSlider, "space", *this);
    setupKnob (gritSlider, "grit", *this);
    addAndMakeVisible (voiceButton);
    addAndMakeVisible (mixButton);

    solveAttachment = std::make_unique<SliderAttachment> (audioProcessor.apvts, AthanorAudioProcessor::solveId, solveSlider);
    coagulaAttachment = std::make_unique<SliderAttachment> (audioProcessor.apvts, AthanorAudioProcessor::coagulaId, coagulaSlider);
    spaceAttachment = std::make_unique<SliderAttachment> (audioProcessor.apvts, AthanorAudioProcessor::spaceId, spaceSlider);
    gritAttachment = std::make_unique<SliderAttachment> (audioProcessor.apvts, AthanorAudioProcessor::gritId, gritSlider);
    solveSlider.setDoubleClickReturnValue (true, 30.0);
    gritSlider.setDoubleClickReturnValue (true, 25.0);
    spaceSlider.setDoubleClickReturnValue (true, 25.0);
    coagulaSlider.setDoubleClickReturnValue (true, 30.0);

    setSize (layout::windowW, layout::windowH);
    startTimerHz (10);
}

AthanorAudioProcessorEditor::~AthanorAudioProcessorEditor()
{
    setLookAndFeel (nullptr);
}

void AthanorAudioProcessorEditor::drawValueWindow (juce::Graphics& g, juce::Point<int> knobCentre, const juce::String& text) const
{
    const juce::Rectangle<int> w = juce::Rectangle<int> (58, 19).withCentre ({ knobCentre.x, layout::valueWindowY + 9 });

    g.setColour (juce::Colour (0xff5a5348));
    g.fillRoundedRectangle (w.expanded (1).toFloat().translated (0.0f, 1.0f), 3.0f);
    g.setColour (juce::Colours::black);
    g.fillRoundedRectangle (w.expanded (1).toFloat(), 3.0f);
    juce::ColourGradient glass (juce::Colour (0xff1a1208), w.toFloat().getTopLeft(), juce::Colour (0xff050403), w.toFloat().getBottomLeft(), false);
    g.setGradientFill (glass);
    g.fillRoundedRectangle (w.toFloat(), 2.5f);

    g.setFont (brass::mono (13.0f));
    g.setColour (brass::amber.withAlpha (0.25f));
    g.drawText (text, w.translated (0, 0), juce::Justification::centred, false);
    g.setColour (brass::amber);
    g.drawText (text, w, juce::Justification::centred, false);

    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.fillRoundedRectangle (w.toFloat().withHeight (8.0f).reduced (1.0f, 0.0f), 2.0f);
}

void AthanorAudioProcessorEditor::paint (juce::Graphics& g)
{
    lookAndFeel.paintFaceplate (g, getLocalBounds());

    brass::print (g, "ATHANOR", brass::label (26.0f), 280.0f, 52.0f, 9.0f, brass::hi);
    brass::print (g, "SOLVE ET COAGULA", brass::label (8.5f, false), 280.0f, 69.0f, 3.0f, brass::ivory.withAlpha (0.7f));

    auto caption = [&] (juce::Point<int> centre, const char* name, const juce::Slider& s, juce::Colour accent)
    {
        brass::print (g, name, brass::label (11.0f), (float) centre.x, (float) layout::captionY, 3.0f, brass::ivory);
        juce::ignoreUnused (accent);
        drawValueWindow (g, centre, juce::String (juce::roundToInt ((float) s.getValue())) + "%");
    };
    caption (layout::solveCentre, "SOLVE", solveSlider, brass::teal);
    caption (layout::coagulaCentre, "COAGULA", coagulaSlider, brass::vermilion);

    brass::print (g, "VESSEL", brass::label (9.0f), 280.0f, 528.0f, 3.0f, brass::ivory.withAlpha (0.8f));

    brass::print (g, "SPACE " + juce::String (juce::roundToInt ((float) spaceSlider.getValue())) + "%", brass::label (9.0f),
                  (float) layout::spaceCentre.x, 686.0f, 2.0f, brass::ivory);

    brass::print (g, "GRIT " + juce::String (juce::roundToInt ((float) gritSlider.getValue())) + "%", brass::label (9.0f),
                  (float) layout::gritCentre.x, 686.0f, 2.0f, brass::ivory);

    const int latency = audioProcessor.getReportedLatency();
    const double sr = audioProcessor.getSampleRate() > 0.0 ? audioProcessor.getSampleRate() : 44100.0;
    brass::print (g, "LATENCY " + juce::String (latency) + " SMP   " + juce::String (1000.0 * latency / sr, 1) + " MS",
                  brass::label (7.5f, false), 280.0f, (float) layout::latencyY, 1.5f, brass::ivory.withAlpha (0.55f));
}

void AthanorAudioProcessorEditor::resized()
{
    dial.setBounds (juce::Rectangle<int> (420, 420).withCentre (layout::dialCentre.toInt()));
    solveSlider.setBounds (juce::Rectangle<int> (layout::knobSize, layout::knobSize).withCentre (layout::solveCentre));
    coagulaSlider.setBounds (juce::Rectangle<int> (layout::knobSize, layout::knobSize).withCentre (layout::coagulaCentre));

    spaceSlider.setBounds (juce::Rectangle<int> (layout::spaceSize, layout::spaceSize).withCentre (layout::spaceCentre));

    gritSlider.setBounds (juce::Rectangle<int> (layout::spaceSize, layout::spaceSize).withCentre (layout::gritCentre));

    const juce::Rectangle<int> box (72, 104);
    voiceButton.setBounds (box.withCentre ({ layout::voiceCentre.x, layout::voiceCentre.y - 12 + 12 }).withY (layout::voiceCentre.y - 52 + 12 - 12));
    mixButton.setBounds (box.withCentre ({ layout::mixCentre.x, layout::mixCentre.y }).withY (layout::mixCentre.y - 52 + 12 - 12));
}
