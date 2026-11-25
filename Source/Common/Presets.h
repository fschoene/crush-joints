#pragma once

#include <juce_core/juce_core.h>
#include <vector>
#include "ChainOrder.h"

namespace CrushJoints
{
    enum class PresetCategory
    {
        defaultPreset,
        legacy,
        crushClone,
        user
    };

    /** Bank name shown in the preset menu and the search results. */
    juce::String getPresetCategoryName(PresetCategory category);

    /** Preset search: every whitespace-separated word of the query must
        appear (case-insensitively) in the preset name or be a whole word of
        its bank name. An empty query matches everything. */
    bool presetMatchesSearch(const juce::String& presetName,
                             const juce::String& bankName,
                             const juce::String& query);

    struct Preset
    {
        juce::String name;
        float tube = 0.0f;
        float mech = 0.0f;
        bool tubeOn = true;
        float cutoff = 16000.0f;
        float res = 0.0f;
        bool lpfOn = false;
        float amount = 0.0f;
        bool phat = false;
        bool compOn = true;
        float volume = 0.0f;
        float mix = 1.0f;
        bool masterOn = true;
        PresetCategory category = PresetCategory::crushClone;
        float inputTrim = 0.0f;
        bool gainMatch = false;
        ChainOrder chainOrder = kDefaultChainOrder;
    };

    /**
        Preset bank: the Default preset, 11 CrushClone presets, 20 original
        Legacy/Original presets and user presets loaded from an XML file in the
        user application data directory.

        User presets are stored outside the plugin binary so they survive
        rebuilds. Program indices are Default (0), CrushClone (1-11),
        Legacy/Original (12-31), then user presets in the order they were added.
    */
    class Presets
    {
    public:
        explicit Presets(juce::File userPresetFile = getDefaultUserPresetFile());

        void initPresets();

        int getNumPresets() const;
        int getNumFactoryPresets() const;
        int getNumUserPresets() const;
        int getNumLegacyPresets() const;
        int getNumCrushClonePresets() const;

        Preset getPreset(int index) const;
        PresetCategory getPresetCategory(int index) const;

        bool isUserPreset(int index) const;
        bool isFactoryPreset(int index) const;

        /** Adds a user preset or overwrites a user preset with the same name.
            Returns the combined program index, or -1 on failure. */
        int saveUserPreset(Preset preset);

        /** Deletes a user preset. Factory presets cannot be deleted. */
        bool deleteUserPreset(int index);

        /** Renames a user preset. Factory presets cannot be renamed. */
        bool renameUserPreset(int index, const juce::String& newName);

        /** Re-reads the user presets from disk, so presets saved by other
            plugin instances appear. Keeps the current list if the file
            cannot be read. */
        void reloadUserPresets();

        /** Combined program index of the user preset with this name
            (case-insensitive), or -1. */
        int findUserPreset(const juce::String& name) const;

        /** Favourites are stored by name in the user library file, so they
            are shared by every instance. Preset names are unique across the
            bank (user presets cannot reuse a factory name). */
        bool isFavourite(int index) const;

        /** Adds or removes a favourite and writes the library. Returns false
            if the preset does not exist or the library cannot be written. */
        bool setFavourite(int index, bool shouldBeFavourite);

        /** Combined program indices of the favourites, in the order they
            were added. */
        std::vector<int> getFavouriteIndices() const;

        /** Writes the user presets (without favourites) to another file in
            the library format. */
        bool exportUserPresets(const juce::File& destination) const;

        struct ImportResult
        {
            bool ok = false;
            int added = 0;      // new presets, including renamed ones
            int renamed = 0;    // added under "Name (2)" because the name was taken
            int unchanged = 0;  // already present with identical settings
        };

        /** Adds the presets from a library file to the user presets. Names
            that clash with a factory or user preset get a numbered suffix;
            presets already present with the same settings are skipped. */
        ImportResult importUserPresets(const juce::File& source);

        /** Sibling file an unreadable library is moved to before a write. */
        juce::File getUnreadableBackupFile() const;

        static juce::File getDefaultUserPresetFile();

        const juce::File& getUserPresetFile() const noexcept { return userPresetFile; }

    private:
        void createFactoryPresets();
        void createLegacyPresets();
        enum class ReadResult
        {
            ok,
            missing,
            unreadable,   // too large, DTD, parse error or foreign root
            newerVersion
        };

        ReadResult readUserPresetFile(std::vector<Preset>& result,
                                      juce::StringArray& favouriteNames) const;

        ReadResult readLibraryFile(const juce::File& file,
                                   std::vector<Preset>& result,
                                   juce::StringArray* favouriteNames,
                                   bool skipFactoryNames) const;

        /** Preset at a combined index, or nullptr. Needs presetLock. */
        const Preset* presetAt(int index) const;

        /** Called with presetLock and the file lock held, before every
            read-modify-write. Refreshes userPresets from disk so changes made
            by other instances are kept. Returns false if the library must not
            be written (written by a newer version, or an unreadable file
            could not be moved aside). */
        bool refreshBeforeWrite();

        bool writeUserPresets(const std::vector<Preset>& presetsToWrite,
                              const juce::StringArray& favouriteNames) const;

        bool writeLibraryFile(const juce::File& file,
                              const std::vector<Preset>& presetsToWrite,
                              const juce::StringArray& favouriteNames) const;

        std::vector<Preset> factoryPresets;
        std::vector<Preset> userPresets;
        juce::StringArray favourites;
        juce::File userPresetFile;
        mutable juce::CriticalSection presetLock;

        // Serialises read-modify-write cycles between plugin instances,
        // including instances in other processes.
        juce::InterProcessLock fileLock;
    };
}
