#include "PresetSearchPanel.h"

#include "../Common/Presets.h"
#include "UiTheme.h"

namespace CrushJoints
{
    namespace
    {
        constexpr int kRowHeight = 22;
        constexpr int kStarWidth = 26;

        juce::Path makeStar(juce::Rectangle<float> area)
        {
            juce::Path star;
            const auto radius = juce::jmin(area.getWidth(), area.getHeight()) * 0.5f;
            star.addStar(area.getCentre(), 5, radius * 0.45f, radius,
                         juce::MathConstants<float>::pi);
            return star;
        }
    }

    PresetSearchPanel::PresetSearchPanel(std::vector<PresetSearchEntry> entriesToShow,
                                         int currentIndexToUse)
        : entries(std::move(entriesToShow)),
          currentIndex(currentIndexToUse)
    {
        setTitle("Search presets");
        setWantsKeyboardFocus(false);

        searchField.setTextToShowWhenEmpty("Search presets", juce::Colours::grey);
        searchField.setTitle("Search presets");
        searchField.setDescription("Type to filter by preset or bank name");
        searchField.setEscapeAndReturnKeysConsumed(true);
        searchField.addListener(this);
        searchField.addKeyListener(&fieldKeys);
        addAndMakeVisible(searchField);

        favouritesOnly.setTooltip("Show only favourite presets");
        favouritesOnly.onClick = [this] { applyFilter(); };
        addAndMakeVisible(favouritesOnly);

        list.setModel(this);
        list.setRowHeight(kRowHeight);
        list.setTitle("Matching presets");
        list.setWantsKeyboardFocus(true);
        list.setOutlineThickness(1);
        addAndMakeVisible(list);

        emptyLabel.setJustificationType(juce::Justification::centred);
        emptyLabel.setInterceptsMouseClicks(false, false);
        addChildComponent(emptyLabel);

        setSize(kWidth, kHeight);
        applyFilter();
    }

    PresetSearchPanel::~PresetSearchPanel()
    {
        searchField.removeKeyListener(&fieldKeys);
        list.setModel(nullptr);
    }

    void PresetSearchPanel::resized()
    {
        auto area = getLocalBounds().reduced(2);
        searchField.setBounds(area.removeFromTop(26));
        area.removeFromTop(4);
        favouritesOnly.setBounds(area.removeFromTop(22));
        area.removeFromTop(4);
        list.setBounds(area);
        emptyLabel.setBounds(area);
    }

    void PresetSearchPanel::paint(juce::Graphics&)
    {
    }

    void PresetSearchPanel::parentHierarchyChanged()
    {
        if (focusRequested || ! isShowing())
            return;

        focusRequested = true;
        juce::Component::SafePointer<PresetSearchPanel> safeThis(this);

        juce::MessageManager::callAsync([safeThis]
        {
            if (safeThis != nullptr && safeThis->isShowing())
                safeThis->searchField.grabKeyboardFocus();
        });
    }

    bool PresetSearchPanel::keyPressed(const juce::KeyPress& key)
    {
        return handleNavigationKey(key);
    }

    bool PresetSearchPanel::handleNavigationKey(const juce::KeyPress& key)
    {
        if (key == juce::KeyPress::upKey)
        {
            moveSelection(-1);
            return true;
        }

        if (key == juce::KeyPress::downKey)
        {
            moveSelection(1);
            return true;
        }

        if (key == juce::KeyPress::pageUpKey || key == juce::KeyPress::pageDownKey)
        {
            const int page = juce::jmax(1, list.getHeight() / kRowHeight - 1);
            moveSelection(key == juce::KeyPress::pageUpKey ? -page : page);
            return true;
        }

        if (key.getModifiers().isCommandDown() && key.getKeyCode() == 'D')
        {
            toggleFavourite(list.getSelectedRow());
            return true;
        }

        if (key == juce::KeyPress::escapeKey)
        {
            close();
            return true;
        }

        return false;
    }

    void PresetSearchPanel::setSearchText(const juce::String& text)
    {
        searchField.setText(text, true);
        applyFilter();
    }

    int PresetSearchPanel::getVisibleResultIndex(int row) const
    {
        if (row < 0 || row >= static_cast<int>(visible.size()))
            return -1;

        return entries[visible[static_cast<size_t>(row)]].index;
    }

    int PresetSearchPanel::getNumRows()
    {
        return static_cast<int>(visible.size());
    }

