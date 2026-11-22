#include "ModuleFoot.h"
#include "CrushJointsLookAndFeel.h"
#include "Common/CutoffCurve.h"

#include <cmath>

namespace CrushJoints
{
    ModuleFoot::ModuleFoot(Kind footKind, CrushJointsAudioProcessor& processorToUse)
        : kind(footKind), processor(processorToUse)
    {
        setInterceptsMouseClicks(false, false);
        setTitle("Module activity");
    }

    void ModuleFoot::setParameters(juce::RangedAudioParameter* first,
                                   juce::RangedAudioParameter* second)
    {
        parameter1 = first;
        parameter2 = second;
        repaint();
    }

    bool ModuleFoot::isDuotone() const
    {
        if (auto* lookAndFeel = dynamic_cast<CrushJointsLookAndFeel*>(&getLookAndFeel()))
            return lookAndFeel->getStyle() == UiStyle::duotone;

        return false;
    }

    void ModuleFoot::tick()
    {
        phase += 0.10f;

        if (phase >= 1.0f)
            phase -= 1.0f;

        if (isDuotone())
            repaint();
    }

    void ModuleFoot::paint(juce::Graphics& g)
    {
        auto bounds = getLocalBounds().toFloat().reduced(1.0f);

        if (bounds.getWidth() <= 1.0f || bounds.getHeight() <= 1.0f)
            return;

        if (! isDuotone())
        {
            paintTicks(g, bounds);
            return;
        }

        switch (kind)
        {
            case Kind::gain:        paintGain(g, bounds); break;
            case Kind::distortion:  paintDistortion(g, bounds); break;
            case Kind::filter:      paintFilter(g, bounds); break;
            case Kind::compressor:  paintCompressor(g, bounds); break;
            case Kind::master:      paintMaster(g, bounds); break;
            case Kind::ticks:       paintTicks(g, bounds); break;
        }
    }

    void ModuleFoot::paintTicks(juce::Graphics& g, juce::Rectangle<float> bounds) const
    {
        const auto ink = findColour(CrushJointsLookAndFeel::inkColourId);

        g.setColour(ink.withAlpha(0.35f));

        for (float x = bounds.getX() + 2.0f; x < bounds.getRight(); x += 7.0f)
            g.fillRect(x, bounds.getY(), 2.0f, bounds.getHeight());
    }

    void ModuleFoot::paintGain(juce::Graphics& g, juce::Rectangle<float> bounds) const
    {
        const auto ink = findColour(CrushJointsLookAndFeel::inkColourId);

        std::array<float, CrushJointsAudioProcessor::kInputScopeSize> scope {};
        processor.copyInputScope(scope);

        juce::Path wave;
        const auto centreY = bounds.getCentreY();
        const auto scale = bounds.getHeight() * 0.42f;

        for (int i = 0; i < CrushJointsAudioProcessor::kInputScopeSize; ++i)
        {
            const auto x = bounds.getX()
                           + bounds.getWidth()
                                 * static_cast<float>(i)
                                 / static_cast<float>(CrushJointsAudioProcessor::kInputScopeSize - 1);
            const auto y = centreY - juce::jlimit(-1.0f, 1.0f, scope[static_cast<size_t>(i)]) * scale;

            if (i == 0)
                wave.startNewSubPath(x, y);
            else
                wave.lineTo(x, y);
        }

        g.setColour(ink);
        g.strokePath(wave, juce::PathStrokeType(1.8f,
                                                juce::PathStrokeType::curved,
                                                juce::PathStrokeType::rounded));

        g.setColour(ink.withAlpha(0.25f));
        g.drawLine(bounds.getX(), centreY, bounds.getRight(), centreY, 1.0f);
    }

