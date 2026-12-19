#include "DialView.h"
#include "Layout.h"

namespace
{
    constexpr float kPi = juce::MathConstants<float>::pi;

    juce::Path circlePath (juce::Point<float> c, float r)
    {
        juce::Path p;
        p.addEllipse (c.x - r, c.y - r, 2.0f * r, 2.0f * r);
        return p;
    }
}

DialView::DialView (AthanorAudioProcessor& p, BrassLookAndFeel& l)
    : processor (p), lnf (l), history ((size_t) kFftSize, 0.0f), fftData ((size_t) kFftSize * 2, 0.0f), scratch (8192, 0.0f)
{
    startTimerHz (30);
}

std::array<float, DialView::kOperations> DialView::operationActivity() const
{
    const auto& d = processor.getDsp();

    float cut = 0.0f;
    for (int b = 0; b < AthanorDSP::kBands; ++b)
        cut += -d.getBandReductionDb (b);
    cut /= (float) AthanorDSP::kBands;

    const float outputDb = d.getOutputDb();
    const float coagula = processor.apvts.getRawParameterValue (AthanorAudioProcessor::coagulaId)->load() / 100.0f;
    return { juce::jlimit (0.0f, 1.0f, d.getGateReductionDb() / 12.0f),                     // Calcinatio: gate
             juce::jlimit (0.0f, 1.0f, cut / 3.0f),                                         // Solutio: resonance dissolver
             juce::jlimit (0.0f, 1.0f, d.getCompressionDb() / 10.0f),                       // Separatio: compressor
             juce::jlimit (0.0f, 1.0f, std::abs (d.getLevelGainDb()) / 10.0f),              // Conjunctio: leveller
             juce::jlimit (0.0f, 1.0f, (outputDb + 40.0f) / 40.0f * coagula * 1.6f),        // Fermentatio: harmonics
             juce::jlimit (0.0f, 1.0f, d.getAirBoostDb() / DynamicAir::kMaxBoostDb),        // Distillatio: air
             juce::jlimit (0.0f, 1.0f, (outputDb + 6.0f) / 5.0f) };                         // Coagulatio: limiter
}

void DialView::timerCallback()
{
    const int pulled = processor.analyzerFifo.pull (scratch.data(), (int) scratch.size());
    if (pulled > 0)
    {
        const int take = juce::jmin (pulled, kFftSize), keep = kFftSize - take;
        std::move (history.begin() + take, history.end(), history.begin());
        std::copy_n (scratch.begin() + (pulled - take), take, history.begin() + keep);
    }

    analyse (processor.getSampleRate() > 0.0 ? processor.getSampleRate() : 44100.0);

    const auto target = operationActivity();
    for (size_t i = 0; i < lamp.size(); ++i)
        lamp[i] = target[i] > lamp[i] ? target[i] : lamp[i] * 0.9f + target[i] * 0.1f;

    const float out = juce::jlimit (0.0f, 1.0f, (processor.getDsp().getOutputDb() + 50.0f) / 50.0f);
    pulse = out > pulse ? out : pulse * 0.88f + out * 0.12f;

    repaint();
}

void DialView::analyse (double sampleRate)
{
    std::copy (history.begin(), history.end(), fftData.begin());
    std::fill (fftData.begin() + kFftSize, fftData.end(), 0.0f);
    window.multiplyWithWindowingTable (fftData.data(), (size_t) kFftSize);
    fft.performFrequencyOnlyForwardTransform (fftData.data());

    const double binHz = sampleRate / kFftSize, nyquist = sampleRate * 0.5;
    const auto& d = processor.getDsp();
    auto edge = [] (int i) { return kLowHz * std::pow (kHighHz / kLowHz, (double) i / kLines); };

    for (int i = 0; i < kLines; ++i)
    {
        const double lo = edge (i), hi = edge (i + 1);
        float mag = 0.0f;
        if (lo < nyquist)
        {
            const int b0 = (int) std::floor (lo / binHz), b1 = juce::jmin (kFftSize / 2 - 1, (int) std::ceil (hi / binHz));
            if (b1 > b0)
                for (int b = b0; b <= b1; ++b) mag = juce::jmax (mag, fftData[(size_t) b]);
            else
            {
                const double pos = std::sqrt (lo * hi) / binHz;
                const int b = juce::jlimit (0, kFftSize / 2 - 2, (int) pos);
                const float t = (float) (pos - b);
                mag = fftData[(size_t) b] * (1.0f - t) + fftData[(size_t) b + 1] * t;
            }
        }

        const float db = juce::Decibels::gainToDecibels (mag * 4.0f / (float) kFftSize, -kFloorDb);
        const float target = juce::jlimit (0.0f, 1.0f, (db + kFloorDb) / kFloorDb);
        float& l = level[(size_t) i];
        l = target > l ? target : juce::jmax (target, l - 1.4f / kFloorDb);

        float& p = peak[(size_t) i];
        int& hold = peakHold[(size_t) i];
        if (l >= p) { p = l; hold = 16; }
        else if (hold > 0) --hold;
        else p = juce::jmax (l, p - 0.7f / kFloorDb);

        // Map onto the suppressor's reduction bands (log-spaced from 40 Hz to Nyquist).
        const double centre = std::sqrt (lo * hi);
        const double bandPos = std::log (juce::jmax (40.0, centre) / 40.0) / std::log (nyquist / 40.0) * AthanorDSP::kBands;
        const float cutDb = -d.getBandReductionDb (juce::jlimit (0, AthanorDSP::kBands - 1, (int) bandPos));
        dissolved[(size_t) i] = dissolved[(size_t) i] * 0.8f + 0.2f * cutDb;
    }
}

