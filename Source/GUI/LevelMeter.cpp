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
    }

    void LevelMeter::setLabel(const juce::String& newLabel)
    {
        if (label != newLabel)
        {
            label = newLabel;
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

        auto area = bounds.reduced(4, 3);
        auto labelArea = area.removeFromLeft(26);
        auto clipArea = area.removeFromRight(12);
        auto valueArea = area.removeFromRight(40);
        auto barArea = area.reduced(0, 3);

        g.setColour(CrushJointsLookAndFeel::dimText);
        g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
        g.drawText(label, labelArea, juce::Justification::centredLeft, false);

        g.setColour(CrushJointsLookAndFeel::background);
        g.fillRect(barArea);
        g.setColour(CrushJointsLookAndFeel::outline);
        g.drawRect(barArea, 1);

        const float decibels = juce::Decibels::gainToDecibels(level, kMinDecibels);
        const float proportion = juce::jlimit(0.0f, 1.0f,
                                              (decibels - kMinDecibels) / -kMinDecibels);

        if (proportion > 0.0f)
        {
            auto fill = barArea.toFloat().withWidth(static_cast<float>(barArea.getWidth()) * proportion);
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
}
