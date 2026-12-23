#include "ChainStrip.h"
#include "CrushJointsLookAndFeel.h"

namespace CrushJoints
{
    ChainStrip::ChainStrip()
    {
        setTooltip("Drag a stage to reorder it. Master is always last. "
                   "Double-click to restore the original order.");
        setWantsKeyboardFocus(true);
        setMouseClickGrabsKeyboardFocus(false);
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
        static constexpr int widths[] = { 74, 92, 74, 128, 92 };
        constexpr int arrowWidth = 18;
        constexpr int labelWidth = 42;

        auto area = getLocalBounds().reduced(1);
        int x = area.getX() + labelWidth;

        for (int i = 0; i < kNumStages; ++i)
        {
            if (i == index)
                return juce::Rectangle<int>(x, area.getY() + 2, widths[i], area.getHeight() - 4);

            x += widths[i] + arrowWidth;
        }

        if (index == kNumStages)
            return juce::Rectangle<int>(x, area.getY() + 2, widths[kNumStages],
                                        area.getHeight() - 4);

        return {};
    }

    int ChainStrip::chipAt(juce::Point<int> position) const
    {
        for (int i = 0; i < kNumStages; ++i)
            if (chipBounds(i).contains(position))
                return i;

        return -1;
    }

    void ChainStrip::paint(juce::Graphics& g)
    {
        const auto paper = findColour(CrushJointsLookAndFeel::paperColourId);
        const auto ink = findColour(CrushJointsLookAndFeel::inkColourId);
        const auto accent = findColour(CrushJointsLookAndFeel::accentColourId);
        const auto dim = findColour(CrushJointsLookAndFeel::dimColourId);
        auto* lookAndFeel = dynamic_cast<CrushJointsLookAndFeel*>(&getLookAndFeel());
        const auto tokens = lookAndFeel != nullptr
                                ? lookAndFeel->getTokens()
                                : uiTokensForStyle(UiStyle::risograph);

        auto bounds = getLocalBounds().reduced(1);

        g.setColour(dim);
        g.setFont(uiLabelFont());
        g.drawText("CHAIN", bounds.removeFromLeft(42),
                   juce::Justification::centredLeft, false);

        for (int i = 0; i < kNumStages; ++i)
        {
            const auto chip = chipBounds(i).toFloat();
            // The selection only matters for the arrow keys.
            const bool selected = i == selectedIndex && hasKeyboardFocus(true);
            const bool isDragged = i == dragIndex;
            const bool isDropTarget = i == dropIndex && dragIndex >= 0 && dragIndex != dropIndex;

            g.setColour(selected ? accent : (isDragged ? tokens.paper2 : paper));
            g.fillRoundedRectangle(chip, tokens.pillRadius);
            g.setColour(isDropTarget ? accent : ink);
            g.drawRoundedRectangle(chip, tokens.pillRadius,
                                   isDropTarget ? 3.0f : tokens.borderWidth);

            // Grip dots.
            g.setColour(selected ? ink : dim);
            for (int row = 0; row < 3; ++row)
                for (int col = 0; col < 2; ++col)
                    g.fillEllipse(chip.getX() + 8.0f + static_cast<float>(col) * 3.0f,
                                  chip.getCentreY() - 5.0f + static_cast<float>(row) * 4.0f,
                                  1.5f, 1.5f);

            g.setColour(ink);
            g.setFont(uiLabelFont(10.5f));
            auto textArea = chip.toNearestInt().reduced(14, 0);
            g.drawText(juce::String(stageDisplayName(order[static_cast<size_t>(i)])).toUpperCase(),
                       textArea, juce::Justification::centred, false);

            if (selected)
            {
                juce::Path outline;
                outline.addRoundedRectangle(chip.reduced(1.0f), tokens.pillRadius);
                juce::Path dashed;
                const float dashes[] = { 3.0f, 3.0f };
                juce::PathStrokeType(1.5f).createDashedStroke(dashed, outline, dashes, 2);
                g.setColour(ink);
                g.fillPath(dashed);
            }

            if (i < kNumStages - 1)
            {
                const auto from = chip.getRight() + 3.0f;
                const auto to = static_cast<float>(chipBounds(i + 1).getX()) - 3.0f;
                const auto y = chip.getCentreY();

                g.setColour(accent);
                g.drawLine(from, y, to - 3.0f, y, 1.8f);

                juce::Path arrow;
                arrow.addTriangle(to - 4.0f, y - 3.5f,
                                  to, y,
                                  to - 4.0f, y + 3.5f);
                g.fillPath(arrow);
            }
        }

        const auto master = chipBounds(kNumStages).toFloat();
        g.setColour(paper);
        g.fillRoundedRectangle(master, tokens.pillRadius);
        g.setColour(dim);
        {
            juce::Path outline;
            outline.addRoundedRectangle(master, tokens.pillRadius);
            juce::Path dashed;
            const float dashes[] = { 4.0f, 4.0f };
            juce::PathStrokeType(1.5f).createDashedStroke(dashed, outline, dashes, 2);
            g.fillPath(dashed);
        }
        g.setFont(uiLabelFont(10.5f));
        g.drawText("MASTER", master.toNearestInt().reduced(14, 0),
                   juce::Justification::centred, false);

        g.setColour(dim);
        g.setFont(uiLabelFont());
        g.drawText("DRAG TO REORDER", bounds.removeFromRight(110),
                   juce::Justification::centredRight, false);
    }

    void ChainStrip::mouseDown(const juce::MouseEvent& event)
    {
        dragIndex = chipAt(event.getPosition());
        dropIndex = dragIndex;

        if (dragIndex < 0)
            return;

        if (dragIndex >= 0)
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
