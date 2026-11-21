#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "CrushJointsLookAndFeel.h"

namespace CrushJoints
{
    /** Footer readout: preset / MIDI-learn message plus a short status tag. */
    class FooterBar : public juce::Component,
                      public juce::SettableTooltipClient
    {
    public:
        FooterBar()
        {
            setInterceptsMouseClicks(false, false);
            setTitle("Value readout");
            setDescription("Current preset, MIDI learn state or adjusted parameter value");
        }

        void setMessage(const juce::String& newMessage)
        {
            if (message != newMessage)
            {
                message = newMessage;
                repaint();
            }
        }

        void setStatus(const juce::String& newStatus)
        {
            if (status != newStatus)
            {
                status = newStatus;
                repaint();
            }
        }

        void paint(juce::Graphics& g) override
        {
            const auto paper = findColour(CrushJointsLookAndFeel::paperColourId);
            const auto ink = findColour(CrushJointsLookAndFeel::inkColourId);
            const auto accent = findColour(CrushJointsLookAndFeel::accentColourId);
            const auto clip = findColour(CrushJointsLookAndFeel::clipColourId);

            auto* lookAndFeel = dynamic_cast<CrushJointsLookAndFeel*>(&getLookAndFeel());
            const auto tokens = lookAndFeel != nullptr
                                    ? lookAndFeel->getTokens()
                                    : uiTokensForStyle(UiStyle::risograph);

            auto bounds = getLocalBounds().toFloat().reduced(1.0f);

            g.setColour(paper);
            g.fillRoundedRectangle(bounds, tokens.cornerRadius);
            g.setColour(ink);
            g.drawRoundedRectangle(bounds, tokens.cornerRadius, tokens.borderWidth);

            g.setFont(uiFooterFont());
            g.setColour(ink);
            g.drawText(message.toUpperCase(), bounds.reduced(10.0f, 0.0f),
                       juce::Justification::centredLeft, true);

            g.setColour(status.equalsIgnoreCase("Clip") ? clip : accent);
            g.drawText(status.toUpperCase(), bounds.reduced(10.0f, 0.0f),
                       juce::Justification::centredRight, false);
        }

    private:
        juce::String message { "Preset: Default" };
        juce::String status { "Ready" };
    };
}
