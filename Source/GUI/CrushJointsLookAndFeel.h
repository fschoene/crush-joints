#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "UiTheme.h"

namespace CrushJoints
{
    /**
        Shared LookAndFeel for the two CrushJoints skins.

        Layout never depends on the skin: only colours, corner radii, border
        width, fonts and the knob/toggle rendering change. The editor keeps one
        instance and the Style button swaps the token set.
    */
    class CrushJointsLookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        enum ColourIds
        {
            paperColourId = 0x2000000,
            paper2ColourId,
            inkColourId,
            accentColourId,
            accentBrightColourId,
            clipColourId,
            dimColourId,
            dimInkColourId,
            ruleColourId,
            shadowColourId
        };

        CrushJointsLookAndFeel();
        ~CrushJointsLookAndFeel() override = default;

        void setStyle(UiStyle newStyle);
        UiStyle getStyle() const noexcept { return style; }
        const UiTokens& getTokens() const noexcept { return tokens; }

        void drawRotarySlider(juce::Graphics& g,
                              int x, int y, int width, int height,
                              float sliderPosProportional,
                              float rotaryStartAngle,
                              float rotaryEndAngle,
                              juce::Slider& slider) override;

        void drawButtonBackground(juce::Graphics& g,
                                  juce::Button& button,
                                  const juce::Colour& backgroundColour,
                                  bool shouldDrawButtonAsHighlighted,
                                  bool shouldDrawButtonAsDown) override;

        void drawButtonText(juce::Graphics& g,
                            juce::TextButton& button,
                            bool shouldDrawButtonAsHighlighted,
                            bool shouldDrawButtonAsDown) override;

        juce::Font getTextButtonFont(juce::TextButton&, int buttonHeight) override;

        void drawToggleButton(juce::Graphics& g,
                              juce::ToggleButton& button,
                              bool shouldDrawButtonAsHighlighted,
                              bool shouldDrawButtonAsDown) override;

        void drawComboBox(juce::Graphics& g,
                          int width, int height,
                          bool isButtonDown,
                          int buttonX, int buttonY, int buttonW, int buttonH,
                          juce::ComboBox& box) override;

        juce::Font getComboBoxFont(juce::ComboBox&) override;

        void drawGroupComponentOutline(juce::Graphics& g,
                                       int width, int height,
                                       const juce::String& text,
                                       const juce::Justification& justification,
                                       juce::GroupComponent& group) override;

        void drawLabel(juce::Graphics& g, juce::Label& label) override;

        // Right-click menus (knobs, Randomize) use the skin as well.
        void drawPopupMenuBackgroundWithOptions(juce::Graphics& g,
                                                int width, int height,
                                                const juce::PopupMenu::Options&) override;

        void drawPopupMenuItemWithOptions(juce::Graphics& g,
                                          const juce::Rectangle<int>& area,
                                          bool isHighlighted,
                                          const juce::PopupMenu::Item& item,
                                          const juce::PopupMenu::Options&) override;

        void drawPopupMenuSectionHeaderWithOptions(juce::Graphics& g,
                                                   const juce::Rectangle<int>& area,
                                                   const juce::String& sectionName,
                                                   const juce::PopupMenu::Options&) override;

        juce::Font getPopupMenuFont() override;
        int getPopupMenuBorderSizeWithOptions(const juce::PopupMenu::Options&) override;

    private:
        void applyColours();
        void drawFocusRing(juce::Graphics& g, juce::Rectangle<float> bounds) const;
        void drawGrainOverlay(juce::Graphics& g, juce::Rectangle<float> bounds) const;

        UiStyle style = UiStyle::risograph;
        UiTokens tokens = uiTokensForStyle(UiStyle::risograph);
    };
}
