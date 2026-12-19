#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "BrassLookAndFeel.h"
#include "Layout.h"

// A brass push-button with a pilot lamp that selects one option of a choice parameter.
class VesselButton : public juce::Button
{
public:
    VesselButton (juce::AudioProcessorValueTreeState& apvts, const char* parameterId, int optionIndex, const juce::String& caption)
        : juce::Button (caption),
          param (dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (parameterId))),
          index (optionIndex), text (caption),
          attachment (*param, [this] (float) { repaint(); }, nullptr)
    {
        attachment.sendInitialUpdate();
    }

    void clicked() override { attachment.setValueAsCompleteGesture ((float) index); }

    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        auto* lnf = dynamic_cast<BrassLookAndFeel*> (&getLookAndFeel());
        if (lnf == nullptr)
            return;

        const bool on = param->getIndex() == index;
        const float w = (float) getWidth();

        lnf->drawLamp (g, { w * 0.5f, 12.0f }, 20.0f, brass::amber, on ? 1.0f : 0.0f);

        const juce::Point<float> centre { w * 0.5f, 52.0f };
        const float size = (float) layout::buttonSize;
        juce::DropShadow (juce::Colours::black.withAlpha (on || down ? 0.35f : 0.7f), on || down ? 4 : 9, { 0, on || down ? 1 : 4 })
            .drawForPath (g, [&] { juce::Path p; p.addEllipse (centre.x - size * 0.45f, centre.y - size * 0.45f, size * 0.9f, size * 0.9f); return p; }());

        auto* art = (on || down) ? lnf->buttonDown() : lnf->buttonUp();
        art->drawWithin (g, juce::Rectangle<float> (size, size).withCentre (centre.translated (0.0f, on || down ? 1.0f : 0.0f)),
                         juce::RectanglePlacement::stretchToFit, 1.0f);

        if (highlighted && ! on)
        {
            g.setColour (juce::Colours::white.withAlpha (0.08f));
            g.fillEllipse (juce::Rectangle<float> (size * 0.8f, size * 0.8f).withCentre (centre));
        }

        brass::print (g, text, brass::label (9.0f), w * 0.5f, 98.0f, 2.0f, on ? brass::hi : brass::ivory.withAlpha (0.8f));
    }

private:
    juce::AudioParameterChoice* param;
    int index;
    juce::String text;
    juce::ParameterAttachment attachment;
};
