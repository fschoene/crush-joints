#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "Common/ChainOrder.h"

namespace CrushJoints
{
    /**
        Compact drag-and-drop strip showing the processing order.

        The four effect stages can be reordered; Master is always last. Drag a
        chip to move it, or double-click to restore the original order.
    */
    class ChainStrip : public juce::Component,
                       public juce::SettableTooltipClient
    {
    public:
        ChainStrip();

        std::function<void(const ChainOrder&)> onOrderChanged;

        void setOrder(const ChainOrder& newOrder);
        ChainOrder getOrder() const noexcept { return order; }

        void paint(juce::Graphics&) override;
        void mouseDown(const juce::MouseEvent&) override;
        void mouseDrag(const juce::MouseEvent&) override;
        void mouseUp(const juce::MouseEvent&) override;
        void mouseDoubleClick(const juce::MouseEvent&) override;
        bool keyPressed(const juce::KeyPress&) override;
        void focusGained(juce::Component::FocusChangeType) override;
        void focusLost(juce::Component::FocusChangeType) override;
        std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

    private:
        juce::Rectangle<int> chipBounds(int index) const;
        int chipAt(juce::Point<int> position) const;
        void moveSelected(int delta);
        void updateAccessibilityDescription();

        ChainOrder order = kDefaultChainOrder;
        int dragIndex = -1;
        int dropIndex = -1;
        int selectedIndex = 0;
    };
}