    void ModuleFoot::paintDistortion(juce::Graphics& g, juce::Rectangle<float> bounds) const
    {
        const auto ink = findColour(CrushJointsLookAndFeel::inkColourId);
        const auto accent = findColour(CrushJointsLookAndFeel::accentColourId);
        const auto tube = parameter1 != nullptr ? parameter1->getValue() : 0.0f;
        const auto mech = parameter2 != nullptr ? parameter2->getValue() : 0.0f;
        const auto drive = juce::jlimit(0.0f, 1.0f, 0.5f * (tube + mech));
        const auto amount = 1.0f + drive * 7.0f;

        g.setColour(ink.withAlpha(0.25f));
        g.drawLine(bounds.getX(), bounds.getBottom() - 2.0f,
                   bounds.getRight(), bounds.getBottom() - 2.0f, 1.0f);

        auto transfer = [&bounds, amount](float xNorm)
        {
            const auto x = xNorm * 2.0f - 1.0f;
            const auto y = std::tanh(x * amount) / std::tanh(amount);
            return bounds.getCentreY() - y * bounds.getHeight() * 0.42f;
        };

        juce::Path base;

        for (int i = 0; i <= 48; ++i)
        {
            const auto xNorm = static_cast<float>(i) / 48.0f;
            const auto px = bounds.getX() + xNorm * bounds.getWidth();
            const auto py = transfer(xNorm);

            if (i == 0)
                base.startNewSubPath(px, py);
            else
                base.lineTo(px, py);
        }

        g.setColour(ink);
        g.strokePath(base, juce::PathStrokeType(2.0f,
                                                juce::PathStrokeType::curved,
                                                juce::PathStrokeType::rounded));

        // Tube: a high-frequency ripple whose depth follows the Tube drive,
        // suggesting the extra upper harmonics.
        if (tube > 0.005f)
        {
            juce::Path tubeCurve;

            for (int i = 0; i <= 96; ++i)
            {
                const auto xNorm = static_cast<float>(i) / 96.0f;
                const auto envelope = 1.0f - 0.35f * std::abs(xNorm * 2.0f - 1.0f);
                const auto ripple = tube * 0.10f * envelope
                                    * std::sin(xNorm * juce::MathConstants<float>::twoPi * 9.0f
                                               + phase * juce::MathConstants<float>::twoPi * 2.0f);
                const auto px = bounds.getX() + xNorm * bounds.getWidth();
                const auto py = transfer(xNorm) - ripple * bounds.getHeight();

                if (i == 0)
                    tubeCurve.startNewSubPath(px, py);
                else
                    tubeCurve.lineTo(px, py);
            }

            g.setColour(accent.withAlpha(0.55f + 0.45f * tube));
            g.strokePath(tubeCurve, juce::PathStrokeType(1.3f,
                                                         juce::PathStrokeType::curved,
                                                         juce::PathStrokeType::rounded));
        }

        // Mech: a progressively harder transfer curve, drawn dashed so both
        // modifications stay readable at the same time.
        if (mech > 0.005f)
        {
            const auto hardness = 1.0f + mech * 3.5f;
            const auto exponent = amount * hardness;

            juce::Path mechCurve;

            for (int i = 0; i <= 48; ++i)
            {
                const auto xNorm = static_cast<float>(i) / 48.0f;
                const auto x = xNorm * 2.0f - 1.0f;
                const auto y = std::tanh(x * exponent) / std::tanh(exponent);
                const auto px = bounds.getX() + xNorm * bounds.getWidth();
                const auto py = bounds.getCentreY() - y * bounds.getHeight() * 0.42f;

                if (i == 0)
                    mechCurve.startNewSubPath(px, py);
                else
                    mechCurve.lineTo(px, py);
            }

            juce::Path dashed;
            const float dashes[] = { 4.0f, 3.0f };
            juce::PathStrokeType(1.2f).createDashedStroke(dashed, mechCurve, dashes, 2);

            g.setColour(ink.withAlpha(0.35f + 0.45f * mech));
            g.fillPath(dashed);
        }
    }

