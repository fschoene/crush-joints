#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace CrushJoints
{
    /**
        Compact peak meter for the input or output signal.

        The processor supplies a decaying linear peak and a latched clip flag.
        Clicking the meter clears the clip indicators.
    */
    class LevelMeter : public juce::Component,
                       public juce::SettableTooltipClient
    {
    public:
        LevelMeter();
        ~LevelMeter() override = default;

        void setLabel(const juce::String& newLabel);
        void setLevel(float linearPeak);
        void setClipped(bool shouldShowClip);
        void setClipResetCallback(std::function<void()> callback);

        void paint(juce::Graphics&) override;
        void mouseDown(const juce::MouseEvent&) override;
        bool keyPressed(const juce::KeyPress&) override;
        std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

        float getLevel() const noexcept { return level; }
        juce::String getLevelText() const;
        double getNormalisedLevel() const;

    private:
        /** What paint() draws, in whole pixels and segments. */
        struct Shown
        {
            int segments = 0;
            int decibels = -60;
            int peakLine = 0;

            bool operator!=(const Shown& other) const noexcept
            {
                return segments != other.segments || decibels != other.decibels
                       || peakLine != other.peakLine;
            }
        };

        Shown getShown() const;
        juce::Rectangle<float> getBarArea() const;

        Shown shown;
        juce::String label { "IN" };
        float level = 0.0f;
        float peakHold = 0.0f;
        int peakHoldFrames = 0;
        bool clipped = false;
        std::function<void()> onClipReset;
    };
}
