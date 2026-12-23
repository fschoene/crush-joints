#include "CrushJointsLookAndFeel.h"
#include "AnimatedToggleButton.h"

#include <cmath>

namespace CrushJoints
{
    namespace
    {
        // Armed controls pulse until a controller arrives.
        float getMidiLearnPulse()
        {
            const auto phase = std::fmod(juce::Time::getMillisecondCounterHiRes() * 0.007,
                                         juce::MathConstants<double>::twoPi);
            return 0.85f + 0.15f * static_cast<float>(std::sin(phase));
        }
    }

    CrushJointsLookAndFeel::CrushJointsLookAndFeel()
    {
        applyColours();
    }

    void CrushJointsLookAndFeel::setStyle(UiStyle newStyle)
    {
        style = newStyle;
        tokens = uiTokensForStyle(style);
        applyColours();
    }

    void CrushJointsLookAndFeel::applyColours()
    {
        setColour(paperColourId, tokens.paper);
        setColour(paper2ColourId, tokens.paper2);
        setColour(inkColourId, tokens.ink);
        setColour(accentColourId, tokens.accent);
        setColour(accentBrightColourId, tokens.accent.brighter(0.12f));
        setColour(clipColourId, tokens.clip);
        setColour(dimColourId, tokens.dim);
        setColour(dimInkColourId, tokens.dimInk);
        setColour(ruleColourId, tokens.ink);
        setColour(shadowColourId, tokens.ink);

        setColour(juce::Slider::rotarySliderFillColourId, tokens.accent);
        setColour(juce::Slider::rotarySliderOutlineColourId, tokens.ink);
        setColour(juce::Slider::thumbColourId, tokens.accent);
        setColour(juce::Slider::trackColourId, tokens.accent);
        setColour(juce::Slider::backgroundColourId, tokens.paper);
        setColour(juce::Slider::textBoxTextColourId, tokens.ink);
        setColour(juce::Slider::textBoxBackgroundColourId, tokens.paper);
        setColour(juce::Slider::textBoxOutlineColourId, tokens.ink);
        setColour(juce::Slider::textBoxHighlightColourId, tokens.accent.withAlpha(0.3f));

        setColour(juce::Label::textColourId, tokens.ink);
        setColour(juce::Label::backgroundColourId, juce::Colours::transparentBlack);
        setColour(juce::Label::outlineColourId, juce::Colours::transparentBlack);

        setColour(juce::TextButton::buttonColourId, tokens.paper);
        setColour(juce::TextButton::buttonOnColourId, tokens.accent);
        setColour(juce::TextButton::textColourOffId, tokens.ink);
        setColour(juce::TextButton::textColourOnId, tokens.ink);

        setColour(juce::ToggleButton::textColourId, tokens.ink);
        setColour(juce::ToggleButton::tickColourId, tokens.accent);
        setColour(juce::ToggleButton::tickDisabledColourId, tokens.dimInk);

        setColour(juce::ComboBox::backgroundColourId, tokens.paper);
        setColour(juce::ComboBox::textColourId, tokens.ink);
        setColour(juce::ComboBox::outlineColourId, tokens.ink);
        setColour(juce::ComboBox::arrowColourId, tokens.accent);
        setColour(juce::ComboBox::buttonColourId, tokens.paper);

        setColour(juce::GroupComponent::outlineColourId, tokens.ink);
        setColour(juce::GroupComponent::textColourId, tokens.ink);

        setColour(juce::PopupMenu::backgroundColourId, tokens.paper);
        setColour(juce::PopupMenu::textColourId, tokens.ink);
        setColour(juce::PopupMenu::headerTextColourId, tokens.accentText);
        setColour(juce::PopupMenu::highlightedBackgroundColourId, tokens.ink);
        setColour(juce::PopupMenu::highlightedTextColourId, tokens.paper);

        setColour(juce::AlertWindow::backgroundColourId, tokens.paper);
        setColour(juce::AlertWindow::textColourId, tokens.ink);
        setColour(juce::AlertWindow::outlineColourId, tokens.ink);
        // While a value box is edited. The defaults are white on our paper.
        setColour(juce::Label::textWhenEditingColourId, tokens.ink);
        setColour(juce::Label::backgroundWhenEditingColourId, tokens.paper);
        setColour(juce::Label::outlineWhenEditingColourId, tokens.accent);
        setColour(juce::CaretComponent::caretColourId, tokens.accentText);

        setColour(juce::TextEditor::backgroundColourId, tokens.paper2);
        setColour(juce::TextEditor::textColourId, tokens.ink);
        setColour(juce::TextEditor::outlineColourId, tokens.ink);
        setColour(juce::TextEditor::focusedOutlineColourId, tokens.accent);
        setColour(juce::TextEditor::highlightColourId, tokens.accent.withAlpha(0.3f));
        setColour(juce::TextEditor::highlightedTextColourId, tokens.ink);

        setColour(juce::ScrollBar::thumbColourId, tokens.ink.withAlpha(0.45f));
        setColour(juce::ScrollBar::trackColourId, juce::Colours::transparentBlack);
        setColour(juce::ListBox::backgroundColourId, tokens.paper);
        setColour(juce::ListBox::outlineColourId, tokens.ink);
        setColour(juce::ListBox::textColourId, tokens.ink);

        setColour(juce::TooltipWindow::backgroundColourId, tokens.ink);
        setColour(juce::TooltipWindow::textColourId, tokens.paper);
        setColour(juce::TooltipWindow::outlineColourId, tokens.ink);

        setColour(juce::ResizableWindow::backgroundColourId, tokens.paper2);
    }