    void ModuleFoot::paintFilter(juce::Graphics& g, juce::Rectangle<float> bounds) const
    {
        const auto ink = findColour(CrushJointsLookAndFeel::inkColourId);
        const auto cutoffNorm = parameter1 != nullptr ? parameter1->getValue() : 1.0f;
        const auto res = parameter2 != nullptr ? parameter2->getValue() : 0.0f;
        const auto cutoffHz = juce::jmax(20.0f, CutoffCurve::toHz(cutoffNorm));
        const auto q = 1.0f + 6.0f * res;

        juce::Path curve;
        constexpr int points = 64;

        for (int i = 0; i <= points; ++i)
        {
            const auto t = static_cast<float>(i) / static_cast<float>(points);
            const auto frequency = 20.0f * std::pow(1000.0f, t);
            const auto ratio = frequency / cutoffHz;
            const auto r2 = ratio * ratio;
            const auto denominator = std::sqrt((1.0f - r2) * (1.0f - r2)
                                               + (ratio / q) * (ratio / q));
            const auto magnitude = juce::jlimit(0.0f, 1.4f, 1.0f / juce::jmax(0.001f, denominator));
            const auto px = bounds.getX() + t * bounds.getWidth();
            const auto py = bounds.getBottom() - juce::jlimit(0.0f, 1.0f, magnitude) * bounds.getHeight() * 0.9f;

            if (i == 0)
                curve.startNewSubPath(px, py);
            else
                curve.lineTo(px, py);
        }

        g.setColour(ink.withAlpha(0.25f));
        g.drawLine(bounds.getX(), bounds.getBottom() - 2.0f,
                   bounds.getRight(), bounds.getBottom() - 2.0f, 1.0f);

        g.setColour(ink);
        g.strokePath(curve, juce::PathStrokeType(2.0f,
                                                 juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));
    }

    void ModuleFoot::paintCompressor(juce::Graphics& g, juce::Rectangle<float> bounds) const
    {
        const auto accent = findColour(CrushJointsLookAndFeel::accentColourId);
        const auto reductionDb = -processor.getCompressorGainReductionDb();
        const auto amount = juce::jlimit(0.0f, 1.0f, reductionDb / 24.0f);

        constexpr int bars = 5;
        const auto gap = 5.0f;
        const auto barWidth = (bounds.getWidth() - gap * (bars - 1)) / static_cast<float>(bars);

        for (int i = 0; i < bars; ++i)
        {
            const auto pulse = 0.92f + 0.08f * std::sin(phase * juce::MathConstants<float>::twoPi
                                                       + static_cast<float>(i) * 0.8f);
            const auto height = bounds.getHeight()
                                * juce::jlimit(0.12f, 1.0f,
                                               (0.22f + 0.74f * amount
                                                * (1.0f - 0.12f * static_cast<float>(i))) * pulse);

            auto bar = juce::Rectangle<float>(bounds.getX() + static_cast<float>(i) * (barWidth + gap),
                                              bounds.getBottom() - height,
                                              barWidth, height);
            g.setColour(accent.withAlpha(0.55f + 0.45f * amount));
            g.fillRoundedRectangle(bar, 2.0f);
        }
    }

    void ModuleFoot::paintMaster(juce::Graphics& g, juce::Rectangle<float> bounds) const
    {
        const auto accent = findColour(CrushJointsLookAndFeel::accentColourId);
        const auto levels = processor.getOutputLevels();
        const auto db = juce::Decibels::gainToDecibels(levels.peak, -60.0f);
        const auto norm = juce::jlimit(0.0f, 1.0f, (db + 60.0f) / 60.0f);
        const auto mix = parameter1 != nullptr ? parameter1->getValue() : 1.0f;
        const auto bloom = 0.75f + 0.25f * std::sin(phase * juce::MathConstants<float>::twoPi);

        static constexpr float xs[] = { 18, 30, 42, 54, 66, 78, 90, 102, 32, 58, 84, 46 };
        static constexpr float ys[] = { 30, 24, 28, 18, 24, 14, 22, 26, 34, 32, 32, 12 };

        for (int i = 0; i < 12; ++i)
        {
            const auto x = bounds.getX() + xs[i] / 120.0f * bounds.getWidth();
            const auto y = bounds.getY() + ys[i] / 40.0f * bounds.getHeight();
            const auto radius = 1.4f + 2.0f * norm;

            g.setColour(accent.withAlpha((0.10f + 0.90f * mix)
                                         * (0.35f + 0.65f * norm) * bloom));
            g.fillEllipse(x - radius, y - radius, radius * 2.0f, radius * 2.0f);
        }
    }
}
