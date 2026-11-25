#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <vector>

namespace CrushJoints
{
    struct PresetSearchEntry
    {
        int index = 0;          // combined program index
        juce::String name;
        juce::String bank;
        bool favourite = false;
    };

    /** Search field plus filtered preset list, shown in a call-out box from
        the preset menu.

        Typing filters by preset and bank name. Up/Down move through the
        results, Return or a click loads the highlighted preset and closes the
        panel, and the star at the end of a row (or Ctrl/Cmd+D) toggles it as
        a favourite. Escape closes the panel.
    */
    class PresetSearchPanel : public juce::Component,
                              private juce::ListBoxModel,
                              private juce::TextEditor::Listener
    {
    public:
        PresetSearchPanel(std::vector<PresetSearchEntry> entries, int currentIndex);
        ~PresetSearchPanel() override;

        /** Loads a preset. */
        std::function<void(int index)> onChoose;

        /** Sets a favourite; returns false if the change was not saved. */
        std::function<bool(int index, bool favourite)> onSetFavourite;

        void resized() override;
        void paint(juce::Graphics& g) override;
        void parentHierarchyChanged() override;
        bool keyPressed(const juce::KeyPress& key) override;

        // Test hooks
        void setSearchText(const juce::String& text);
        int getNumVisibleResults() const noexcept { return static_cast<int>(visible.size()); }
        int getVisibleResultIndex(int row) const;

        static constexpr int kWidth = 280;
        static constexpr int kHeight = 330;

    private:
        int getNumRows() override;
        void paintListBoxItem(int row, juce::Graphics& g, int width, int height,
                              bool rowIsSelected) override;
        void listBoxItemClicked(int row, const juce::MouseEvent& event) override;
        void returnKeyPressed(int row) override;
        juce::String getNameForRow(int row) override;
        juce::String getTooltipForRow(int row) override;

        void textEditorTextChanged(juce::TextEditor&) override;
        void textEditorReturnKeyPressed(juce::TextEditor&) override;
        void textEditorEscapeKeyPressed(juce::TextEditor&) override;

        // Navigation keys arrive here from the search field (before the field
        // itself moves its caret) and from the panel.
        struct FieldKeyForwarder : public juce::KeyListener
        {
            explicit FieldKeyForwarder(PresetSearchPanel& ownerToUse) : owner(ownerToUse) {}
            bool keyPressed(const juce::KeyPress& key, juce::Component*) override
            {
                return owner.handleNavigationKey(key);
            }
            PresetSearchPanel& owner;
        };

        bool handleNavigationKey(const juce::KeyPress& key);
        void applyFilter();
        void choose(int row);
        void toggleFavourite(int row);
        void moveSelection(int delta);
        void close();

        std::vector<PresetSearchEntry> entries;
        std::vector<size_t> visible;
        int currentIndex = -1;
        bool focusRequested = false;

        juce::TextEditor searchField;
        FieldKeyForwarder fieldKeys { *this };
        juce::ToggleButton favouritesOnly { "Favourites only" };
        juce::ListBox list;
        juce::Label emptyLabel;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PresetSearchPanel)
    };
}
