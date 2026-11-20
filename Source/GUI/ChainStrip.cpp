#include "ChainStrip.h"
#include "CrushJointsLookAndFeel.h"

namespace CrushJoints
{
    namespace
    {
        constexpr int kNumChips = kNumStages + 1; // stages plus the fixed Master
    }

    ChainStrip::ChainStrip()
    {
        setTooltip("Drag a stage to reorder it. Master is always last. "
                   "Double-click to restore the original order.");
        setWantsKeyboardFocus(true);
        setTitle("Effect chain order");
        setHelpText("Left and right select a stage, up and down move it. "
                    "Double-click restores the original order.");
        updateAccessibilityDescription();
    }

    void ChainStrip::updateAccessibilityDescription()
    {
        juce::String description = "Order: ";

        for (int i = 0; i < kNumStages; ++i)
        {
            if (i > 0)
                description << ", ";

            description << stageDisplayName(order[static_cast<size_t>(i)]);
        }

        description << ", then MASTER (fixed).";
        setDescription(description);
    }

    void ChainStrip::setOrder(const ChainOrder& newOrder)
    {
        if (! isValidChainOrder(newOrder) || newOrder == order)
            return;

        order = newOrder;
        updateAccessibilityDescription();
        repaint();
    }

    juce::Rectangle<int> ChainStrip::chipBounds(int index) const
    {
        auto area = getLocalBounds().reduced(3);
        area.removeFromLeft(42); // "CHAIN" label

        const int slotWidth = area.getWidth() / kNumChips;
        auto chip = area.withX(area.getX() + index * slotWidth)
                        .withWidth(slotWidth);

        return chip.reduced(2, 0);
    }

    int ChainStrip::chipAt(juce::Point<int> position) const
    {
        for (int i = 0; i < kNumChips; ++i)
            if (chipBounds(i).contains(position))
                return i;

        return -1;
    }

    void ChainStrip::paint(juce::Graphics& g)
    {
        auto bounds = getLocalBounds().reduced(1);

        g.setColour(CrushJointsLookAndFeel::panel);
        g.fillRoundedRectangle(bounds.toFloat(), 3.0f);
        g.setColour(CrushJointsLookAndFeel::outline);
        g.drawRoundedRectangle(bounds.toFloat(), 3.0f, 1.0f);

        auto labelArea = bounds.reduced(7, 0).removeFromLeft(34);
        g.setColour(CrushJointsLookAndFeel::dimText);
        g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
        g.drawText("CHAIN", labelArea, juce::Justification::centredLeft, false);

        for (int i = 0; i < kNumChips; ++i)
        {
            const auto chip = chipBounds(i).toFloat();
            const bool isMaster = i == kNumStages;
            const bool isDragged = i == dragIndex;
            const bool isDropTarget = i == dropIndex && dragIndex >= 0 && dragIndex != dropIndex;

            g.setColour(isMaster ? CrushJointsLookAndFeel::background
                                 : CrushJointsLookAndFeel::panelLight.withAlpha(isDragged ? 0.45f : 1.0f));
            g.fillRoundedRectangle(chip, 3.0f);

            g.setColour(isDropTarget ? CrushJointsLookAndFeel::accentBright
                                     : CrushJointsLookAndFeel::outline);
            g.drawRoundedRectangle(chip, 3.0f, isDropTarget ? 2.0f : 1.0f);

            if (hasKeyboardFocus(true) && i == selectedIndex)
            {
                g.setColour(CrushJointsLookAndFeel::accentBright);
                g.drawRoundedRectangle(chip.reduced(1.0f), 3.0f, 2.0f);
            }

            g.setColour(isMaster ? CrushJointsLookAndFeel::dimText
                                 : CrushJointsLookAndFeel::text);
            g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
            g.drawText(isMaster ? "MASTER" : stageDisplayName(order[static_cast<size_t>(i)]),
                       chip.toNearestInt(), juce::Justification::centred, false);
        }
    }

