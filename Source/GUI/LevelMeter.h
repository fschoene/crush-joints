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

        enum class Orientation { horizontal, vertical };

        void setLabel(const juce::String& newLabel);
        void setOrientation(Orientation newOrientation);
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
        juce::String label { "IN" };
        Orientation orientation = Orientation::horizontal;
        float level = 0.0f;
        bool clipped = false;
        std::function<void()> onClipReset;
    };
}