    void CrushJointsLookAndFeel::drawFocusRing(juce::Graphics& g,
                                               juce::Rectangle<float> bounds) const
    {
        juce::Path outline;
        outline.addRoundedRectangle(bounds.reduced(1.0f), 4.0f);

        juce::Path dashed;
        const float dashLengths[] = { 3.0f, 3.0f };
        juce::PathStrokeType(1.5f).createDashedStroke(dashed, outline, dashLengths, 2);

        g.setColour(tokens.accent);
        g.fillPath(dashed);
    }

    void CrushJointsLookAndFeel::drawRotarySlider(juce::Graphics& g,
                                                  int x, int y, int width, int height,
                                                  float sliderPosProportional,
                                                  float rotaryStartAngle,
                                                  float rotaryEndAngle,
                                                  juce::Slider& slider)
    {
        auto bounds = juce::Rectangle<int>(x, y, width, height).toFloat().reduced(4.0f);
        const auto radius = juce::jmin(bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const auto centre = bounds.getCentre();
        const auto lineWidth = juce::jmax(2.4f, radius * 0.11f);
        const auto arcRadius = radius - lineWidth * 0.55f;
        const auto bodyRadius = juce::jmax(2.0f, arcRadius - lineWidth * 1.15f);

        const auto angle = rotaryStartAngle
                         + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);

        const auto trackColour = slider.isEnabled()
                                   ? tokens.ink.withAlpha(0.25f)
                                   : tokens.dimInk.withAlpha(0.45f);
        const auto fillColour = slider.isEnabled()
                                  ? tokens.accent
                                  : tokens.dimInk.withAlpha(0.6f);

        juce::Path track;
        track.addCentredArc(centre.x, centre.y, arcRadius, arcRadius, 0.0f,
                            rotaryStartAngle, rotaryEndAngle, true);
        g.setColour(trackColour);
        g.strokePath(track, juce::PathStrokeType(lineWidth,
                                                 juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));

        if (sliderPosProportional > 0.0001f)
        {
            juce::Path valueArc;
            valueArc.addCentredArc(centre.x, centre.y, arcRadius, arcRadius, 0.0f,
                                   rotaryStartAngle, angle, true);
            g.setColour(fillColour);
            g.strokePath(valueArc, juce::PathStrokeType(lineWidth,
                                                        juce::PathStrokeType::curved,
                                                        juce::PathStrokeType::rounded));
        }

        const bool hover = slider.isMouseOverOrDragging();

        if (tokens.filledKnob)
        {
            g.setColour(hover ? tokens.ink.brighter(0.10f) : tokens.ink);
            g.fillEllipse(centre.x - bodyRadius, centre.y - bodyRadius,
                          bodyRadius * 2.0f, bodyRadius * 2.0f);
        }
        else
        {
            g.setColour(hover ? tokens.paper2 : tokens.paper);
            g.fillEllipse(centre.x - bodyRadius, centre.y - bodyRadius,
                          bodyRadius * 2.0f, bodyRadius * 2.0f);
            g.setColour(tokens.ink);
            g.drawEllipse(centre.x - bodyRadius, centre.y - bodyRadius,
                          bodyRadius * 2.0f, bodyRadius * 2.0f, 2.0f);
        }

        juce::Path pointer;
        const auto pointerWidth = juce::jmax(2.0f, bodyRadius * 0.10f);
        pointer.addRoundedRectangle(-pointerWidth * 0.5f,
                                    -bodyRadius * 0.82f,
                                    pointerWidth,
                                    bodyRadius * 0.56f,
                                    pointerWidth * 0.5f);
        pointer.applyTransform(juce::AffineTransform::rotation(angle).translated(centre));

        g.setColour(tokens.filledKnob ? tokens.paper : tokens.ink);
        g.fillPath(pointer);

        if (static_cast<bool>(slider.getProperties()["midiLearn"]))
        {
            g.setColour(tokens.accent.withAlpha(getMidiLearnPulse()));
            g.drawEllipse(juce::Rectangle<int>(x, y, width, height).toFloat().reduced(1.5f),
                          2.5f);
        }

        if (slider.hasKeyboardFocus(true))
            drawFocusRing(g, juce::Rectangle<int>(x, y, width, height).toFloat());
    }

