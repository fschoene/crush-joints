#include "PresetBrowser.h"

#include "CrushJointsLookAndFeel.h"
#include "UiTheme.h"

namespace CrushJoints
{
    namespace
    {
        constexpr int kRowHeight = 22;
        constexpr int kStarWidth = 24;
        constexpr int kBankWidth = 160;

        UiTokens tokensFor(const juce::Component& component)
        {
            if (auto* lf = dynamic_cast<const CrushJointsLookAndFeel*>(&component.getLookAndFeel()))
                return lf->getTokens();

            return uiTokensForStyle(UiStyle::risograph);
        }

        juce::Path makeStar(juce::Rectangle<float> area)
        {
            juce::Path star;
            const auto radius = juce::jmin(area.getWidth(), area.getHeight()) * 0.5f;
            star.addStar(area.getCentre(), 5, radius * 0.45f, radius,
                         juce::MathConstants<float>::pi);
            return star;
        }

        juce::Path makeChevron(juce::Rectangle<float> area)
        {
            juce::Path chevron;
            const auto c = area.getCentre();
            chevron.startNewSubPath(c.x - 2.0f, c.y - 4.0f);
            chevron.lineTo(c.x + 2.0f, c.y);
            chevron.lineTo(c.x - 2.0f, c.y + 4.0f);
            return chevron;
        }

        juce::String shortBankName(PresetCategory category)
        {
            return category == PresetCategory::legacy ? juce::String("Legacy")
                                                      : getPresetCategoryName(category);
        }
    }

    //==========================================================================
    class PresetBrowser::BankModel : public juce::ListBoxModel
    {
    public:
        explicit BankModel(PresetBrowser& ownerToUse) : owner(ownerToUse) {}

        int getNumRows() override { return owner.getNumBanks(); }

        void paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool) override
        {
            if (row < 0 || row >= owner.getNumBanks())
                return;

            const auto tokens = tokensFor(owner);
            const auto& bank = owner.banks[static_cast<size_t>(row)];
            const bool active = row == owner.shownBank && ! owner.isSearching();

            auto area = juce::Rectangle<int>(0, 0, width, height);

            if (active)
            {
                g.setColour(tokens.ink);
                g.fillRoundedRectangle(area.toFloat().reduced(2.0f, 1.0f), tokens.cornerRadius);
            }

            const auto text = active ? tokens.paper
                                     : (owner.isSearching() ? tokens.dim : tokens.ink);
            area.reduce(8, 0);

            const auto count = static_cast<int>(owner.entriesForBank(row).size());
            const auto chevronArea = area.removeFromRight(10).toFloat();
            g.setColour(text);
            g.strokePath(makeChevron(chevronArea), juce::PathStrokeType(1.5f));

            const auto countArea = area.removeFromRight(24);
            g.setColour(active ? tokens.paper.withAlpha(0.7f) : tokens.dim);
            g.setFont(uiValueFont(10.0f));
            g.drawText(juce::String(count), countArea, juce::Justification::centredRight, false);

            if (bank.favourites)
            {
                const auto starArea = area.removeFromLeft(14).toFloat().withSizeKeepingCentre(12.0f, 12.0f);
                g.setColour(active ? tokens.paper : tokens.accent);
                g.fillPath(makeStar(starArea));
                area.removeFromLeft(4);
            }

            g.setColour(text);
            g.setFont(uiButtonFont(10.5f));
            g.drawFittedText(bank.name.toUpperCase(), area, juce::Justification::centredLeft, 1, 0.85f);
        }

        void listBoxItemClicked(int row, const juce::MouseEvent&) override
        {
            if (owner.isSearching())
                owner.searchField.clear();

            owner.showBank(row);
            owner.focusSearchField();
        }

        void selectedRowsChanged(int row) override
        {
            // Hovering a bank opens it, like a submenu. While searching the
            // results span every bank, so hovering does nothing.
            if (row >= 0 && ! owner.isSearching() && row != owner.shownBank)
                owner.showBank(row);
        }

