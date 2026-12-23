#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <vector>

#include "Common/Presets.h"

namespace CrushJoints
{
    struct PresetBrowserEntry
    {
        int index = 0;          // combined program index
        juce::String name;
        PresetCategory category = PresetCategory::crushClone;
        bool favourite = false;
    };

    /**
        The preset dropdown: a search field on top, the banks on the left and
        the presets of the highlighted bank on the right, so the banks cascade
        like submenus. Typing searches every bank at once. Each preset row ends
        in a star that toggles the favourite; the Favourites bank lists them.

        Keys: type to search, Up/Down move through the presets, Left/Right
        change the bank while the search field is empty, Return loads,
        Ctrl/Cmd+D toggles the favourite and Escape closes.

        The browser only shows data; the editor feeds it with setEntries()
        and acts on the callbacks.
    */
    class PresetBrowser : public juce::Component,
                          private juce::TextEditor::Listener
    {
    public:
        PresetBrowser();
        ~PresetBrowser() override;

        /** Replaces the presets shown, keeping the search text and bank.
            favouriteOrder lists the favourite indices in display order. */
        void setEntries(std::vector<PresetBrowserEntry> entries,
                        std::vector<int> favouriteOrder,
                        int currentIndex);

        std::function<void(int index)> onChoose;
        std::function<bool(int index, bool favourite)> onSetFavourite;
        std::function<void()> onImport;
        std::function<void()> onExport;
        std::function<void()> onClose;

        void setExportEnabled(bool enabled) { exportButton.setEnabled(enabled); }
        void focusSearchField();

        void paint(juce::Graphics& g) override;
        void resized() override;
        bool keyPressed(const juce::KeyPress& key) override;
        void lookAndFeelChanged() override;
        void parentHierarchyChanged() override;

        // Test and snapshot hooks
        void setSearchText(const juce::String& text);
        void showBank(int bankRow);
        int getNumBanks() const noexcept { return static_cast<int>(banks.size()); }
        int getShownBank() const noexcept { return shownBank; }
        int getNumVisibleResults() const noexcept { return static_cast<int>(visible.size()); }
        int getVisibleResultIndex(int row) const;
        void highlightResult(int row);

        static constexpr int kWidth = 420;
        static constexpr int kHeight = 330;

    private:
        struct Bank
        {
            juce::String name;
            bool favourites = false;
            PresetCategory category = PresetCategory::defaultPreset;
        };

        class BankModel;
        class PresetModel;

        struct FieldKeyForwarder : public juce::KeyListener
        {
            explicit FieldKeyForwarder(PresetBrowser& ownerToUse) : owner(ownerToUse) {}
            bool keyPressed(const juce::KeyPress& key, juce::Component*) override
            {
                return owner.handleNavigationKey(key);
            }
            PresetBrowser& owner;
        };

        void textEditorTextChanged(juce::TextEditor&) override;
        void textEditorReturnKeyPressed(juce::TextEditor&) override;
        void textEditorEscapeKeyPressed(juce::TextEditor&) override;

        bool handleNavigationKey(const juce::KeyPress& key);
        bool isSearching() const;
        int bankRowForCategory(PresetCategory category) const;
        std::vector<size_t> entriesForBank(int bankRow) const;
        void rebuildVisible(bool keepHighlight);
        void choose(int row);
        void toggleFavourite(int row);
        void moveHighlight(int delta);
        void updateEmptyText();
        void applyColours();
        juce::Rectangle<int> getBodyBounds() const;

        std::vector<Bank> banks;
        std::vector<PresetBrowserEntry> entries;
        std::vector<int> favourites;
        std::vector<size_t> visible;
        int currentIndex = -1;
        int shownBank = 0;
        bool bankChosen = false;

        std::unique_ptr<BankModel> bankModel;
        std::unique_ptr<PresetModel> presetModel;

        juce::TextEditor searchField;
        FieldKeyForwarder fieldKeys { *this };
        juce::ListBox bankList;
        juce::ListBox presetList;
        juce::Label emptyLabel;
        juce::TextButton importButton { "Import..." };
        juce::TextButton exportButton { "Export..." };
        juce::Label hintLabel;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PresetBrowser)
    };

    /** Transparent layer over the editor content that hosts the browser
        below the preset box and closes it on a click outside. */
    class PresetBrowserPopup : public juce::Component
    {
    public:
        PresetBrowserPopup();

        PresetBrowser& getBrowser() noexcept { return browser; }

        /** Places the browser under (or above) the anchor, inside this
            component's bounds. */
        void positionBelow(juce::Rectangle<int> anchor);

        std::function<void()> onDismiss;

        void mouseDown(const juce::MouseEvent& event) override;

    private:
        PresetBrowser browser;
    };
}
