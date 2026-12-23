#include "ModuleFoot.h"
#include "CrushJointsLookAndFeel.h"
#include "Common/CutoffCurve.h"
#include "DSP/Distortion.h"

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
        if (! isDuotone())
            return;

        const auto valueOf = [](const juce::RangedAudioParameter* parameter)
        {
            return parameter != nullptr ? parameter->getValue() : 0.0f;
        };

        std::array<float, 2> values { valueOf(parameter1), valueOf(parameter2) };
        bool animated = false;

        switch (kind)
        {
            case Kind::gain:
            {
                std::array<float, CrushJointsAudioProcessor::kInputScopeSize> next {};
                processor.copyInputScope(next);

                if (next != scope)
                {
                    scope = next;
                    repaint();
                }

                return;
            }

            case Kind::compressor:
                values[1] = std::round(processor.getCompressorGainReductionDb() * 4.0f);
                animated = values[1] < 0.0f;
                break;

            case Kind::master:
            {
                const auto peak = processor.getOutputLevels().peak;
                values[1] = std::round(juce::Decibels::gainToDecibels(peak, -60.0f) * 2.0f);
                animated = peak > 0.001f;
                break;
            }

            case Kind::ticks:
            case Kind::distortion:
            case Kind::filter:
                break;
        }

        if (animated)
            phase = std::fmod(phase + 0.10f, 1.0f);

        if (animated || values != shownValues)
        {
            shownValues = values;
            repaint();
        }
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

        // The real transfer curves for an input from -1 to +1: the finished
        // sound, and dashed what Mech alone does to it.
        const auto makeCurve = [&bounds](float tubeAmount, float mechAmount)
        {
            constexpr int points = 64;
            juce::Path curve;

            for (int i = 0; i <= points; ++i)
            {
                const auto position = static_cast<float>(i) / static_cast<float>(points);
                const auto y = Distortion::transfer(position * 2.0f - 1.0f, tubeAmount, mechAmount);
                const juce::Point<float> point {
                    bounds.getX() + position * bounds.getWidth(),
                    bounds.getCentreY() - juce::jlimit(-1.0f, 1.0f, y) * bounds.getHeight() * 0.44f
                };

                if (i == 0)
                    curve.startNewSubPath(point);
                else
                    curve.lineTo(point);
            }

            return curve;
        };

        g.setColour(ink.withAlpha(0.25f));
        g.drawLine(bounds.getX(), bounds.getCentreY(), bounds.getRight(), bounds.getCentreY(), 1.0f);
        g.drawLine(bounds.getCentreX(), bounds.getY(), bounds.getCentreX(), bounds.getBottom(), 1.0f);

        if (mech > 0.005f && tube > 0.005f)
        {
            juce::Path dashed;
            const float dashes[] = { 4.0f, 3.0f };
            juce::PathStrokeType(1.2f).createDashedStroke(dashed, makeCurve(0.0f, mech), dashes, 2);
            g.setColour(ink.withAlpha(0.7f));
            g.fillPath(dashed);
        }

        g.setColour(ink.interpolatedWith(accent, juce::jmax(tube, mech)));
        g.strokePath(makeCurve(tube, mech), juce::PathStrokeType(2.0f,
                                                                 juce::PathStrokeType::curved,
                                                                 juce::PathStrokeType::rounded));
    }

    void ModuleFoot::paintFilter(juce::Graphics& g, juce::Rectangle<float> bounds) const
    {
        const auto ink = findColour(CrushJointsLookAndFeel::inkColourId);
        const auto cutoffNorm = parameter1 != nullptr ? parameter1->getValue() : 1.0f;
        const auto res = parameter2 != nullptr ? parameter2->getValue() : 0.0f;
        const auto cutoffHz = juce::jmax(20.0f, CutoffCurve::toHz(cutoffNorm));
        const auto q = 1.0f + 6.0f * res;

        // Full resonance peaks at +17 dB, so 0 dB needs room above it.
        const auto yFor = [&bounds](float decibels)
        {
            return juce::jmap(juce::jlimit(-30.0f, 18.0f, decibels), -30.0f, 18.0f,
                              bounds.getBottom() - 2.0f, bounds.getY() + 1.0f);
        };

        juce::Path curve;
        constexpr int points = 96;

        for (int i = 0; i <= points; ++i)
        {
            const auto t = static_cast<float>(i) / static_cast<float>(points);
            const auto frequency = 20.0f * std::pow(1000.0f, t);
            const auto ratio = frequency / cutoffHz;
            const auto r2 = ratio * ratio;
            const auto denominator = std::sqrt((1.0f - r2) * (1.0f - r2)
                                               + (ratio / q) * (ratio / q));
            const auto decibels = juce::Decibels::gainToDecibels(1.0f / juce::jmax(0.001f, denominator));
            const auto px = bounds.getX() + t * bounds.getWidth();
            const auto py = yFor(decibels);

            if (i == 0)
                curve.startNewSubPath(px, py);
            else
                curve.lineTo(px, py);
        }

        g.setColour(ink.withAlpha(0.25f));
        g.drawLine(bounds.getX(), yFor(0.0f), bounds.getRight(), yFor(0.0f), 1.0f);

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