        juce::String getNameForRow(int row) override
        {
            if (row < 0 || row >= owner.getNumBanks())
                return {};

            return owner.banks[static_cast<size_t>(row)].name + " bank, "
                 + juce::String(owner.entriesForBank(row).size()) + " presets";
        }

    private:
        PresetBrowser& owner;
    };

    //==========================================================================
    class PresetBrowser::PresetModel : public juce::ListBoxModel
    {
    public:
        explicit PresetModel(PresetBrowser& ownerToUse) : owner(ownerToUse) {}

        int getNumRows() override { return owner.getNumVisibleResults(); }

        void paintListBoxItem(int row, juce::Graphics& g, int width, int height,
                              bool rowIsSelected) override
        {
            if (row < 0 || row >= owner.getNumVisibleResults())
                return;

            const auto tokens = tokensFor(owner);
            const auto& entry = owner.entries[owner.visible[static_cast<size_t>(row)]];
            const bool isCurrent = entry.index == owner.currentIndex;

            auto area = juce::Rectangle<int>(0, 0, width, height);

            if (rowIsSelected)
            {
                g.setColour(tokens.ink);
                g.fillRoundedRectangle(area.toFloat().reduced(2.0f, 1.0f), tokens.cornerRadius);
            }

            const auto text = rowIsSelected ? tokens.paper : tokens.ink;

            if (isCurrent)
            {
                g.setColour(tokens.accent);
                g.fillRoundedRectangle(juce::Rectangle<float>(4.0f, 5.0f, 3.0f,
                                                              static_cast<float>(height) - 10.0f),
                                       1.5f);
            }

            area.removeFromLeft(12);
            const auto starArea = area.removeFromRight(kStarWidth).toFloat()
                                      .withSizeKeepingCentre(13.0f, 13.0f);
            const auto star = makeStar(starArea);

            if (entry.favourite)
            {
                g.setColour(tokens.accent);
                g.fillPath(star);
                g.setColour(rowIsSelected ? tokens.paper : tokens.ink);
                g.strokePath(star, juce::PathStrokeType(1.0f));
            }
            else
            {
                g.setColour(text.withAlpha(rowIsSelected ? 0.8f : 0.4f));
                g.strokePath(star, juce::PathStrokeType(1.2f));
            }

            if (owner.isSearching())
            {
                const auto bankArea = area.removeFromRight(72);
                g.setColour(rowIsSelected ? tokens.paper.withAlpha(0.7f) : tokens.dim);
                g.setFont(uiLabelFont(9.5f));
                g.drawText(shortBankName(entry.category).toUpperCase(), bankArea,
                           juce::Justification::centredRight, true);
                area.removeFromRight(6);
            }

            g.setColour(text);
            g.setFont(juce::Font(juce::FontOptions(13.0f, isCurrent ? juce::Font::bold
                                                                    : juce::Font::plain)));
            g.drawFittedText(entry.name, area, juce::Justification::centredLeft, 1, 0.9f);
        }

        void listBoxItemClicked(int row, const juce::MouseEvent& event) override
        {
            const auto x = event.getEventRelativeTo(&owner.presetList).x;

            if (x >= owner.presetList.getVisibleRowWidth() - kStarWidth)
                owner.toggleFavourite(row);
            else
                owner.choose(row);
        }

        void returnKeyPressed(int row) override { owner.choose(row); }

        juce::String getNameForRow(int row) override
        {
            if (row < 0 || row >= owner.getNumVisibleResults())
                return {};

            const auto& entry = owner.entries[owner.visible[static_cast<size_t>(row)]];
            juce::String name = entry.name + ", " + getPresetCategoryName(entry.category);

            if (entry.favourite)
                name << ", favourite";

            if (entry.index == owner.currentIndex)
                name << ", current";

            return name;
        }

        juce::String getTooltipForRow(int) override
        {
           #if JUCE_MAC
            const juce::String shortcut("Cmd+D");
           #else
            const juce::String shortcut("Ctrl+D");
           #endif

            return "Click to load. Click the star (or press " + shortcut
                 + ") to toggle the favourite.";
        }

    private:
        PresetBrowser& owner;
    };

    //==========================================================================
    PresetBrowser::PresetBrowser()
        : bankModel(std::make_unique<BankModel>(*this)),
          presetModel(std::make_unique<PresetModel>(*this))
    {
        setTitle("Preset browser");
        setDescription("Search, browse banks and mark favourite presets");

        banks.push_back({ "Favourites", true, PresetCategory::defaultPreset });
        banks.push_back({ getPresetCategoryName(PresetCategory::defaultPreset), false,
                          PresetCategory::defaultPreset });
        banks.push_back({ getPresetCategoryName(PresetCategory::legacy), false,
                          PresetCategory::legacy });
        banks.push_back({ getPresetCategoryName(PresetCategory::crushClone), false,
                          PresetCategory::crushClone });
        banks.push_back({ getPresetCategoryName(PresetCategory::user), false,
                          PresetCategory::user });

        searchField.setTitle("Search presets");
        searchField.setDescription("Type to search every bank by preset or bank name");
        searchField.setEscapeAndReturnKeysConsumed(true);
        searchField.setFont(juce::Font(juce::FontOptions(13.0f)));
        searchField.setIndents(8, 6);
        searchField.addListener(this);
        searchField.addKeyListener(&fieldKeys);
        addAndMakeVisible(searchField);

        bankList.setModel(bankModel.get());
        bankList.setRowHeight(kRowHeight + 4);
        bankList.setMouseMoveSelectsRows(true);
        bankList.setTitle("Preset banks");
        bankList.setWantsKeyboardFocus(false);
        addAndMakeVisible(bankList);

        presetList.setModel(presetModel.get());
        presetList.setRowHeight(kRowHeight);
        presetList.setMouseMoveSelectsRows(true);
        presetList.setTitle("Presets");
        presetList.setWantsKeyboardFocus(false);
        addAndMakeVisible(presetList);

        emptyLabel.setJustificationType(juce::Justification::centred);
        emptyLabel.setInterceptsMouseClicks(false, false);
        emptyLabel.setFont(juce::Font(juce::FontOptions(12.0f)));
        addChildComponent(emptyLabel);

        importButton.setTooltip("Add the presets of a CrushJoints preset file to the User bank");
        importButton.onClick = [this] { if (onImport != nullptr) onImport(); };
        addAndMakeVisible(importButton);

        exportButton.setTooltip("Save the User bank to a preset file");
        exportButton.onClick = [this] { if (onExport != nullptr) onExport(); };
        addAndMakeVisible(exportButton);

        hintLabel.setText("STAR = FAVOURITE    ESC = CLOSE", juce::dontSendNotification);
        hintLabel.setJustificationType(juce::Justification::centredRight);
        hintLabel.setFont(uiLabelFont());
        hintLabel.setInterceptsMouseClicks(false, false);
        addAndMakeVisible(hintLabel);

        setSize(kWidth, kHeight);
        applyColours();
    }

    PresetBrowser::~PresetBrowser()
    {
        searchField.removeKeyListener(&fieldKeys);
        bankList.setModel(nullptr);
        presetList.setModel(nullptr);
    }

    void PresetBrowser::setEntries(std::vector<PresetBrowserEntry> newEntries,
                                   std::vector<int> favouriteOrder,
                                   int newCurrentIndex)
    {
        entries = std::move(newEntries);
        favourites = std::move(favouriteOrder);
        currentIndex = newCurrentIndex;

        // The first time, open the bank that holds the current preset.
        if (! bankChosen)
        {
            for (const auto& entry : entries)
                if (entry.index == currentIndex)
                    shownBank = bankRowForCategory(entry.category);

            bankChosen = true;
        }

        bankList.updateContent();
        bankList.repaint();
        rebuildVisible(true);
    }

    void PresetBrowser::focusSearchField()
    {
        if (isShowing())
            searchField.grabKeyboardFocus();
    }

    juce::Rectangle<int> PresetBrowser::getBodyBounds() const
    {
        const auto shadow = juce::roundToInt(tokensFor(*this).shadowOffset);
        return getLocalBounds().withTrimmedRight(shadow).withTrimmedBottom(shadow);
    }

    void PresetBrowser::paint(juce::Graphics& g)
    {
        const auto tokens = tokensFor(*this);
        const auto body = getBodyBounds().toFloat();
        const auto inset = tokens.borderWidth * 0.5f;

        g.setColour(tokens.ink.withAlpha(tokens.shadowAlpha));
        g.fillRoundedRectangle(body.translated(tokens.shadowOffset, tokens.shadowOffset)
                                   .reduced(inset),
                               tokens.cornerRadius);

        g.setColour(tokens.paper);
        g.fillRoundedRectangle(body.reduced(inset), tokens.cornerRadius);

        // Bank column on the darker paper, like a docked submenu.
        const auto column = bankList.getBounds().toFloat().expanded(4.0f, 4.0f);
        g.setColour(tokens.paper2);
        g.fillRoundedRectangle(column, tokens.cornerRadius);

        const auto rule = juce::jmax(1.0f, tokens.borderWidth * 0.5f);
        g.setColour(tokens.ink.withAlpha(juce::jmax(0.35f, tokens.ruleOpacity)));
        g.fillRect(juce::Rectangle<float>(body.getX() + 8.0f,
                                          static_cast<float>(importButton.getY()) - 6.0f - rule * 0.5f,
                                          body.getWidth() - 16.0f, rule));

        g.setColour(tokens.ink);
        g.drawRoundedRectangle(body.reduced(inset), tokens.cornerRadius, tokens.borderWidth);
    }

    void PresetBrowser::resized()
    {
        const auto tokens = tokensFor(*this);
        auto area = getBodyBounds().reduced(juce::roundToInt(tokens.borderWidth) + 6);

        searchField.setBounds(area.removeFromTop(28));
        area.removeFromTop(10);

        auto footer = area.removeFromBottom(26);
        area.removeFromBottom(12);

        importButton.setBounds(footer.removeFromLeft(74));
        footer.removeFromLeft(6);
        exportButton.setBounds(footer.removeFromLeft(74));
        footer.removeFromLeft(6);
        hintLabel.setBounds(footer);

        auto banksArea = area.removeFromLeft(kBankWidth).reduced(4);
        bankList.setBounds(banksArea);
        area.removeFromLeft(8);
        presetList.setBounds(area);
        emptyLabel.setBounds(area.reduced(8));
    }

    void PresetBrowser::lookAndFeelChanged()
    {
        applyColours();
        resized();
        repaint();
    }

    void PresetBrowser::parentHierarchyChanged()
    {
        // The skin comes from the editor, so it is only known now.
        lookAndFeelChanged();
    }

    void PresetBrowser::applyColours()
    {
        const auto tokens = tokensFor(*this);

        for (auto* list : { &bankList, &presetList })
        {
            list->setColour(juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
            list->setColour(juce::ListBox::outlineColourId, juce::Colours::transparentBlack);
        }

        searchField.setColour(juce::TextEditor::backgroundColourId, tokens.paper2);
        searchField.setColour(juce::TextEditor::textColourId, tokens.ink);
        searchField.setColour(juce::TextEditor::outlineColourId, tokens.ink);
        searchField.setColour(juce::TextEditor::focusedOutlineColourId, tokens.accent);
        searchField.setTextToShowWhenEmpty("Search all presets...", tokens.dim);
        searchField.applyColourToAllText(tokens.ink);

        emptyLabel.setColour(juce::Label::textColourId, tokens.dim);
        hintLabel.setColour(juce::Label::textColourId, tokens.dim);
    }

    bool PresetBrowser::keyPressed(const juce::KeyPress& key)
    {
        return handleNavigationKey(key);
    }

    bool PresetBrowser::handleNavigationKey(const juce::KeyPress& key)
    {
        if (key == juce::KeyPress::upKey || key == juce::KeyPress::downKey)
        {
            moveHighlight(key == juce::KeyPress::upKey ? -1 : 1);
            return true;
        }

        if (key == juce::KeyPress::pageUpKey || key == juce::KeyPress::pageDownKey)
        {
            const int page = juce::jmax(1, presetList.getHeight() / kRowHeight - 1);
            moveHighlight(key == juce::KeyPress::pageUpKey ? -page : page);
            return true;
        }

        if (! isSearching()
            && (key == juce::KeyPress::leftKey || key == juce::KeyPress::rightKey))
        {
            const int delta = key == juce::KeyPress::leftKey ? -1 : 1;
            showBank(juce::jlimit(0, getNumBanks() - 1, shownBank + delta));
            return true;
        }

        if (key.getModifiers().isCommandDown() && key.getKeyCode() == 'D')
        {
            toggleFavourite(presetList.getSelectedRow());
            return true;
        }

        if (key == juce::KeyPress::escapeKey)
        {
            if (onClose != nullptr)
                onClose();

            return true;
        }

        return false;
    }

    void PresetBrowser::setSearchText(const juce::String& text)
    {
        searchField.setText(text, true);
        rebuildVisible(false);
    }

    void PresetBrowser::showBank(int bankRow)
    {
        if (bankRow < 0 || bankRow >= getNumBanks())
            return;

        shownBank = bankRow;
        bankList.selectRow(bankRow, true, true);
        bankList.repaint();
        rebuildVisible(false);
    }

    int PresetBrowser::getVisibleResultIndex(int row) const
    {
        if (row < 0 || row >= static_cast<int>(visible.size()))
            return -1;

        return entries[visible[static_cast<size_t>(row)]].index;
    }

    void PresetBrowser::highlightResult(int row)
    {
        presetList.selectRow(row);
    }

    void PresetBrowser::textEditorTextChanged(juce::TextEditor&)
    {
        bankList.repaint();
        rebuildVisible(false);
    }

    void PresetBrowser::textEditorReturnKeyPressed(juce::TextEditor&)
    {
        choose(juce::jmax(0, presetList.getSelectedRow()));
    }

    void PresetBrowser::textEditorEscapeKeyPressed(juce::TextEditor&)
    {
        if (onClose != nullptr)
            onClose();
    }

    bool PresetBrowser::isSearching() const
    {
        return searchField.getText().trim().isNotEmpty();
    }

    int PresetBrowser::bankRowForCategory(PresetCategory category) const
    {
        for (size_t i = 0; i < banks.size(); ++i)
            if (! banks[i].favourites && banks[i].category == category)
                return static_cast<int>(i);

        return 0;
    }

    std::vector<size_t> PresetBrowser::entriesForBank(int bankRow) const
    {
        std::vector<size_t> result;

        if (bankRow < 0 || bankRow >= getNumBanks())
            return result;

        const auto& bank = banks[static_cast<size_t>(bankRow)];

        if (bank.favourites)
        {
            for (const int index : favourites)
                for (size_t i = 0; i < entries.size(); ++i)
                    if (entries[i].index == index)
                        result.push_back(i);

            return result;
        }

        for (size_t i = 0; i < entries.size(); ++i)
            if (entries[i].category == bank.category)
                result.push_back(i);

        return result;
    }

    void PresetBrowser::rebuildVisible(bool keepHighlight)
    {
        const int previousIndex = getVisibleResultIndex(presetList.getSelectedRow());
        const auto query = searchField.getText();

        visible.clear();

        if (isSearching())
        {
            for (size_t i = 0; i < entries.size(); ++i)
                if (presetMatchesSearch(entries[i].name,
                                        getPresetCategoryName(entries[i].category), query))
                    visible.push_back(i);
        }
        else
        {
            visible = entriesForBank(shownBank);
        }

        presetList.updateContent();

        // Keep the highlighted preset when only the data changed; otherwise
        // start on the current preset, or the first result while searching.
        int highlight = isSearching() ? 0 : -1;
        const int wanted = keepHighlight && previousIndex >= 0 ? previousIndex : currentIndex;

        for (size_t row = 0; row < visible.size(); ++row)
            if (entries[visible[row]].index == wanted)
                highlight = static_cast<int>(row);

        if (highlight >= 0 && highlight < static_cast<int>(visible.size()))
        {
            presetList.selectRow(highlight);
        }
        else
        {
            presetList.deselectAllRows();
            presetList.scrollToEnsureRowIsOnscreen(0);
        }

        updateEmptyText();
        presetList.repaint();
    }

    void PresetBrowser::updateEmptyText()
    {
        juce::String text;

        if (visible.empty())
        {
            if (isSearching())
                text = "No presets match.";
            else if (banks[static_cast<size_t>(shownBank)].favourites)
                text = "No favourites yet.\nClick the star next to a preset to add it.";
            else if (banks[static_cast<size_t>(shownBank)].category == PresetCategory::user)
                text = "No user presets yet.\nUse Save... to add one.";
        }

        emptyLabel.setText(text, juce::dontSendNotification);
        emptyLabel.setVisible(text.isNotEmpty());
    }

    void PresetBrowser::choose(int row)
    {
        const int index = getVisibleResultIndex(row);

        if (index < 0)
            return;

        if (onChoose != nullptr)
            onChoose(index);
    }

    void PresetBrowser::toggleFavourite(int row)
    {
        if (row < 0 || row >= static_cast<int>(visible.size()))
            return;

        auto& entry = entries[visible[static_cast<size_t>(row)]];
        const bool newState = ! entry.favourite;

        if (onSetFavourite != nullptr && ! onSetFavourite(entry.index, newState))
            return;

        // The editor normally refreshes the entries right after this; keep
        // the local copy consistent until it does.
        entry.favourite = newState;

        if (newState)
        {
            if (std::find(favourites.begin(), favourites.end(), entry.index) == favourites.end())
                favourites.push_back(entry.index);
        }
        else
        {
            favourites.erase(std::remove(favourites.begin(), favourites.end(), entry.index),
                             favourites.end());
        }

        bankList.repaint();
        presetList.repaintRow(row);
    }

    void PresetBrowser::moveHighlight(int delta)
    {
        if (visible.empty())
            return;

        const int selected = presetList.getSelectedRow();
        const int row = selected < 0 ? (delta > 0 ? 0 : static_cast<int>(visible.size()) - 1)
                                     : juce::jlimit(0, static_cast<int>(visible.size()) - 1,
                                                    selected + delta);
        presetList.selectRow(row);
    }

    //==========================================================================
    PresetBrowserPopup::PresetBrowserPopup()
    {
        setInterceptsMouseClicks(true, true);
        addAndMakeVisible(browser);
    }

    void PresetBrowserPopup::positionBelow(juce::Rectangle<int> anchor)
    {
        const auto area = getLocalBounds().reduced(4);
        auto bounds = juce::Rectangle<int>(anchor.getX(), anchor.getBottom() + 4,
                                           PresetBrowser::kWidth, PresetBrowser::kHeight);

        if (bounds.getBottom() > area.getBottom())
            bounds.setY(anchor.getY() - 4 - bounds.getHeight());

        browser.setBounds(bounds.constrainedWithin(area));
    }

    void PresetBrowserPopup::mouseDown(const juce::MouseEvent& event)
    {
        // Only clicks outside the browser reach this layer.
        if (event.eventComponent == this && onDismiss != nullptr)
            onDismiss();
    }
}
