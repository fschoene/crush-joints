#include "LevelMeter.h"
#include "CrushJointsLookAndFeel.h"

#include <juce_audio_basics/juce_audio_basics.h>

namespace CrushJoints
{
    namespace
    {
        constexpr float kMinDecibels = -60.0f;
        const juce::Colour kClipColour { 0xffe05a5a };
    }

    LevelMeter::LevelMeter()
    {
        setTooltip("Peak level. Click the red clip light to reset it.");
        setWantsKeyboardFocus(true);
        setTitle("Level meter");
        setDescription("Peak level meter");
        setHelpText("Click or press Space to clear the clip indicator.");
    }

    void LevelMeter::setLabel(const juce::String& newLabel)
    {
        if (label != newLabel)
        {
            label = newLabel;
            setTitle(label + " level");
            setDescription("Peak level of the " + label.toLowerCase() + " signal");
            repaint();
        }
    }

    juce::String LevelMeter::getLevelText() const
    {
        const float decibels = juce::Decibels::gainToDecibels(level, kMinDecibels);
        const float shownDb = decibels > -0.05f ? 0.0f : decibels;

        return juce::String(shownDb, 1) + " dB" + (clipped ? ", clipped" : "");
    }

    double LevelMeter::getNormalisedLevel() const
    {
        const float decibels = juce::Decibels::gainToDecibels(level, kMinDecibels);
        return juce::jlimit(0.0f, 1.0f, (decibels - kMinDecibels) / -kMinDecibels);
    }

    bool LevelMeter::keyPressed(const juce::KeyPress& key)
    {
        if (key == juce::KeyPress::spaceKey || key == juce::KeyPress::returnKey)
        {
            if (onClipReset != nullptr)
                onClipReset();

            return true;
        }

        return false;
    }

    void LevelMeter::setOrientation(Orientation newOrientation)
    {
        if (orientation != newOrientation)
        {
            orientation = newOrientation;
            repaint();
        }
    }

    void LevelMeter::setLevel(float linearPeak)
    {
        linearPeak = juce::jmax(0.0f, linearPeak);

        if (std::abs(linearPeak - level) > 0.0005f)
        {
            level = linearPeak;
            repaint();
        }
    }

    void LevelMeter::setClipped(bool shouldShowClip)
    {
        if (clipped != shouldShowClip)
        {
            clipped = shouldShowClip;
            repaint();
        }
    }

    void LevelMeter::setClipResetCallback(std::function<void()> callback)
    {
        onClipReset = std::move(callback);
    }

    namespace
    {
        class LevelMeterValue final : public juce::AccessibilityValueInterface
        {
        public:
            explicit LevelMeterValue(LevelMeter& meterToUse) : meter(meterToUse) {}

            bool isReadOnly() const override { return true; }
            double getCurrentValue() const override { return meter.getNormalisedLevel(); }
            juce::String getCurrentValueAsString() const override { return meter.getLevelText(); }
            void setValue(double) override {}
            void setValueAsString(const juce::String&) override {}

            AccessibleValueRange getRange() const override
            {
                return { { 0.0, 1.0 }, 0.01 };
            }

        private:
            LevelMeter& meter;
        };
    }

    std::unique_ptr<juce::AccessibilityHandler> LevelMeter::createAccessibilityHandler()
    {
        return std::make_unique<juce::AccessibilityHandler>(
            *this,
            juce::AccessibilityRole::progressBar,
            juce::AccessibilityActions(),
            juce::AccessibilityHandler::Interfaces { std::make_unique<LevelMeterValue>(*this) });
    }

    void LevelMeter::mouseDown(const juce::MouseEvent&)
    {
        if (onClipReset != nullptr)
            onClipReset();
    }