    void PresetSearchPanel::paintListBoxItem(int row, juce::Graphics& g,
                                             int width, int height, bool rowIsSelected)
    {
        if (row < 0 || row >= static_cast<int>(visible.size()))
            return;

        const auto& entry = entries[visible[static_cast<size_t>(row)]];
        const auto& lf = getLookAndFeel();

        const auto background = lf.findColour(juce::PopupMenu::highlightedBackgroundColourId);
        const auto text = lf.findColour(rowIsSelected ? juce::PopupMenu::highlightedTextColourId
                                                      : juce::PopupMenu::textColourId);
        const auto accent = lf.findColour(juce::PopupMenu::headerTextColourId);

        if (rowIsSelected)
            g.fillAll(background);

        auto area = juce::Rectangle<int>(0, 0, width, height).reduced(6, 0);
        const auto starArea = area.removeFromRight(kStarWidth - 6).toFloat().reduced(3.0f);

        const auto star = makeStar(starArea);
        g.setColour(entry.favourite ? (rowIsSelected ? text : accent) : text.withAlpha(0.35f));

        if (entry.favourite)
            g.fillPath(star);
        else
            g.strokePath(star, juce::PathStrokeType(1.0f));

        const bool isCurrent = entry.index == currentIndex;
        const auto bankWidth = juce::jmin(area.getWidth() / 2, 96);
        const auto bankArea = area.removeFromRight(bankWidth);

        g.setColour(text);
        g.setFont(juce::Font(juce::FontOptions(13.0f, isCurrent ? juce::Font::bold
                                                                : juce::Font::plain)));
        g.drawFittedText(entry.name, area, juce::Justification::centredLeft, 1, 0.9f);

        g.setColour(text.withAlpha(0.6f));
        g.setFont(juce::Font(juce::FontOptions(10.5f)));
        g.drawFittedText(entry.bank, bankArea, juce::Justification::centredRight, 1, 0.9f);
    }

    void PresetSearchPanel::listBoxItemClicked(int row, const juce::MouseEvent& event)
    {
        const auto position = event.getEventRelativeTo(&list).getPosition();

        // The star column toggles the favourite; anywhere else loads.
        if (position.x >= list.getVisibleRowWidth() - kStarWidth)
        {
            toggleFavourite(row);
            return;
        }

        choose(row);
    }

    void PresetSearchPanel::returnKeyPressed(int row)
    {
        choose(row);
    }

    juce::String PresetSearchPanel::getNameForRow(int row)
    {
        if (row < 0 || row >= static_cast<int>(visible.size()))
            return {};

        const auto& entry = entries[visible[static_cast<size_t>(row)]];
        return entry.name + ", " + entry.bank + (entry.favourite ? ", favourite" : "");
    }

    juce::String PresetSearchPanel::getTooltipForRow(int)
    {
        return "Click to load. Click the star (or press "
             + juce::String(JUCE_MAC ? "Cmd" : "Ctrl") + "+D) to toggle the favourite.";
    }

    void PresetSearchPanel::textEditorTextChanged(juce::TextEditor&)
    {
        applyFilter();
    }

    void PresetSearchPanel::textEditorReturnKeyPressed(juce::TextEditor&)
    {
        choose(juce::jmax(0, list.getSelectedRow()));
    }

    void PresetSearchPanel::textEditorEscapeKeyPressed(juce::TextEditor&)
    {
        close();
    }

    void PresetSearchPanel::applyFilter()
    {
        const auto query = searchField.getText();
        const bool onlyFavourites = favouritesOnly.getToggleState();

        visible.clear();

        for (size_t i = 0; i < entries.size(); ++i)
        {
            const auto& entry = entries[i];

            if (onlyFavourites && ! entry.favourite)
                continue;

            if (presetMatchesSearch(entry.name, entry.bank, query))
                visible.push_back(i);
        }

        list.updateContent();

        int selected = 0;

        // Start on the current preset when it is in the results.
        for (size_t row = 0; row < visible.size(); ++row)
        {
            if (entries[visible[row]].index == currentIndex)
            {
                selected = static_cast<int>(row);
                break;
            }
        }

        if (visible.empty())
            list.deselectAllRows();
        else
            list.selectRow(selected);

        emptyLabel.setText(onlyFavourites && query.trim().isEmpty()
                               ? "No favourites yet"
                               : "No presets match",
                           juce::dontSendNotification);
        emptyLabel.setVisible(visible.empty());
        list.repaint();
    }

    void PresetSearchPanel::choose(int row)
    {
        const int index = getVisibleResultIndex(row);

        if (index < 0)
            return;

        if (onChoose != nullptr)
            onChoose(index);

        close();
    }

    void PresetSearchPanel::toggleFavourite(int row)
    {
        if (row < 0 || row >= static_cast<int>(visible.size()))
            return;

        auto& entry = entries[visible[static_cast<size_t>(row)]];
        const bool newState = ! entry.favourite;

        if (onSetFavourite != nullptr && ! onSetFavourite(entry.index, newState))
            return;

        entry.favourite = newState;

        // Keep the row in place while "Favourites only" is on, so a stray
        // click can be undone; it disappears on the next filter change.
        list.repaintRow(row);
    }

    void PresetSearchPanel::moveSelection(int delta)
    {
        if (visible.empty())
            return;

        const int row = juce::jlimit(0, static_cast<int>(visible.size()) - 1,
                                     list.getSelectedRow() + delta);
        list.selectRow(row);
    }

    void PresetSearchPanel::close()
    {
        if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
            box->dismiss();
    }
}
