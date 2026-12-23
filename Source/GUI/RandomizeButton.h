#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

namespace CrushJoints
{
    /** Text button that distinguishes a normal click from a context-menu click,
        so Randomize can keep the left button for the action and the right
        button for its options.
    */
    class RandomizeButton : public juce::TextButton
    {
    public:
        std::function<void()> onRandomize;
        std::function<void()> onShowOptions;

    private:
        using juce::TextButton::clicked;
        void clicked(const juce::ModifierKeys& modifiers) override
        {
            if (modifiers.isPopupMenu())
            {
                if (onShowOptions != nullptr)
                    onShowOptions();

                return;
            }

            if (onRandomize != nullptr)
                onRandomize();
        }

        bool keyPressed(const juce::KeyPress& key) override
        {
            if (key.getKeyCode() == juce::KeyPress::spaceKey
                && key.getModifiers().isShiftDown())
            {
                if (onShowOptions != nullptr)
                    onShowOptions();

                return true;
            }

            return juce::TextButton::keyPressed(key);
        }
    };
}
