#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "Common/ChainOrder.h"

namespace CrushJoints
{
    /**
        Compact drag-and-drop strip showing the processing order.

        The four effect stages can be reordered; Master is always last. Drag a
        chip to move it, or double-click to restore the original order. The other
        chips make room while dragging; the sound changes on release.
    */
    class ChainStrip : public juce::Component,
                       public juce::SettableTooltipClient,
                       private juce::Timer
    {
    public:
        ChainStrip();

        std::function<void(const ChainOrder&)> onOrderChanged;

        void setOrder(const ChainOrder& newOrder);
        ChainOrder getOrder() const noexcept { return order; }

        void paint(juce::Graphics&) override;
        void resized() override;
        void mouseDown(const juce::MouseEvent&) override;
        void mouseDrag(const juce::MouseEvent&) override;
        void mouseUp(const juce::MouseEvent&) override;
        void mouseDoubleClick(const juce::MouseEvent&) override;
        bool keyPressed(const juce::KeyPress&) override;
        void focusGained(juce::Component::FocusChangeType) override;
        void focusLost(juce::Component::FocusChangeType) override;
        std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

    private:
        /** Where the chip at this position rests; kNumStages is Master. */
        juce::Rectangle<float> slotBounds(int index) const;
        juce::Rectangle<float> chipBounds(int index) const;
        int chipAt(juce::Point<float> position) const;
        void paintChip(juce::Graphics&, int index);
        void moveSelected(int delta);
        void moveChip(int from, int to);
        void settleChips();
        void timerCallback() override;
        void updateAccessibilityDescription();

        ChainOrder order = kDefaultChainOrder;
        ChainOrder orderBeforeDrag = kDefaultChainOrder;
        std::array<float, kNumStages> chipX {};   // on screen, by stage
        float dragOffset = 0.0f;
        int dragIndex = -1;
        int selectedIndex = 0;
    };
}