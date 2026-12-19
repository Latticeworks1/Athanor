#pragma once

#include <juce_graphics/juce_graphics.h>

// Fixed pixel layout of the editor; the SVG assets are authored at these sizes.
namespace layout
{
    constexpr int windowW = 560, windowH = 830;

    inline const juce::Point<float> dialCentre { 280.0f, 274.0f };
    constexpr float dialSize = 400.0f, faceRadius = 165.0f, bezelMid = 183.5f;
    constexpr float petalInner = 66.0f, petalLength = 42.0f, labelRadius = 117.0f;

    constexpr int knobSize = 150;
    inline const juce::Point<int> solveCentre { 112, 606 }, coagulaCentre { 448, 606 };
    constexpr int captionY = 494, valueWindowY = 502;

    constexpr int spaceSize = 100;
    inline const juce::Point<int> spaceCentre { 376, 748 }, gritCentre { 184, 748 };
    constexpr int latencyY = 812;

    inline const juce::Point<int> voiceCentre { 246, 592 }, mixCentre { 314, 592 };
    constexpr int buttonSize = 52;
}

namespace brass
{
    const juce::Colour hi { 0xfff6e3a6 };
    const juce::Colour mid { 0xffc9a24e };
    const juce::Colour lo { 0xff6f511a };
    const juce::Colour ivory { 0xffefe6cc };
    const juce::Colour amber { 0xffffa63a };
    const juce::Colour teal { 0xff2fd6c4 };
    const juce::Colour vermilion { 0xffe0502e };

    inline juce::Font label (float height, bool bold = true)
    {
        return juce::Font (juce::FontOptions (juce::Font::getDefaultSansSerifFontName(), height, bold ? juce::Font::bold : juce::Font::plain));
    }

    inline juce::Font mono (float height)
    {
        return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), height, juce::Font::bold));
    }

    // Printed lettering with a faint shadow, tracked out and centred on x.
    inline void print (juce::Graphics& g, const juce::String& text, juce::Font font, float centreX, float baselineY,
                       float tracking, juce::Colour colour = ivory)
    {
        std::vector<float> widths;
        float total = 0.0f;
        for (auto ch : text)
        {
            juce::GlyphArrangement ga;
            ga.addLineOfText (font, juce::String::charToString (ch), 0.0f, 0.0f);
            widths.push_back (ch == ' ' ? font.getHeight() * 0.35f : ga.getBoundingBox (0, -1, true).getWidth());
            total += widths.back() + tracking;
        }
        total -= tracking;

        for (int pass = 0; pass < 2; ++pass)
        {
            float x = centreX - total * 0.5f;
            int i = 0;
            g.setColour (pass == 0 ? juce::Colours::black.withAlpha (0.7f) : colour);
            g.setFont (font);
            for (auto ch : text)
            {
                g.drawSingleLineText (juce::String::charToString (ch), (int) std::round (x), (int) std::round (baselineY) + (pass == 0 ? 1 : 0));
                x += widths[(size_t) i++] + tracking;
            }
        }
    }
}
