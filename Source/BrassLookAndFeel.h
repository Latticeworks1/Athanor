#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

class BrassLookAndFeel : public juce::LookAndFeel_V4
{
public:
    BrassLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float sliderPos,
                           float rotaryStartAngle, float rotaryEndAngle, juce::Slider&) override;

    // Faceplate, brushed grain and corner screws.
    void paintFaceplate (juce::Graphics&, juce::Rectangle<int> bounds) const;

    juce::Drawable* dial() const { return dialArt.get(); }
    juce::Drawable* lamp() const { return lampArt.get(); }
    juce::Drawable* buttonUp() const { return buttonUpArt.get(); }
    juce::Drawable* buttonDown() const { return buttonDownArt.get(); }

    // A jewel lamp: lit with the given colour at the given brightness (0-1).
    void drawLamp (juce::Graphics&, juce::Point<float> centre, float size, juce::Colour colour, float brightness) const;

private:
    std::unique_ptr<juce::Drawable> plateArt, dialArt, knobBase, capSolve, capCoagula, lampArt, screwArt, buttonUpArt, buttonDownArt;
    juce::Image grain;
};
