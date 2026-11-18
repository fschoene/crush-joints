#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace CrushJoints
{
    /** Rotary slider that reports a right-click instead of starting a drag. */
    class KnobSlider : public juce::Slider
    {
    public:
        std::function<void()> onRightClick;

        void mouseDown(const juce::MouseEvent& event) override
        {
            if (event.mods.isPopupMenu())
            {
                if (onRightClick != nullptr)
                    onRightClick();

                return;
            }

            juce::Slider::mouseDown(event);
        }
    };
}
