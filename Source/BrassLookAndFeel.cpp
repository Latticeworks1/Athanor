#include "BrassLookAndFeel.h"
#include "Layout.h"
#include <BinaryData.h>

namespace
{
    std::unique_ptr<juce::Drawable> load (const char* data, int size)
    {
        return juce::Drawable::createFromImageData (data, (size_t) size);
    }

    juce::Path circle (juce::Point<float> c, float r)
    {
        juce::Path p;
        p.addEllipse (c.x - r, c.y - r, 2.0f * r, 2.0f * r);
        return p;
    }
}

BrassLookAndFeel::BrassLookAndFeel()
    : plateArt (load (BinaryData::plate_svg, BinaryData::plate_svgSize)),
      dialArt (load (BinaryData::dial_svg, BinaryData::dial_svgSize)),
      knobBase (load (BinaryData::knob_base_svg, BinaryData::knob_base_svgSize)),
      capSolve (load (BinaryData::knob_cap_solve_svg, BinaryData::knob_cap_solve_svgSize)),
      capCoagula (load (BinaryData::knob_cap_coagula_svg, BinaryData::knob_cap_coagula_svgSize)),
      lampArt (load (BinaryData::lamp_svg, BinaryData::lamp_svgSize)),
      screwArt (load (BinaryData::screw_svg, BinaryData::screw_svgSize)),
      buttonUpArt (load (BinaryData::button_up_svg, BinaryData::button_up_svgSize)),
      buttonDownArt (load (BinaryData::button_down_svg, BinaryData::button_down_svgSize))
{
    // Brushed-metal grain: thousands of faint horizontal streaks, generated once.
    constexpr int w = layout::windowW * 2, h = layout::windowH * 2;
    grain = juce::Image (juce::Image::ARGB, w, h, true);
    juce::Graphics g (grain);
    juce::Random rng (42);
    for (int i = 0; i < 9000; ++i)
    {
        g.setColour ((rng.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha (0.01f + rng.nextFloat() * 0.045f));
        g.fillRect (rng.nextInt (w), rng.nextInt (h), 40 + rng.nextInt (420), 1);
    }
}

void BrassLookAndFeel::paintFaceplate (juce::Graphics& g, juce::Rectangle<int> bounds) const
{
    plateArt->drawWithin (g, bounds.toFloat(), juce::RectanglePlacement::stretchToFit, 1.0f);
    g.drawImage (grain, bounds.toFloat());

    // Corner screws, each slot turned a different way.
    const float turns[] = { 0.4f, 1.9f, 1.1f, 2.7f };
    int i = 0;
    for (auto p : { juce::Point<float> (30, 30), { (float) bounds.getWidth() - 30, 30 },
                    { 30, (float) bounds.getHeight() - 30 }, { (float) bounds.getWidth() - 30, (float) bounds.getHeight() - 30 } })
    {
        juce::DropShadow (juce::Colours::black.withAlpha (0.6f), 4, { 1, 2 }).drawForPath (g, circle (p, 8.0f));
        g.saveState();
        g.addTransform (juce::AffineTransform::rotation (turns[i++], p.x, p.y));
        screwArt->drawWithin (g, juce::Rectangle<float> (18.0f, 18.0f).withCentre (p), juce::RectanglePlacement::stretchToFit, 1.0f);
        g.restoreState();
    }
}

void BrassLookAndFeel::drawLamp (juce::Graphics& g, juce::Point<float> c, float size, juce::Colour colour, float brightness) const
{
    lampArt->drawWithin (g, juce::Rectangle<float> (size, size).withCentre (c), juce::RectanglePlacement::stretchToFit, 1.0f);

    const float domeR = size * (8.6f / 28.0f);
    if (brightness > 0.01f)
    {
        juce::ColourGradient glow (colour.withAlpha (0.55f * brightness), c, colour.withAlpha (0.0f), c.translated (size * 1.1f, 0.0f), true);
        g.setGradientFill (glow);
        g.fillEllipse (juce::Rectangle<float> (size * 2.2f, size * 2.2f).withCentre (c));

        juce::ColourGradient dome (colour.brighter (0.6f).withAlpha (0.35f + 0.65f * brightness), c.translated (-domeR * 0.3f, -domeR * 0.35f),
                                   colour.darker (0.5f).withAlpha (0.35f + 0.65f * brightness), c.translated (domeR, domeR), true);
        g.setGradientFill (dome);
        g.fillEllipse (juce::Rectangle<float> (domeR * 2.0f, domeR * 2.0f).withCentre (c));
    }

    // Glass highlight.
    g.setColour (juce::Colours::white.withAlpha (0.35f));
    g.fillEllipse (juce::Rectangle<float> (domeR * 0.9f, domeR * 0.55f).withCentre (c.translated (-domeR * 0.35f, -domeR * 0.5f)));
}

void BrassLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float pos,
                                         float startAngle, float endAngle, juce::Slider& slider)
{
    const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat();
    const auto c = bounds.getCentre();
    const float s = bounds.getWidth() / 170.0f;
    const bool isSolve = slider.getName() == "solve";
    const auto enamel = isSolve ? brass::teal : (slider.getName() == "space" || slider.getName() == "grit") ? brass::amber : brass::vermilion;

    // Seat for the knob.
    juce::DropShadow (juce::Colours::black.withAlpha (0.7f), 14, { 0, 5 }).drawForPath (g, circle (c, 80.0f * s));
    knobBase->drawWithin (g, bounds, juce::RectanglePlacement::stretchToFit, 1.0f);

    // Inlaid value arc: a dark channel, filled with lit enamel up to the current value.
    const float arcR = 59.0f * s;
    juce::Path track, lit;
    track.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
    lit.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startAngle, startAngle + pos * (endAngle - startAngle), true);
    g.setColour (juce::Colours::black.withAlpha (0.85f));
    g.strokePath (track, juce::PathStrokeType (4.4f * s, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (juce::Colour (0xff4a443b));
    g.strokePath (track, juce::PathStrokeType (1.0f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
    if (pos > 0.002f)
    {
        g.setColour (enamel.withAlpha (0.28f));
        g.strokePath (lit, juce::PathStrokeType (9.0f * s, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (enamel);
        g.strokePath (lit, juce::PathStrokeType (3.2f * s, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (enamel.brighter (0.7f).withAlpha (0.8f));
        g.strokePath (lit, juce::PathStrokeType (1.0f * s, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // The knob: shadow, then the machined cap turning with the value.
    const float capSize = 117.0f * s;
    juce::DropShadow (juce::Colours::black.withAlpha (0.75f), 12, { 2, 7 }).drawForPath (g, circle (c, capSize * 0.5f * 0.96f));
    g.saveState();
    g.addTransform (juce::AffineTransform::rotation (startAngle + pos * (endAngle - startAngle), c.x, c.y));
    (isSolve ? capSolve : capCoagula)->drawWithin (g, juce::Rectangle<float> (capSize, capSize).withCentre (c),
                                                  juce::RectanglePlacement::stretchToFit, 1.0f);
    g.restoreState();

    // Lighting that does not turn with the knob: a soft specular and a rim catch-light.
    const float capR = capSize * 0.5f;
    g.saveState();
    g.reduceClipRegion (juce::Rectangle<int> ((int) bounds.getX(), (int) bounds.getY(), width, height));
    juce::Path clip = circle (c, capR * 0.97f);
    g.reduceClipRegion (clip);
    juce::ColourGradient spec (juce::Colours::white.withAlpha (0.42f), c.translated (-capR * 0.35f, -capR * 0.42f),
                               juce::Colours::white.withAlpha (0.0f), c.translated (capR * 0.35f, capR * 0.2f), true);
    g.setGradientFill (spec);
    g.fillEllipse (juce::Rectangle<float> (capR * 2.0f, capR * 2.0f).withCentre (c));
    g.setColour (juce::Colours::black.withAlpha (0.28f));
    g.fillEllipse (juce::Rectangle<float> (capR * 1.6f, capR * 1.0f).withCentre (c.translated (capR * 0.45f, capR * 0.75f)));
    g.restoreState();
}