    void ChainStrip::mouseDown(const juce::MouseEvent& event)
    {
        dragIndex = chipAt(event.getPosition());
        dropIndex = dragIndex;

        if (dragIndex == kNumStages)
            dragIndex = -1;
        else if (dragIndex >= 0)
            selectedIndex = dragIndex;

        repaint();
    }

    void ChainStrip::mouseDrag(const juce::MouseEvent& event)
    {
        if (dragIndex < 0)
            return;

        const int target = chipAt(event.getPosition());

        if (target >= 0 && target < kNumStages)
        {
            dropIndex = target;
            repaint();
        }
    }

    void ChainStrip::mouseUp(const juce::MouseEvent&)
    {
        if (dragIndex >= 0 && dropIndex >= 0 && dropIndex < kNumStages && dragIndex != dropIndex)
        {
            ChainOrder reordered = order;
            const auto moved = reordered[static_cast<size_t>(dragIndex)];

            if (dropIndex < dragIndex)
            {
                for (int i = dragIndex; i > dropIndex; --i)
                    reordered[static_cast<size_t>(i)] = reordered[static_cast<size_t>(i - 1)];
            }
            else
            {
                for (int i = dragIndex; i < dropIndex; ++i)
                    reordered[static_cast<size_t>(i)] = reordered[static_cast<size_t>(i + 1)];
            }

            reordered[static_cast<size_t>(dropIndex)] = moved;

            if (isValidChainOrder(reordered))
            {
                order = reordered;
                updateAccessibilityDescription();

                if (onOrderChanged != nullptr)
                    onOrderChanged(order);
            }
        }

        dragIndex = -1;
        dropIndex = -1;
        repaint();
    }

    void ChainStrip::mouseDoubleClick(const juce::MouseEvent& event)
    {
        if (chipAt(event.getPosition()) == kNumStages)
            return;

        if (order != kDefaultChainOrder)
        {
            order = kDefaultChainOrder;
            selectedIndex = 0;
            updateAccessibilityDescription();

            if (onOrderChanged != nullptr)
                onOrderChanged(order);

            repaint();
        }
    }

    void ChainStrip::moveSelected(int delta)
    {
        const int target = juce::jlimit(0, kNumStages - 1, selectedIndex + delta);

        if (target == selectedIndex)
            return;

        ChainOrder reordered = order;
        const auto moved = reordered[static_cast<size_t>(selectedIndex)];

        if (target < selectedIndex)
        {
            for (int i = selectedIndex; i > target; --i)
                reordered[static_cast<size_t>(i)] = reordered[static_cast<size_t>(i - 1)];
        }
        else
        {
            for (int i = selectedIndex; i < target; ++i)
                reordered[static_cast<size_t>(i)] = reordered[static_cast<size_t>(i + 1)];
        }

        reordered[static_cast<size_t>(target)] = moved;
        selectedIndex = target;

        if (isValidChainOrder(reordered))
        {
            order = reordered;
            updateAccessibilityDescription();

            if (onOrderChanged != nullptr)
                onOrderChanged(order);
        }

        repaint();
    }

    bool ChainStrip::keyPressed(const juce::KeyPress& key)
    {
        if (key == juce::KeyPress::leftKey)
        {
            selectedIndex = juce::jmax(0, selectedIndex - 1);
            repaint();
            return true;
        }

        if (key == juce::KeyPress::rightKey)
        {
            selectedIndex = juce::jmin(kNumStages - 1, selectedIndex + 1);
            repaint();
            return true;
        }

        if (key == juce::KeyPress::upKey)
        {
            moveSelected(-1);
            return true;
        }

        if (key == juce::KeyPress::downKey)
        {
            moveSelected(1);
            return true;
        }

        return false;
    }

    void ChainStrip::focusGained(juce::Component::FocusChangeType)
    {
        repaint();
    }

    void ChainStrip::focusLost(juce::Component::FocusChangeType)
    {
        repaint();
    }

    std::unique_ptr<juce::AccessibilityHandler> ChainStrip::createAccessibilityHandler()
    {
        return std::make_unique<juce::AccessibilityHandler>(
            *this, juce::AccessibilityRole::group);
    }
}