    void LevelMeter::paint(juce::Graphics& g)
    {
        auto bounds = getLocalBounds().reduced(1);

        g.setColour(CrushJointsLookAndFeel::panel);
        g.fillRoundedRectangle(bounds.toFloat(), 3.0f);
        g.setColour(CrushJointsLookAndFeel::outline);
        g.drawRoundedRectangle(bounds.toFloat(), 3.0f, 1.0f);

        const float decibels = juce::Decibels::gainToDecibels(level, kMinDecibels);
        const float proportion = juce::jlimit(0.0f, 1.0f,
                                              (decibels - kMinDecibels) / -kMinDecibels);

        g.setColour(CrushJointsLookAndFeel::dimText);
        g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));

        if (orientation == Orientation::vertical)
        {
            auto area = bounds.reduced(3, 4);
            auto clipArea = area.removeFromTop(10);
            auto labelArea = area.removeFromBottom(13);
            auto valueArea = area.removeFromBottom(12);
            auto barArea = area;

            g.setColour(CrushJointsLookAndFeel::background);
            g.fillRect(barArea);
            g.setColour(CrushJointsLookAndFeel::outline);
            g.drawRect(barArea, 1);

            if (proportion > 0.0f)
            {
                auto fill = barArea.toFloat().withTrimmedTop(
                    static_cast<float>(barArea.getHeight()) * (1.0f - proportion));
                juce::ColourGradient gradient(CrushJointsLookAndFeel::accent, 0.0f,
                                              static_cast<float>(barArea.getBottom()),
                                              kClipColour, 0.0f,
                                              static_cast<float>(barArea.getY()), false);
                g.setGradientFill(gradient);
                g.fillRect(fill);
            }

            g.setColour(CrushJointsLookAndFeel::outline.withAlpha(0.6f));
            for (float tick : { 0.25f, 0.5f, 0.75f })
            {
                const auto y = static_cast<float>(barArea.getBottom())
                               - static_cast<float>(barArea.getHeight()) * tick;
                g.drawHorizontalLine(juce::roundToInt(y),
                                     static_cast<float>(barArea.getX()),
                                     static_cast<float>(barArea.getRight()));
            }

            g.setColour(CrushJointsLookAndFeel::dimText);
            g.drawText(label, labelArea, juce::Justification::centred, false);
            g.setFont(juce::Font(juce::FontOptions(9.0f, juce::Font::bold)));
            g.drawText(juce::String(decibels > -0.05f ? 0.0f : decibels, 0),
                       valueArea, juce::Justification::centred, false);
            g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));

            auto led = juce::Rectangle<float>(static_cast<float>(clipArea.getCentreX()) - 4.0f,
                                              static_cast<float>(clipArea.getY()) + 1.0f, 8.0f, 8.0f);
            g.setColour(clipped ? kClipColour : CrushJointsLookAndFeel::outline);
            g.fillEllipse(led);
        }
        else
        {
            auto area = bounds.reduced(4, 3);
            auto labelArea = area.removeFromLeft(26);
            auto clipArea = area.removeFromRight(12);
            auto valueArea = area.removeFromRight(40);
            auto barArea = area.reduced(0, 3);

            g.drawText(label, labelArea, juce::Justification::centredLeft, false);

            g.setColour(CrushJointsLookAndFeel::background);
            g.fillRect(barArea);
            g.setColour(CrushJointsLookAndFeel::outline);
            g.drawRect(barArea, 1);

            if (proportion > 0.0f)
            {
                auto fill = barArea.toFloat().withWidth(
                    static_cast<float>(barArea.getWidth()) * proportion);
                juce::ColourGradient gradient(CrushJointsLookAndFeel::accent, 0.0f, 0.0f,
                                              kClipColour, static_cast<float>(barArea.getWidth()), 0.0f,
                                              false);
                g.setGradientFill(gradient);
                g.fillRect(fill);
            }

            g.setColour(CrushJointsLookAndFeel::dimText);
            const float shownDb = decibels > -0.05f ? 0.0f : decibels;
            g.drawText(juce::String(shownDb, 1) + " dB", valueArea,
                       juce::Justification::centredRight, false);

            g.setColour(clipped ? kClipColour : CrushJointsLookAndFeel::outline);
            g.fillEllipse(clipArea.reduced(2).toFloat());
        }

        if (hasKeyboardFocus(true))
        {
            g.setColour(CrushJointsLookAndFeel::accentBright);
            g.drawRoundedRectangle(bounds.toFloat().reduced(1.0f), 3.0f, 2.0f);
        }
    }
}
