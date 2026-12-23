#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

namespace CrushJoints
{
    /** Preset combo box whose popup is built by the editor.

        The box keeps a flat item list so it can show the current name and
        step through presets with the arrow keys, but clicking it (or opening
        it from the keyboard or a screen reader) shows the preset browser
        from onShowPopup instead of that flat list.
    */
    class PresetSelector : public juce::ComboBox
    {
    public:
        std::function<void()> onShowPopup;

        /** Marks the shown preset as changed. */
        void setEdited(bool edited)
        {
            if (static_cast<bool>(getProperties()["edited"]) != edited)
            {
                getProperties().set("edited", edited);
                repaint();
            }
        }

        void showPopup() override
        {
            if (onShowPopup != nullptr)
                onShowPopup();
            else
                juce::ComboBox::showPopup();
        }
    };
}
