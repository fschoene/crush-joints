#include "ChainStrip.h"
#include "CrushJointsLookAndFeel.h"

namespace CrushJoints
{
    namespace
    {
        constexpr float kLabelWidth = 42.0f;
        constexpr float kArrowWidth = 18.0f;
        constexpr float kMasterWidth = 92.0f;

        float chipWidth(Stage stage)
        {
            switch (stage)
            {
                case Stage::filter:     return 92.0f;
                case Stage::compressor: return 128.0f;
                case Stage::mech:
                case Stage::tube:       break;
            }

            return 74.0f;
        }
    }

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
        dragIndex = -1;
        updateAccessibilityDescription();
        settleChips();
    }

    juce::Rectangle<float> ChainStrip::slotBounds(int index) const
    {
        const auto area = getLocalBounds().toFloat().reduced(1.0f, 3.0f);
        float x = area.getX() + kLabelWidth;

        for (int i = 0; i < juce::jmin(index, kNumStages); ++i)
            x += chipWidth(order[static_cast<size_t>(i)]) + kArrowWidth;

        return { x, area.getY(),
                 index < kNumStages ? chipWidth(order[static_cast<size_t>(index)]) : kMasterWidth,
                 area.getHeight() };
    }

    juce::Rectangle<float> ChainStrip::chipBounds(int index) const
    {
        const auto stage = static_cast<size_t>(order[static_cast<size_t>(index)]);
        return slotBounds(index).withX(chipX[stage]);
    }

    int ChainStrip::chipAt(juce::Point<float> position) const
    {
        for (int i = 0; i < kNumStages; ++i)
            if (chipBounds(i).contains(position))
                return i;

        return -1;
    }

    void ChainStrip::resized()
    {
        for (int i = 0; i < kNumStages; ++i)
            chipX[static_cast<size_t>(order[static_cast<size_t>(i)])] = slotBounds(i).getX();
    }

    void ChainStrip::settleChips()
    {
        if (isShowing())
            startTimerHz(60);
        else
            resized();

        repaint();
    }

    void ChainStrip::timerCallback()
    {
        bool moving = false;

        for (int i = 0; i < kNumStages; ++i)
        {
            if (i == dragIndex)
                continue;

            auto& x = chipX[static_cast<size_t>(order[static_cast<size_t>(i)])];
            const float target = slotBounds(i).getX();
            x += (target - x) * 0.35f;

            if (std::abs(target - x) < 0.5f)
                x = target;
            else
                moving = true;
        }

        if (! moving)
            stopTimer();

        repaint();
    }

    void ChainStrip::paintChip(juce::Graphics& g, int index)
    {
        const auto ink = findColour(CrushJointsLookAndFeel::inkColourId);
        const auto accent = findColour(CrushJointsLookAndFeel::accentColourId);
        const auto dim = findColour(CrushJointsLookAndFeel::dimColourId);
        auto* lookAndFeel = dynamic_cast<CrushJointsLookAndFeel*>(&getLookAndFeel());
        const auto tokens = lookAndFeel != nullptr
                                ? lookAndFeel->getTokens()
                                : uiTokensForStyle(UiStyle::risograph);

        const auto chip = chipBounds(index);
        // The selection only matters for the arrow keys.
        const bool selected = index == selectedIndex && hasKeyboardFocus(true);
        const bool isDragged = index == dragIndex;

        if (isDragged)
        {
            g.setColour(ink.withAlpha(0.25f));
            g.fillRoundedRectangle(chip.translated(2.0f, 2.0f), tokens.pillRadius);
        }

        g.setColour(selected ? accent : (isDragged ? tokens.paper2 : tokens.paper));
        g.fillRoundedRectangle(chip, tokens.pillRadius);
        g.setColour(isDragged ? accent : ink);
        g.drawRoundedRectangle(chip, tokens.pillRadius, tokens.borderWidth);

        // Grip dots.
        g.setColour(selected ? ink : dim);
        for (int row = 0; row < 3; ++row)
            for (int col = 0; col < 2; ++col)
                g.fillEllipse(chip.getX() + 8.0f + static_cast<float>(col) * 3.0f,
                              chip.getCentreY() - 5.0f + static_cast<float>(row) * 4.0f,
                              1.5f, 1.5f);

        g.setColour(ink);
        g.setFont(uiLabelFont(10.5f));
        g.drawText(juce::String(stageDisplayName(order[static_cast<size_t>(index)])).toUpperCase(),
                   chip.reduced(14.0f, 0.0f), juce::Justification::centred, false);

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
    }

    void ChainStrip::paint(juce::Graphics& g)
    {
        const auto paper = findColour(CrushJointsLookAndFeel::paperColourId);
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

        for (int i = 0; i < kNumStages - 1; ++i)
        {
            const auto slot = slotBounds(i);
            const auto from = slot.getRight() + 3.0f;
            const auto to = slot.getRight() + kArrowWidth - 3.0f;
            const auto y = slot.getCentreY();

            g.setColour(accent);
            g.drawLine(from, y, to - 3.0f, y, 1.8f);

            juce::Path arrow;
            arrow.addTriangle(to - 4.0f, y - 3.5f,
                              to, y,
                              to - 4.0f, y + 3.5f);
            g.fillPath(arrow);
        }

        for (int i = 0; i < kNumStages; ++i)
            if (i != dragIndex)
                paintChip(g, i);

        const auto master = slotBounds(kNumStages);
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
        g.drawText("MASTER", master.reduced(14.0f, 0.0f),
                   juce::Justification::centred, false);

        g.setColour(dim);
        g.setFont(uiLabelFont());
        g.drawText("DRAG TO REORDER", bounds.removeFromRight(110),
                   juce::Justification::centredRight, false);

        // On top of everything it is moved over.
        if (dragIndex >= 0)
            paintChip(g, dragIndex);
    }

    void ChainStrip::mouseDown(const juce::MouseEvent& event)
    {
        dragIndex = chipAt(event.position);

        if (dragIndex < 0)
            return;

        selectedIndex = dragIndex;
        orderBeforeDrag = order;
        dragOffset = event.position.x - chipBounds(dragIndex).getX();
        repaint();
    }

    void ChainStrip::mouseDrag(const juce::MouseEvent& event)
    {
        if (dragIndex < 0)
            return;

        const auto stage = order[static_cast<size_t>(dragIndex)];
        const float width = chipWidth(stage);
        const float x = juce::jlimit(slotBounds(0).getX(),
                                     slotBounds(kNumStages).getX() - kArrowWidth - width,
                                     event.position.x - dragOffset);
        chipX[static_cast<size_t>(stage)] = x;

        // A neighbour changes sides once the chip covers half of it.
        while (dragIndex > 0 && x < slotBounds(dragIndex - 1).getCentreX())
        {
            moveChip(dragIndex, dragIndex - 1);
            --dragIndex;
        }

        while (dragIndex < kNumStages - 1 && x + width > slotBounds(dragIndex + 1).getCentreX())
        {
            moveChip(dragIndex, dragIndex + 1);
            ++dragIndex;
        }

        selectedIndex = dragIndex;
        settleChips();

        // settleChips() may have put every chip in its place.
        chipX[static_cast<size_t>(stage)] = x;
    }

    void ChainStrip::mouseUp(const juce::MouseEvent&)
    {
        if (dragIndex < 0)
            return;

        dragIndex = -1;
        settleChips();

        if (order != orderBeforeDrag)
        {
            updateAccessibilityDescription();

            if (onOrderChanged != nullptr)
                onOrderChanged(order);
        }
    }

    void ChainStrip::mouseDoubleClick(const juce::MouseEvent&)
    {
        if (order == kDefaultChainOrder)
            return;

        dragIndex = -1;
        order = kDefaultChainOrder;
        orderBeforeDrag = order;
        selectedIndex = 0;
        updateAccessibilityDescription();
        settleChips();

        if (onOrderChanged != nullptr)
            onOrderChanged(order);
    }

    void ChainStrip::moveChip(int from, int to)
    {
        const auto moved = order[static_cast<size_t>(from)];

        for (int i = from; i != to; i += to > from ? 1 : -1)
            order[static_cast<size_t>(i)] = order[static_cast<size_t>(i + (to > from ? 1 : -1))];

        order[static_cast<size_t>(to)] = moved;
    }

    void ChainStrip::moveSelected(int delta)
    {
        const int target = juce::jlimit(0, kNumStages - 1, selectedIndex + delta);

        if (target == selectedIndex || dragIndex >= 0)
            return;

        moveChip(selectedIndex, target);
        selectedIndex = target;
        updateAccessibilityDescription();
        settleChips();

        if (onOrderChanged != nullptr)
            onOrderChanged(order);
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
