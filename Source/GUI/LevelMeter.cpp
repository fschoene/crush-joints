#include "LevelMeter.h"
#include "CrushJointsLookAndFeel.h"

#include <juce_audio_basics/juce_audio_basics.h>

namespace CrushJoints
{
    namespace
    {
        constexpr float kMinDecibels = -60.0f;
        constexpr int kNumSegments = 12;
        constexpr int kPeakHoldFrames = 45;
    }

    LevelMeter::LevelMeter()
    {
        setTooltip("Peak level. Click the meter to clear the clip indicator.");
        setWantsKeyboardFocus(true);
        setMouseClickGrabsKeyboardFocus(false);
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
        const float shownDb = std::abs(decibels) < 0.05f ? 0.0f : decibels;

        return juce::String(shownDb, 1) + " dB" + (clipped ? ", clipped" : "");
    }

    double LevelMeter::getNormalisedLevel() const
    {
        const float decibels = juce::Decibels::gainToDecibels(level, kMinDecibels);
        return juce::jlimit(0.0, 1.0, static_cast<double>((decibels - kMinDecibels) / -kMinDecibels));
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

    void LevelMeter::setLevel(float linearPeak)
    {
        linearPeak = juce::jmax(0.0f, linearPeak);

        if (linearPeak > peakHold)
        {
            peakHold = linearPeak;
            peakHoldFrames = kPeakHoldFrames;
        }
        else if (peakHoldFrames > 0)
        {
            --peakHoldFrames;
        }
        else
        {
            peakHold = juce::jmax(linearPeak, peakHold * 0.92f);
        }

        level = linearPeak;

        // Called 30 times per second; most calls change nothing visible.
        if (const auto next = getShown(); next != shown)
        {
            shown = next;
            repaint();
        }
    }

    juce::Rectangle<float> LevelMeter::getBarArea() const
    {
        return getLocalBounds().toFloat().reduced(6.0f, 4.0f)
                               .withTrimmedTop(14.0f).withTrimmedBottom(12.0f);
    }

    LevelMeter::Shown LevelMeter::getShown() const
    {
        const auto toNorm = [](float linear)
        {
            const float decibels = juce::Decibels::gainToDecibels(linear, kMinDecibels);
            return juce::jlimit(0.0f, 1.0f, (decibels - kMinDecibels) / -kMinDecibels);
        };

        const float decibels = juce::Decibels::gainToDecibels(level, kMinDecibels);

        Shown result;
        result.segments = juce::roundToInt(toNorm(level) * kNumSegments);
        result.decibels = juce::roundToInt(decibels);
        result.peakLine = juce::roundToInt(toNorm(peakHold) * getBarArea().getHeight());
        return result;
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
        const auto paper = findColour(CrushJointsLookAndFeel::paperColourId);
        const auto ink = findColour(CrushJointsLookAndFeel::inkColourId);
        const auto accent = findColour(CrushJointsLookAndFeel::accentColourId);
        const auto clipColour = findColour(CrushJointsLookAndFeel::clipColourId);
        const auto dim = findColour(CrushJointsLookAndFeel::dimColourId);

        auto* lookAndFeel = dynamic_cast<CrushJointsLookAndFeel*>(&getLookAndFeel());
        const auto tokens = lookAndFeel != nullptr
                                ? lookAndFeel->getTokens()
                                : uiTokensForStyle(UiStyle::risograph);

        auto bounds = getLocalBounds().toFloat().reduced(1.0f);

        g.setColour(paper);
        g.fillRoundedRectangle(bounds, tokens.cornerRadius);
        g.setColour(ink);
        g.drawRoundedRectangle(bounds, tokens.cornerRadius, tokens.borderWidth);

        // The texts use the full width; the bar is narrower.
        auto textArea = bounds.reduced(0.0f, 3.0f);
        const auto labelArea = textArea.removeFromTop(14.0f);
        const auto scaleArea = textArea.removeFromBottom(12.0f);
        const auto state = getShown();

        g.setColour(dim);
        g.setFont(uiLabelFont());
        g.drawText(label.toUpperCase(), labelArea, juce::Justification::centred, false);

        g.setColour(state.decibels > 0 ? clipColour : ink.withAlpha(0.8f));
        g.setFont(uiLabelFont());
        g.drawText((state.decibels > 0 ? "+" : "") + juce::String(state.decibels), scaleArea,
                   juce::Justification::centred, false);

        const auto barArea = getBarArea();
        g.setColour(ink.withAlpha(0.08f));
        g.fillRoundedRectangle(barArea, 2.0f);

        const auto gap = 2.0f;
        const auto segmentHeight = (barArea.getHeight() - gap * (kNumSegments - 1))
                                   / static_cast<float>(kNumSegments);

        if (segmentHeight <= 0.0f)
            return;

        for (int i = 0; i < kNumSegments; ++i)
        {
            const auto y = barArea.getBottom()
                           - static_cast<float>(i + 1) * segmentHeight
                           - static_cast<float>(i) * gap;
            auto segment = juce::Rectangle<float>(barArea.getX(), y,
                                                  barArea.getWidth(), segmentHeight);

            // The top box alone is the clip lamp.
            if (clipped && i == kNumSegments - 1)
                g.setColour(clipColour);
            else if (i < state.segments)
                g.setColour(accent);
            else
                g.setColour(ink.withAlpha(0.14f));

            g.fillRoundedRectangle(segment, 1.0f);
        }

        if (state.peakLine > 0)
        {
            const auto y = barArea.getBottom() - static_cast<float>(state.peakLine);
            g.setColour(dim);
            g.fillRect(barArea.getX(), y - 1.0f, barArea.getWidth(), 2.0f);
        }

        if (hasKeyboardFocus(true))
        {
            g.setColour(findColour(CrushJointsLookAndFeel::accentBrightColourId));
            g.drawRoundedRectangle(bounds.reduced(1.0f), tokens.cornerRadius, 2.0f);
        }
    }
}
