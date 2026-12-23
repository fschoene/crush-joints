#include "LockButton.h"
#include "CrushJointsLookAndFeel.h"

namespace CrushJoints
{
    LockButton::LockButton()
        : juce::Button("lock")
    {
        setClickingTogglesState(true);
        setTooltip("Lock this parameter so Randomize leaves it unchanged");
    }

    void LockButton::paintButton(juce::Graphics& g,
                                 bool shouldDrawButtonAsHighlighted,
                                 bool shouldDrawButtonAsDown)
    {
        auto bounds = getLocalBounds().toFloat().reduced(1.5f);
        const bool locked = getToggleState();

        auto colour = locked ? findColour(CrushJointsLookAndFeel::accentColourId)
                             : findColour(CrushJointsLookAndFeel::inkColourId).withAlpha(0.6f);

        if (shouldDrawButtonAsHighlighted || shouldDrawButtonAsDown)
            colour = colour.brighter(0.2f);

        g.setColour(colour);

        // Shackle: both legs reach the body when locked. Unlocked, it swings to
        // the side and only one leg does.
        juce::Path shackle;
        const auto shackleRadius = bounds.getWidth() * 0.24f;
        const auto centreX = bounds.getCentreX() + (locked ? 0.0f : shackleRadius * 1.1f);
        const auto centreY = bounds.getY() + shackleRadius + 0.8f;
        const auto bodyTop = bounds.getY() + bounds.getHeight() * 0.5f;
        shackle.startNewSubPath(centreX - shackleRadius, bodyTop);
        shackle.lineTo(centreX - shackleRadius, centreY);
        shackle.addCentredArc(centreX, centreY, shackleRadius, shackleRadius, 0.0f,
                              -juce::MathConstants<float>::halfPi,
                              juce::MathConstants<float>::halfPi);

        if (locked)
            shackle.lineTo(centreX + shackleRadius, bodyTop);

        g.strokePath(shackle, juce::PathStrokeType(1.5f,
                                                   juce::PathStrokeType::curved,
                                                   juce::PathStrokeType::rounded));

        auto body = bounds.withTop(bounds.getY() + bounds.getHeight() * 0.48f)
                          .reduced(bounds.getWidth() * 0.12f, 0.0f);
        g.fillRoundedRectangle(body, 2.0f);

        g.setColour(findColour(CrushJointsLookAndFeel::paperColourId));
        const auto keyholeSize = juce::jmax(1.5f, body.getWidth() * 0.16f);
        g.fillEllipse(body.getCentreX() - keyholeSize * 0.5f,
                      body.getCentreY() - keyholeSize * 0.5f,
                      keyholeSize, keyholeSize);

        if (hasKeyboardFocus(true))
        {
            g.setColour(findColour(CrushJointsLookAndFeel::accentBrightColourId));
            g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(1.0f), 3.0f, 2.0f);
        }
    }
}