    void CrushJointsLookAndFeel::drawButtonBackground(juce::Graphics& g,
                                                      juce::Button& button,
                                                      const juce::Colour&,
                                                      bool shouldDrawButtonAsHighlighted,
                                                      bool shouldDrawButtonAsDown)
    {
        auto bounds = button.getLocalBounds().toFloat().reduced(1.0f);
        const bool isOn = button.getToggleState();
        const bool isEnabled = button.isEnabled();
        const bool primary = tokens.filledPrimaryButton
                             && button.getComponentID() == "randomize";
        const bool isYolo = isOn && button.getComponentID() == "randomize";

        auto fill = ! isEnabled ? tokens.paper2
                                : ((isOn || primary) ? tokens.accent : tokens.paper);

        if (shouldDrawButtonAsDown)
            fill = fill.darker(0.08f);
        else if (shouldDrawButtonAsHighlighted)
            fill = (isOn || primary) ? fill.brighter(0.08f) : tokens.paper2;

        const auto radius = tokens.buttonRadius;

        if (isYolo)
        {
            juce::Graphics::ScopedSaveState state(g);
            juce::Path clip;
            clip.addRoundedRectangle(bounds, radius);
            g.reduceClipRegion(clip);

            g.setColour(tokens.ink);
            g.fillRect(bounds);
            g.setColour(tokens.accent);

            for (float sx = bounds.getX() - bounds.getHeight();
                 sx < bounds.getRight() + bounds.getHeight();
                 sx += 15.0f)
            {
                g.drawLine(sx, bounds.getBottom(),
                           sx + bounds.getHeight(), bounds.getY(),
                           7.0f);
            }
        }
        else
        {
            g.setColour(fill);
            g.fillRoundedRectangle(bounds, radius);
        }

        g.setColour(! isEnabled ? tokens.dimInk
                                : (isYolo ? tokens.ink
                                          : ((isOn || primary) ? tokens.accent : tokens.ink)));
        g.drawRoundedRectangle(bounds, radius, tokens.borderWidth);

        if (button.hasKeyboardFocus(true))
            drawFocusRing(g, bounds);
    }

    void CrushJointsLookAndFeel::drawButtonText(juce::Graphics& g,
                                                juce::TextButton& button,
                                                bool,
                                                bool)
    {
        const bool primary = tokens.filledPrimaryButton
                             && button.getComponentID() == "randomize";

        const bool isYolo = button.getToggleState() && button.getComponentID() == "randomize";

        g.setFont(getTextButtonFont(button, button.getHeight()));
        g.setColour(isYolo ? tokens.paper
                    : button.isEnabled()
                        ? button.findColour((button.getToggleState() || primary)
                                                ? juce::TextButton::textColourOnId
                                                : juce::TextButton::textColourOffId)
                        : tokens.dimInk);

        const bool hasSwatch = button.getComponentID() == "style";
        auto bounds = button.getLocalBounds().toFloat();
        const auto text = button.getButtonText().toUpperCase();

        if (hasSwatch)
        {
            const auto textWidth = juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), text);
            auto textArea = juce::Rectangle<float>(bounds.getCentreX() - textWidth * 0.5f,
                                                   bounds.getY(), textWidth + 1.0f,
                                                   bounds.getHeight());
            g.drawText(text, textArea, juce::Justification::centredLeft, false);

