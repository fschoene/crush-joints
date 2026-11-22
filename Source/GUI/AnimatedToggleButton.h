#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace CrushJoints
{
    /** ToggleButton whose switch knob slides between its two positions. */
    class AnimatedToggleButton : public juce::ToggleButton,
                                 private juce::Timer
    {
    public:
        AnimatedToggleButton() = default;

        float getTogglePosition() const noexcept { return position; }

    private:
        void buttonStateChanged() override
        {
            juce::ToggleButton::buttonStateChanged();

            target = getToggleState() ? 1.0f : 0.0f;

            if (! initialised)
            {
                initialised = true;
                position = target;
                return;
            }

            startTimerHz(60);
        }

        void timerCallback() override
        {
            const auto delta = target - position;

            if (std::abs(delta) < 0.01f)
            {
                position = target;
                stopTimer();
            }
            else
            {
                position += delta * 0.28f;
            }

            repaint();
        }

        float position = 0.0f;
        float target = 0.0f;
        bool initialised = false;
    };
}