void DialView::paint (juce::Graphics& g)
{
    const auto c = layout::dialCentre - getPosition().toFloat();

    juce::DropShadow (juce::Colours::black.withAlpha (0.75f), 26, { 0, 10 }).drawForPath (g, circlePath (c, 188.0f));
    lnf.dial()->drawWithin (g, juce::Rectangle<float> (layout::dialSize, layout::dialSize).withCentre (c),
                            juce::RectanglePlacement::stretchToFit, 1.0f);

    g.saveState();
    g.reduceClipRegion (juce::Rectangle<int> ((int) (c.x - layout::faceRadius), (int) (c.y - layout::faceRadius),
                                              (int) (layout::faceRadius * 2.0f), (int) (layout::faceRadius * 2.0f)));

    // Warm glow behind the hub that follows the programme level.
    {
        juce::ColourGradient core (brass::amber.withAlpha (0.10f + 0.30f * pulse), c, brass::amber.withAlpha (0.0f),
                                   c.translated (70.0f, 0.0f), true);
        g.setGradientFill (core);
        g.fillEllipse (juce::Rectangle<float> (140.0f, 140.0f).withCentre (c));
    }

    // Radial spectrum: low frequencies at the top, rising down both sides.
    const float step = kPi / (float) kLines;
    for (int i = 0; i < kLines; ++i)
    {
        const float a = -kPi * 0.5f + ((float) i + 0.5f) * step;
        const float lvl = level[(size_t) i];
        const float r0 = layout::petalInner, r1 = r0 + 1.5f + lvl * (layout::petalLength - 1.5f);
        const float ghost = juce::jmin (layout::petalLength * 0.8f, dissolved[(size_t) i] * 1.8f);
        const float pr = r0 + 2.0f + peak[(size_t) i] * (layout::petalLength - 2.0f);

        for (int side = 0; side < 2; ++side)
        {
            const float sx = side == 0 ? 1.0f : -1.0f;
            auto at = [&] (float r) { return juce::Point<float> (c.x + sx * std::cos (a) * r, c.y + std::sin (a) * r); };

            g.setColour (brass::amber.withAlpha (0.16f + 0.1f * lvl));
            g.drawLine ({ at (r0), at (r1) }, 4.2f);
            g.setColour (brass::amber.interpolatedWith (juce::Colour (0xffffeeb8), lvl).withAlpha (0.55f + 0.45f * lvl));
            g.drawLine ({ at (r0), at (r1) }, 1.9f);

            if (ghost > 0.6f)
            {
                g.setColour (brass::teal.withAlpha (0.9f));
                g.drawLine ({ at (r1 + 1.5f), at (r1 + 1.5f + ghost) }, 1.2f);
            }

            g.setColour (brass::ivory.withAlpha (0.9f));
            g.fillEllipse (juce::Rectangle<float> (2.4f, 2.4f).withCentre (at (pr)));
        }
    }

    // Frequency scale on the right-hand side.
    g.setFont (brass::label (8.0f));
    for (auto [hz, text] : { std::pair<double, const char*> { 50.0, "50" }, { 100.0, "100" }, { 200.0, "200" }, { 500.0, "500" },
                             { 1000.0, "1k" }, { 2000.0, "2k" }, { 5000.0, "5k" }, { 10000.0, "10k" } })
    {
        const float a = -kPi * 0.5f + kPi * (float) (std::log (hz / kLowHz) / std::log (kHighHz / kLowHz));
        const juce::Point<float> p { c.x + std::cos (a) * layout::labelRadius, c.y + std::sin (a) * layout::labelRadius };
        g.setColour (juce::Colours::black.withAlpha (0.7f));
        g.drawText (text, juce::Rectangle<float> (26.0f, 10.0f).withCentre (p.translated (0.0f, 1.0f)), juce::Justification::centred, false);
        g.setColour (brass::ivory.withAlpha (0.8f));
        g.drawText (text, juce::Rectangle<float> (26.0f, 10.0f).withCentre (p), juce::Justification::centred, false);
    }

    // Glass: a sheen from the upper left and a soft inner shadow at the rim.
    {
        juce::ColourGradient sheen (juce::Colours::white.withAlpha (0.16f), c.translated (-120.0f, -140.0f),
                                    juce::Colours::white.withAlpha (0.0f), c.translated (10.0f, -10.0f), false);
        g.setGradientFill (sheen);
        g.fillEllipse (juce::Rectangle<float> (layout::faceRadius * 2.0f, layout::faceRadius * 2.0f).withCentre (c));

        g.setColour (juce::Colours::black.withAlpha (0.4f));
        g.drawEllipse (juce::Rectangle<float> (layout::faceRadius * 2.0f - 6.0f, layout::faceRadius * 2.0f - 6.0f).withCentre (c), 7.0f);
    }
    g.restoreState();

    // Jewel lamps set into the bezel, one per operation: Solve in teal, Coagula in amber.
    for (int i = 0; i < kOperations; ++i)
    {
        const float a = -kPi * 0.5f + 2.0f * kPi * (float) i / (float) kOperations;
        const juce::Point<float> p { c.x + std::cos (a) * layout::bezelMid, c.y + std::sin (a) * layout::bezelMid };
        lnf.drawLamp (g, p, 17.0f, i < 2 ? brass::teal : brass::amber, lamp[(size_t) i]);
    }
}