            g.setColour(tokens.accent);
            g.fillRoundedRectangle(textArea.getX() - 13.0f,
                                   bounds.getCentreY() - 4.0f, 8.0f, 8.0f, 1.5f);
        }
        else
        {
            g.drawText(text, bounds.reduced(4.0f, 0.0f),
                       juce::Justification::centred, false);
        }
    }

    juce::Font CrushJointsLookAndFeel::getTextButtonFont(juce::TextButton&, int)
    {
        return uiButtonFont();
    }

    void CrushJointsLookAndFeel::drawToggleButton(juce::Graphics& g,
                                                  juce::ToggleButton& button,
                                                  bool shouldDrawButtonAsHighlighted,
                                                  bool shouldDrawButtonAsDown)
    {
        auto bounds = button.getLocalBounds().toFloat().reduced(1.0f);
        const bool on = button.getToggleState();
        const bool labelFirst = static_cast<bool>(button.getProperties()["labelFirst"]);

        float position = on ? 1.0f : 0.0f;

        if (auto* animated = dynamic_cast<const AnimatedToggleButton*>(&button))
            position = animated->getTogglePosition();

        constexpr float switchWidth = 44.0f;
        constexpr float switchHeight = 22.0f;

        auto switchArea = labelFirst ? bounds.removeFromRight(switchWidth)
                                     : bounds.removeFromLeft(switchWidth);

        if (labelFirst)
            bounds.removeFromRight(6.0f);
        else
            bounds.removeFromLeft(6.0f);

        switchArea = switchArea.withSizeKeepingCentre(switchWidth, switchHeight);

        const auto trackRadius = tokens.pillToggles ? switchHeight * 0.5f
                                                    : tokens.cornerRadius;

        auto trackFill = tokens.paper2.interpolatedWith(tokens.accent, position);

        if (shouldDrawButtonAsDown)
            trackFill = trackFill.darker(0.08f);
        else if (shouldDrawButtonAsHighlighted)
            trackFill = trackFill.brighter(0.08f);

        g.setColour(trackFill);
        g.fillRoundedRectangle(switchArea, trackRadius);
        g.setColour(tokens.ink);
        g.drawRoundedRectangle(switchArea, trackRadius, tokens.borderWidth);

        const auto knobSize = switchHeight - 4.0f;
        const auto travel = switchArea.getWidth() - knobSize - 4.0f;
        const auto knobX = switchArea.getX() + 2.0f + travel * position;
        auto knob = juce::Rectangle<float>(knobX, switchArea.getCentreY() - knobSize * 0.5f,
                                           knobSize, knobSize);

        g.setColour(tokens.ink.interpolatedWith(tokens.paper, position));
        g.fillRoundedRectangle(knob, tokens.pillToggles ? knobSize * 0.5f : 1.5f);

        g.setColour(button.isEnabled() ? tokens.ink : tokens.dimInk);
        g.setFont(uiLabelFont());
        g.drawText(button.getButtonText().toUpperCase(), bounds,
                   juce::Justification::centredLeft, false);

        if (static_cast<bool>(button.getProperties()["midiLearn"]))
        {
            g.setColour(tokens.accent.withAlpha(getMidiLearnPulse()));
            g.drawRoundedRectangle(button.getLocalBounds().toFloat().reduced(1.0f), 4.0f, 2.5f);
        }

        if (button.hasKeyboardFocus(true))
            drawFocusRing(g, button.getLocalBounds().toFloat());
    }

    void CrushJointsLookAndFeel::drawComboBox(juce::Graphics& g,
                                              int width, int height,
                                              bool isButtonDown,
                                              int buttonX, int buttonY,
                                              int buttonW, int buttonH,
                                              juce::ComboBox& box)
    {
        juce::ignoreUnused(buttonX, buttonY, buttonW, buttonH);

        auto bounds = juce::Rectangle<int>(0, 0, width, height).toFloat().reduced(1.0f);
        g.setColour(isButtonDown ? tokens.paper2 : tokens.paper);
        g.fillRoundedRectangle(bounds, tokens.buttonRadius);
        g.setColour(tokens.ink);
        g.drawRoundedRectangle(bounds, tokens.buttonRadius, tokens.borderWidth);

        const auto arrow = juce::Rectangle<float>(static_cast<float>(width) - 20.0f, 0.0f,
                                                  14.0f, static_cast<float>(height));
        juce::Path path;
        path.addTriangle(arrow.getX(), arrow.getCentreY() - 2.0f,
                         arrow.getRight(), arrow.getCentreY() - 2.0f,
                         arrow.getCentreX(), arrow.getCentreY() + 4.0f);
        g.setColour(box.isEnabled() ? tokens.accent : tokens.dimInk);
        g.fillPath(path);

        // A dot marks a preset whose settings were changed.
        if (static_cast<bool>(box.getProperties()["edited"]))
        {
            g.setColour(tokens.accent);
            g.fillEllipse(arrow.getX() - 10.0f, arrow.getCentreY() - 3.0f, 6.0f, 6.0f);
        }

        if (box.hasKeyboardFocus(true))
            drawFocusRing(g, bounds);
    }

    juce::Font CrushJointsLookAndFeel::getComboBoxFont(juce::ComboBox&)
    {
        return uiLabelFont(10.5f);
    }

    void CrushJointsLookAndFeel::drawGroupComponentOutline(juce::Graphics& g,
                                                           int width, int height,
                                                           const juce::String& text,
                                                           const juce::Justification&,
                                                           juce::GroupComponent& group)
    {
        auto bounds = juce::Rectangle<int>(0, 0, width, height).toFloat();
        const bool bypassed = static_cast<bool>(group.getProperties()["bypassed"]);

        g.setColour(tokens.paper);
        g.fillRoundedRectangle(bounds, tokens.cornerRadius);
        g.setColour(tokens.ink);
        g.drawRoundedRectangle(bounds.reduced(tokens.borderWidth * 0.5f),
                               tokens.cornerRadius, tokens.borderWidth);

        if (bypassed)
        {
            juce::Graphics::ScopedSaveState state(g);
            juce::Path clip;
            clip.addRoundedRectangle(bounds, tokens.cornerRadius);
            g.reduceClipRegion(clip);

            if (tokens.grain)
            {
                g.setColour(tokens.ink.withAlpha(0.40f));
                for (float y = bounds.getY(); y < bounds.getBottom(); y += 5.0f)
                    for (float x = bounds.getX() + 2.0f; x < bounds.getRight(); x += 5.0f)
                        g.fillEllipse(x, y, 1.1f, 1.1f);
            }
            else
            {
                g.setColour(tokens.dim.withAlpha(0.28f));
                for (float x = bounds.getX() - bounds.getHeight();
                     x < bounds.getRight(); x += 7.0f)
                {
                    g.drawLine(x, bounds.getBottom(),
                               x + bounds.getHeight(), bounds.getY(), 1.0f);
                }
            }
        }

        if (text.isNotEmpty())
        {
            g.setFont(uiModuleTitleFont());
            const auto title = text.toUpperCase();

            if (tokens.titleChip)
            {
                const auto textWidth = juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), title);
                auto chip = juce::Rectangle<float>(10.0f, 6.0f, textWidth + 10.0f, 16.0f);

                g.setColour(bypassed ? tokens.dim : tokens.ink);
                g.fillRoundedRectangle(chip, 1.0f);
                g.setColour(tokens.paper);
                g.drawText(title, chip, juce::Justification::centred, false);
            }
            else
            {
                g.setColour(bypassed ? tokens.dimInk : tokens.ink);
                g.drawText(title, 11, 6, width - 22, 16,
                           juce::Justification::centredLeft, false);
            }
        }
    }

    void CrushJointsLookAndFeel::drawLabel(juce::Graphics& g, juce::Label& label)
    {
        if (static_cast<bool>(label.getProperties()["valueBox"]))
        {
            auto bounds = label.getLocalBounds().toFloat().reduced(1.0f);

            if (tokens.boxedValues)
            {
                g.setColour(tokens.paper);
                g.fillRoundedRectangle(bounds, tokens.cornerRadius);
                g.setColour(tokens.ink);
                g.drawRoundedRectangle(bounds, tokens.cornerRadius, 2.0f);
            }

            // The text field on top shows the text while it is edited.
            if (label.isBeingEdited())
                return;

            g.setColour(label.isEnabled() ? tokens.ink : tokens.dimInk);
            g.setFont(uiValueFont());
            g.drawText(label.getText(), bounds, juce::Justification::centred, false);
            return;
        }

        LookAndFeel_V4::drawLabel(g, label);
    }

    void CrushJointsLookAndFeel::drawPopupMenuBackgroundWithOptions(juce::Graphics& g,
                                                                    int width, int height,
                                                                    const juce::PopupMenu::Options&)
    {
        const auto bounds = juce::Rectangle<int>(0, 0, width, height).toFloat();
        g.fillAll(tokens.paper);
        g.setColour(tokens.ink);
        g.drawRect(bounds, juce::jmax(1.0f, tokens.borderWidth * 0.67f));
    }

    void CrushJointsLookAndFeel::drawPopupMenuItemWithOptions(juce::Graphics& g,
                                                              const juce::Rectangle<int>& area,
                                                              bool isHighlighted,
                                                              const juce::PopupMenu::Item& item,
                                                              const juce::PopupMenu::Options&)
    {
        if (item.isSeparator)
        {
            g.setColour(tokens.ink.withAlpha(0.35f));
            g.fillRect(area.reduced(8, 0).withSizeKeepingCentre(area.getWidth() - 16, 1));
            return;
        }

        auto r = area.reduced(3, 1);
        const bool active = isHighlighted && item.isEnabled;

        if (active)
        {
            g.setColour(tokens.ink);
            g.fillRoundedRectangle(r.toFloat(), tokens.cornerRadius);
        }

        const auto text = ! item.isEnabled ? tokens.dimInk : (active ? tokens.paper : tokens.ink);
        g.setColour(text);

        auto tickArea = r.removeFromLeft(r.getHeight()).toFloat().reduced(6.0f);

        if (item.isTicked)
        {
            g.setColour(active ? tokens.paper : tokens.accent);
            g.fillEllipse(tickArea.withSizeKeepingCentre(7.0f, 7.0f));
            g.setColour(text);
        }

        if (item.subMenu != nullptr)
        {
            const auto arrow = r.removeFromRight(14).toFloat();
            juce::Path chevron;
            const auto c = arrow.getCentre();
            chevron.startNewSubPath(c.x - 2.0f, c.y - 4.0f);
            chevron.lineTo(c.x + 2.0f, c.y);
            chevron.lineTo(c.x - 2.0f, c.y + 4.0f);
            g.strokePath(chevron, juce::PathStrokeType(1.5f));
        }

        g.setFont(getPopupMenuFont());

        if (item.shortcutKeyDescription.isNotEmpty())
        {
            g.drawText(item.shortcutKeyDescription, r.removeFromRight(80),
                       juce::Justification::centredRight, true);
        }

        g.drawFittedText(item.text, r.reduced(2, 0), juce::Justification::centredLeft, 1);
    }

    void CrushJointsLookAndFeel::drawPopupMenuSectionHeaderWithOptions(juce::Graphics& g,
                                                                       const juce::Rectangle<int>& area,
                                                                       const juce::String& sectionName,
                                                                       const juce::PopupMenu::Options&)
    {
        g.setColour(tokens.accentText);
        g.setFont(uiLabelFont(10.0f));
        g.drawFittedText(sectionName.toUpperCase(), area.reduced(10, 0),
                         juce::Justification::bottomLeft, 1);
    }

    juce::Font CrushJointsLookAndFeel::getPopupMenuFont()
    {
        return juce::Font(juce::FontOptions(13.0f));
    }

    int CrushJointsLookAndFeel::getPopupMenuBorderSizeWithOptions(const juce::PopupMenu::Options&)
    {
        return juce::roundToInt(juce::jmax(2.0f, tokens.borderWidth));
    }
}
