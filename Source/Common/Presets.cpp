#include "Presets.h"

#include "CutoffCurve.h"

#include <algorithm>
#include <cmath>

namespace CrushJoints
{
    namespace
    {
        constexpr juce::int64 kMaxPresetFileBytes = 2 * 1024 * 1024;
        constexpr int kFileLockTimeoutMs = 2000;

        juce::String fileLockName(const juce::File& file)
        {
            return "CrushJointsPresets_"
                 + juce::String::toHexString(file.getFullPathName().hashCode64());
        }

        // Holds the inter-process lock for one read-modify-write cycle.
        class ScopedFileLock
        {
        public:
            explicit ScopedFileLock(juce::InterProcessLock& lockToUse)
                : lock(lockToUse), locked(lockToUse.enter(kFileLockTimeoutMs))
            {
            }

            ~ScopedFileLock()
            {
                if (locked)
                    lock.exit();
            }

            bool isLocked() const noexcept { return locked; }

        private:
            juce::InterProcessLock& lock;
            const bool locked;

            JUCE_DECLARE_NON_COPYABLE(ScopedFileLock)
        };

        float finiteAttribute(const juce::XmlElement& element,
                              const char* name,
                              float defaultValue)
        {
            const auto text = element.getStringAttribute(name).trim();

            if (text.isEmpty())
                return defaultValue;

            const double value = text.getDoubleValue();
            return std::isfinite(value) ? static_cast<float>(value) : defaultValue;
        }

        struct LegacyPresetData
        {
            const char* name;
            float distOn;
            float mech;
            float tube;
            float filterOn;
            float cutoffNormalized;
            float res;
            float compOn;
            float amount;
            float phat;
            float mix;
            float volumeNormalized;
        };

        // Original 20-program factory bank. Values are the normalized VST2
        // parameters from the original CamelCrusherPresetsA.fxb (verified
        // 2026-10-28); the cutoff and volume knob laws were measured on the
        // original (docs/MEASUREMENTS.md).
        constexpr LegacyPresetData kLegacyPresets[] = {
            { "Annihilate",        1, 0.000f, 0.340f, 0, 0.350f, 0.050f, 1, 0.905f, 1, 1.000f, 0.780f },
            { "American Crunch",   1, 0.280f, 1.000f, 1, 1.000f, 0.475f, 1, 0.815f, 1, 1.000f, 0.655f },
            { "American HiGain",   1, 1.000f, 1.000f, 1, 0.445f, 0.725f, 1, 0.815f, 1, 1.000f, 0.605f },
            { "British Clean",     1, 0.050f, 0.075f, 1, 1.000f, 0.000f, 1, 0.710f, 0, 1.000f, 0.840f },
            { "British Crunch",    1, 0.280f, 1.000f, 1, 1.000f, 0.050f, 1, 0.815f, 1, 1.000f, 0.645f },
            { "British HiGain",    1, 1.000f, 1.000f, 1, 1.000f, 1.000f, 1, 1.000f, 1, 1.000f, 0.640f },
            { "Bass Maker",        1, 0.020f, 0.625f, 1, 0.170f, 0.125f, 1, 0.725f, 1, 1.000f, 0.775f },
            { "Clean Rainbow",     0, 0.020f, 0.000f, 1, 0.825f, 1.000f, 1, 0.910f, 0, 1.000f, 0.700f },
            { "Tube Warmth",       1, 0.000f, 0.370f, 1, 1.000f, 0.190f, 0, 0.000f, 0, 1.000f, 1.000f },
            { "Dark Crunch",       1, 0.895f, 0.000f, 1, 0.945f, 0.170f, 1, 0.910f, 0, 1.000f, 0.615f },
            { "Destroyer",         1, 0.800f, 0.940f, 1, 0.580f, 1.000f, 1, 0.910f, 1, 1.000f, 0.600f },
            { "Ultra Phat",        1, 0.180f, 0.985f, 0, 1.000f, 0.175f, 1, 0.670f, 0, 1.000f, 0.665f },
            { "Distort",           1, 1.000f, 1.000f, 1, 0.690f, 1.000f, 1, 0.910f, 1, 1.000f, 0.595f },
            { "Dream",             0, 0.020f, 0.000f, 1, 0.765f, 0.935f, 1, 0.910f, 0, 1.000f, 0.650f },
            { "More Beef",         1, 0.000f, 0.200f, 0, 0.500f, 0.000f, 1, 0.780f, 0, 1.000f, 0.760f },
            { "Santana Row",       1, 0.440f, 0.580f, 1, 0.615f, 0.935f, 0, 0.910f, 0, 1.000f, 0.700f },
            { "Fuzz Filter",       1, 0.205f, 0.760f, 1, 0.430f, 0.380f, 1, 0.433f, 1, 0.270f, 1.000f },
            { "Subtle Master",     1, 0.000f, 0.105f, 1, 1.000f, 0.095f, 1, 0.100f, 0, 1.000f, 1.000f },
            { "YouWereWarned",     1, 0.940f, 0.965f, 1, 0.710f, 0.345f, 1, 0.390f, 1, 0.685f, 0.645f },
            { "Turn it to 11",     1, 1.000f, 1.000f, 1, 0.695f, 1.000f, 1, 1.000f, 1, 1.000f, 0.555f },
        };

        float legacyCutoffToHz(float normalized)
        {
            // The original knob curve, 80 Hz .. 16 kHz (docs/MEASUREMENTS.md).
            return CutoffCurve::toHz(normalized);
        }

        float legacyVolumeToDb(float normalized)
        {
            // Measured on the original: linear gain = knob ^ 2.737 (knob 0.5 is 0.15).
            // The original tops out at 0 dB; our -60..+12 dB range contains it. The
            // 20 factory presets use knob values of 0.555 or more (-14.3 dB and up).
            constexpr float kExponent = 2.737f;
            const float knob = juce::jlimit(0.0f, 1.0f, normalized);

            if (knob <= 0.0f)
                return -60.0f;

            return juce::jlimit(-60.0f, 12.0f, 20.0f * kExponent * std::log10(knob));
        }
    }

    void Presets::createFactoryPresets()
    {
        factoryPresets.push_back({
            "Default",          // name
            0.0f,               // tube
            0.0f,               // mech 
            true,               // tubeOn
            16000.0f,           // cutoff
            0.0f,               // res
            false,              // lpfOn
            0.0f,               // amount
            false,              // phat
            true,               // compOn
            0.0f,               // volume
            1.0f,               // mix
            true,               // masterOn
            PresetCategory::defaultPreset // category
        });
        
        factoryPresets.push_back({
            "DRM BigBadBeat",   // name
            0.5f,               // tube
            0.3f,               // mech
            true,               // tubeOn
            4000.0f,            // cutoff
            0.2f,               // res
            true,               // lpfOn
            0.6f,               // amount
            true,               // phat
            true,               // compOn
            0.0f,               // volume
            1.0f,               // mix
            true                // masterOn
        });
        
        factoryPresets.push_back({
            "BAS FatSub",       // name
            0.7f,               // tube
            0.0f,               // mech
            true,               // tubeOn
            800.0f,             // cutoff
            0.3f,               // res
            true,               // lpfOn
            0.5f,               // amount
            true,               // phat
            true,               // compOn
            0.0f,               // volume
            1.0f,               // mix
            true                // masterOn
        });
        
        factoryPresets.push_back({
            "GTR Crunch",       // name
            0.4f,               // tube
            0.5f,               // mech
            true,               // tubeOn
            6000.0f,            // cutoff
            0.1f,               // res
            true,               // lpfOn
            0.3f,               // amount
            false,              // phat
            true,               // compOn
            0.0f,               // volume
            1.0f,               // mix
            true                // masterOn
        });

        factoryPresets.push_back({
            "SYN WarmPad",      // name
            0.3f,               // tube
            0.0f,               // mech
            true,               // tubeOn
            3000.0f,            // cutoff
            0.4f,               // res
            true,               // lpfOn
            0.2f,               // amount
            false,              // phat
            true,               // compOn
            0.0f,               // volume
            1.0f,               // mix
            true                // masterOn
        });

        factoryPresets.push_back({
            "VOX Gritty",       // name
            0.6f,               // tube
            0.2f,               // mech
            true,               // tubeOn
            5000.0f,            // cutoff
            0.15f,              // res
            true,               // lpfOn
            0.4f,               // amount
            false,              // phat
            true,               // compOn
            0.0f,               // volume
            1.0f,               // mix
            true                // masterOn
        });

        factoryPresets.push_back({
            "MAS Loudener",     // name
            0.2f,               // tube
            0.1f,               // mech
            true,               // tubeOn
            12000.0f,           // cutoff
            0.0f,               // res
            true,               // lpfOn
            0.7f,               // amount
            true,               // phat
            true,               // compOn
            2.0f,               // volume
            1.0f,               // mix
            true                // masterOn
        });

        factoryPresets.push_back({
            "DRM LoFiHit",      // name
            0.8f,               // tube
            0.6f,               // mech
            true,               // tubeOn
            2000.0f,            // cutoff
            0.5f,               // res
            true,               // lpfOn
            0.4f,               // amount
            false,              // phat
            true,               // compOn
            -2.0f,              // volume
            1.0f,               // mix
            true                // masterOn
        });

        factoryPresets.push_back({
            "SYN Screamer",     // name
            0.3f,               // tube
            0.8f,               // mech
            true,               // tubeOn
            7000.0f,            // cutoff
            0.6f,               // res
            true,               // lpfOn
            0.5f,               // amount
            true,               // phat
            true,               // compOn
            -1.0f,              // volume
            1.0f,               // mix
            true                // masterOn
        });

        factoryPresets.push_back({
            "Gentle Warmth",    // name
            0.2f,               // tube
            0.0f,               // mech
            true,               // tubeOn
            15000.0f,           // cutoff
            0.0f,               // res
            true,               // lpfOn
            0.1f,               // amount
            false,              // phat
            true,               // compOn
            0.0f,               // volume
            0.5f,               // mix
            true                // masterOn
        });

        factoryPresets.push_back({
            "Telephone",        // name
            0.1f,               // tube
            0.0f,               // mech
            true,               // tubeOn
            3500.0f,            // cutoff
            0.3f,               // res
            true,               // lpfOn
            0.0f,               // amount
            false,              // phat
            false,              // compOn
            0.0f,               // volume
            1.0f,               // mix
            true                // masterOn
        });

        factoryPresets.push_back({
            "Destroy Everything", // name
            1.0f,               // tube
            1.0f,               // mech
            true,               // tubeOn
            1000.0f,            // cutoff
            0.7f,               // res
            true,               // lpfOn
            0.8f,               // amount
            true,               // phat
            true,               // compOn
            -4.0f,              // volume
            1.0f,               // mix
            true                // masterOn
        });
    }

    Presets::Presets(juce::File file)
        : userPresetFile(std::move(file)),
          fileLock(fileLockName(userPresetFile))
    {
    }

    juce::File Presets::getUnreadableBackupFile() const
    {
        return userPresetFile.getSiblingFile(userPresetFile.getFileNameWithoutExtension()
                                             + ".unreadable"
                                             + userPresetFile.getFileExtension());
    }

    juce::File Presets::getDefaultUserPresetFile()
    {
        auto directory = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);

       #if JUCE_MAC
        directory = directory.getChildFile("Application Support");
       #endif

        return directory.getChildFile("CrushJoints").getChildFile("Presets.xml");
    }

    void Presets::initPresets()
    {
        const juce::ScopedLock lock(presetLock);

        // Factory presets are rebuilt from code every time; user presets are
        // loaded from disk after them.
        factoryPresets.clear();
        userPresets.clear();
        createFactoryPresets();
        createLegacyPresets();

       #if JUCE_MAC
        // The original location was ~/Library/CrushJoints. Move the file into
        // Application Support once, without touching files in tests that use a
        // custom preset path.
        if (userPresetFile == getDefaultUserPresetFile())
        {
            const auto legacy = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                                    .getChildFile("CrushJoints")
                                    .getChildFile("Presets.xml");

            if (! userPresetFile.existsAsFile() && legacy.existsAsFile())
            {
                userPresetFile.getParentDirectory().createDirectory();
                legacy.copyFileTo(userPresetFile);
            }
        }
       #endif

        std::vector<Preset> loaded;

        if (readUserPresetFile(loaded) == ReadResult::ok)
            userPresets = std::move(loaded);
    }

    void Presets::reloadUserPresets()
    {
        const juce::ScopedLock lock(presetLock);
        std::vector<Preset> loaded;

        switch (readUserPresetFile(loaded))
        {
            case ReadResult::ok:
                userPresets = std::move(loaded);
                break;

            case ReadResult::missing:
                userPresets.clear();
                break;

            case ReadResult::unreadable:
            case ReadResult::newerVersion:
                // Keep what we have; it may be the only good copy.
                break;
        }
    }

    int Presets::findUserPreset(const juce::String& name) const
    {
        const juce::ScopedLock lock(presetLock);

        for (size_t i = 0; i < userPresets.size(); ++i)
            if (userPresets[i].name.equalsIgnoreCase(name))
                return static_cast<int>(factoryPresets.size() + i);

        return -1;
    }

    bool Presets::refreshBeforeWrite()
    {
        std::vector<Preset> onDisk;

        switch (readUserPresetFile(onDisk))
        {
            case ReadResult::ok:
                userPresets = std::move(onDisk);
                return true;

            case ReadResult::missing:
                // Never written, or removed by the user: start from empty
                // rather than resurrecting presets from memory.
                userPresets.clear();
                return true;

            case ReadResult::newerVersion:
                // A newer CrushJoints owns this file; never downgrade it.
                return false;

            case ReadResult::unreadable:
            {
                // Keep the damaged file for recovery and continue from the
                // list loaded earlier, which may be the only good copy.
                const auto backup = getUnreadableBackupFile().getNonexistentSibling(false);
                return userPresetFile.moveFileTo(backup);
            }
        }

        return false;
    }

    int Presets::getNumPresets() const
    {
        const juce::ScopedLock lock(presetLock);
        return static_cast<int>(factoryPresets.size() + userPresets.size());
    }

    int Presets::getNumFactoryPresets() const
    {
        const juce::ScopedLock lock(presetLock);
        return static_cast<int>(factoryPresets.size());
    }

    int Presets::getNumUserPresets() const
    {
        const juce::ScopedLock lock(presetLock);
        return static_cast<int>(userPresets.size());
    }

    int Presets::getNumLegacyPresets() const
    {
        const juce::ScopedLock lock(presetLock);
        int count = 0;

        for (const auto& preset : factoryPresets)
            if (preset.category == PresetCategory::legacy)
                ++count;

        return count;
    }

    int Presets::getNumCrushClonePresets() const
    {
        const juce::ScopedLock lock(presetLock);
        int count = 0;

        for (const auto& preset : factoryPresets)
            if (preset.category == PresetCategory::crushClone)
                ++count;

        return count;
    }

    PresetCategory Presets::getPresetCategory(int index) const
    {
        const juce::ScopedLock lock(presetLock);

        if (index < 0 || index >= static_cast<int>(factoryPresets.size() + userPresets.size()))
            return PresetCategory::crushClone;

        return index < static_cast<int>(factoryPresets.size())
                   ? factoryPresets[static_cast<size_t>(index)].category
                   : PresetCategory::user;
    }

    Preset Presets::getPreset(int index) const
    {
        const juce::ScopedLock lock(presetLock);

        if (index >= 0 && index < static_cast<int>(factoryPresets.size()))
            return factoryPresets[static_cast<size_t>(index)];

        const int userIndex = index - static_cast<int>(factoryPresets.size());

        if (userIndex >= 0 && userIndex < static_cast<int>(userPresets.size()))
            return userPresets[static_cast<size_t>(userIndex)];

        return factoryPresets.empty() ? Preset{} : factoryPresets.front();
    }

    bool Presets::isFactoryPreset(int index) const
    {
        const juce::ScopedLock lock(presetLock);
        return index >= 0 && index < static_cast<int>(factoryPresets.size());
    }

    bool Presets::isUserPreset(int index) const
    {
        const juce::ScopedLock lock(presetLock);
        const int userIndex = index - static_cast<int>(factoryPresets.size());
        return userIndex >= 0 && userIndex < static_cast<int>(userPresets.size());
    }

    void Presets::createLegacyPresets()
    {
        for (const auto& legacy : kLegacyPresets)
        {
            Preset preset;
            preset.name = legacy.name;
            preset.tube = legacy.tube;
            preset.mech = legacy.mech;
            preset.tubeOn = legacy.distOn >= 0.5f;
            preset.cutoff = legacyCutoffToHz(legacy.cutoffNormalized);
            preset.res = legacy.res;
            preset.lpfOn = legacy.filterOn >= 0.5f;
            preset.amount = legacy.amount;
            preset.phat = legacy.phat >= 0.5f;
            preset.compOn = legacy.compOn >= 0.5f;
            preset.volume = legacyVolumeToDb(legacy.volumeNormalized);
            preset.mix = legacy.mix;
            preset.masterOn = true;
            preset.category = PresetCategory::legacy;
            factoryPresets.push_back(preset);
        }
    }

    int Presets::saveUserPreset(Preset preset)
    {
        const juce::ScopedLock lock(presetLock);

        preset.name = preset.name.trim().substring(0, 64);
        preset.category = PresetCategory::user;

        if (preset.name.isEmpty())
            return -1;

        for (const auto& factory : factoryPresets)
            if (factory.name.equalsIgnoreCase(preset.name))
                return -1;

        const ScopedFileLock fileGuard(fileLock);

        if (! fileGuard.isLocked() || ! refreshBeforeWrite())
            return -1;

        auto updated = userPresets;
        int userIndex = -1;

        for (int i = 0; i < static_cast<int>(updated.size()); ++i)
        {
            if (updated[static_cast<size_t>(i)].name.equalsIgnoreCase(preset.name))
            {
                userIndex = i;
                break;
            }
        }

        if (userIndex >= 0)
            updated[static_cast<size_t>(userIndex)] = preset;
        else
        {
            updated.push_back(preset);
            userIndex = static_cast<int>(updated.size()) - 1;
        }

        if (! writeUserPresets(updated))
            return -1;

        userPresets = std::move(updated);
        return static_cast<int>(factoryPresets.size()) + userIndex;
    }

    bool Presets::deleteUserPreset(int index)
    {
        const juce::ScopedLock lock(presetLock);
        const int userIndex = index - static_cast<int>(factoryPresets.size());

        if (userIndex < 0 || userIndex >= static_cast<int>(userPresets.size()))
            return false;

        // The index refers to the list the caller saw; resolve it by name
        // after re-reading, since another instance may have changed the file.
        const auto name = userPresets[static_cast<size_t>(userIndex)].name;

        const ScopedFileLock fileGuard(fileLock);

        if (! fileGuard.isLocked() || ! refreshBeforeWrite())
            return false;

        auto updated = userPresets;
        const auto found = std::find_if(updated.begin(), updated.end(),
                                        [&name](const Preset& p) { return p.name.equalsIgnoreCase(name); });

        if (found == updated.end())
            return false;

        updated.erase(found);

        if (! writeUserPresets(updated))
            return false;

        userPresets = std::move(updated);
        return true;
    }

    bool Presets::renameUserPreset(int index, const juce::String& newName)
    {
        const juce::ScopedLock lock(presetLock);
        const int userIndex = index - static_cast<int>(factoryPresets.size());

        if (userIndex < 0 || userIndex >= static_cast<int>(userPresets.size()))
            return false;

        const auto trimmed = newName.trim().substring(0, 64);

        if (trimmed.isEmpty())
            return false;

        for (const auto& factory : factoryPresets)
            if (factory.name.equalsIgnoreCase(trimmed))
                return false;

        const auto oldName = userPresets[static_cast<size_t>(userIndex)].name;

        const ScopedFileLock fileGuard(fileLock);

        if (! fileGuard.isLocked() || ! refreshBeforeWrite())
            return false;

        int target = -1;

        for (int i = 0; i < static_cast<int>(userPresets.size()); ++i)
            if (userPresets[static_cast<size_t>(i)].name.equalsIgnoreCase(oldName))
                target = i;

        if (target < 0)
            return false;

        for (int i = 0; i < static_cast<int>(userPresets.size()); ++i)
            if (i != target && userPresets[static_cast<size_t>(i)].name.equalsIgnoreCase(trimmed))
                return false;

        auto updated = userPresets;
        updated[static_cast<size_t>(target)].name = trimmed;

        if (! writeUserPresets(updated))
            return false;

        userPresets = std::move(updated);
        return true;
    }

    Presets::ReadResult Presets::readUserPresetFile(std::vector<Preset>& result) const
    {
        result.clear();

        if (! userPresetFile.existsAsFile())
            return ReadResult::missing;

        if (userPresetFile.getSize() > kMaxPresetFileBytes)
            return ReadResult::unreadable;

        const auto text = userPresetFile.loadFileAsString();

        // JUCE's XML parser expands external DTD entities by reading local
        // files. A preset file never needs a DTD, so reject one outright.
        if (text.containsIgnoreCase("<!DOCTYPE") || text.containsIgnoreCase("<!ENTITY"))
            return ReadResult::unreadable;

        auto xml = juce::XmlDocument::parse(text);

        if (xml == nullptr || ! xml->hasTagName("CRUSHJOINTS_PRESETS"))
            return ReadResult::unreadable;

        if (xml->getIntAttribute("version", 1) > 1)
            return ReadResult::newerVersion;

        for (auto* element = xml->getFirstChildElement();
             element != nullptr;
             element = element->getNextElement())
        {
            if (! element->hasTagName("PRESET"))
                continue;

            Preset preset;
            preset.name = element->getStringAttribute("name").trim().substring(0, 64);

            if (preset.name.isEmpty())
                continue;

            bool factoryName = false;

            for (const auto& factory : factoryPresets)
            {
                if (factory.name.equalsIgnoreCase(preset.name))
                {
                    factoryName = true;
                    break;
                }
            }

            if (factoryName)
                continue;

            preset.tube = juce::jlimit(0.0f, 1.0f,
                                       finiteAttribute(*element, "tube", 0.0f));
            preset.mech = juce::jlimit(0.0f, 1.0f,
                                       finiteAttribute(*element, "mech", 0.0f));
            preset.tubeOn = element->getBoolAttribute("tubeOn", true);
            preset.cutoff = juce::jlimit(CutoffCurve::kMinHz, CutoffCurve::kMaxHz,
                                         finiteAttribute(*element, "cutoff",
                                                         CutoffCurve::kMaxHz));
            preset.res = juce::jlimit(0.0f, 1.0f,
                                      finiteAttribute(*element, "res", 0.0f));
            preset.lpfOn = element->getBoolAttribute("lpfOn", false);
            preset.amount = juce::jlimit(0.0f, 1.0f,
                                         finiteAttribute(*element, "amount", 0.0f));
            preset.phat = element->getBoolAttribute("phat", false);
            preset.compOn = element->getBoolAttribute("compOn", true);
            preset.volume = juce::jlimit(-60.0f, 12.0f,
                                         finiteAttribute(*element, "volume", 0.0f));
            preset.mix = juce::jlimit(0.0f, 1.0f,
                                      finiteAttribute(*element, "mix", 1.0f));
            preset.masterOn = element->getBoolAttribute("masterOn", true);
            preset.inputTrim = juce::jlimit(-24.0f, 24.0f,
                                            finiteAttribute(*element, "inputTrim", 0.0f));
            preset.gainMatch = element->getBoolAttribute("gainMatch", false);

            ChainOrder loadedOrder = kDefaultChainOrder;
            bool orderValid = true;

            for (int i = 0; i < kNumStages; ++i)
            {
                const auto id = element->getStringAttribute("stage" + juce::String(i));

                if (id.isEmpty())
                    continue;

                Stage stage;

                if (! stageFromId(id, stage))
                {
                    orderValid = false;
                    break;
                }

                loadedOrder[static_cast<size_t>(i)] = stage;
            }

            if (orderValid && isValidChainOrder(loadedOrder))
                preset.chainOrder = loadedOrder;

            preset.category = PresetCategory::user;

            bool duplicate = false;

            for (const auto& existing : result)
            {
                if (existing.name.equalsIgnoreCase(preset.name))
                {
                    duplicate = true;
                    break;
                }
            }

            if (! duplicate)
                result.push_back(preset);
        }

        return ReadResult::ok;
    }

    bool Presets::writeUserPresets(const std::vector<Preset>& presetsToWrite) const
    {
        juce::XmlElement root("CRUSHJOINTS_PRESETS");
        root.setAttribute("version", 1);

        for (const auto& preset : presetsToWrite)
        {
            auto* element = root.createNewChildElement("PRESET");

            element->setAttribute("name", preset.name);
            element->setAttribute("tube", preset.tube);
            element->setAttribute("mech", preset.mech);
            element->setAttribute("tubeOn", preset.tubeOn ? 1 : 0);
            element->setAttribute("cutoff", preset.cutoff);
            element->setAttribute("res", preset.res);
            element->setAttribute("lpfOn", preset.lpfOn ? 1 : 0);
            element->setAttribute("amount", preset.amount);
            element->setAttribute("phat", preset.phat ? 1 : 0);
            element->setAttribute("compOn", preset.compOn ? 1 : 0);
            element->setAttribute("volume", preset.volume);
            element->setAttribute("mix", preset.mix);
            element->setAttribute("masterOn", preset.masterOn ? 1 : 0);
            element->setAttribute("inputTrim", preset.inputTrim);
            element->setAttribute("gainMatch", preset.gainMatch ? 1 : 0);

            for (int i = 0; i < kNumStages; ++i)
                element->setAttribute("stage" + juce::String(i),
                                      stageId(preset.chainOrder[static_cast<size_t>(i)]));
        }

        const auto parent = userPresetFile.getParentDirectory();

        if (! parent.exists() && ! parent.createDirectory().wasOk())
            return false;

        juce::MemoryOutputStream memory;
        root.writeTo(memory);

        const auto size = memory.getDataSize();

        if (size == 0)
            return false;

        const auto temporary = userPresetFile.getSiblingFile(userPresetFile.getFileName() + ".tmp");
        temporary.deleteFile();

        {
            juce::FileOutputStream out(temporary);

            if (! out.openedOk())
                return false;

            if (! out.write(memory.getData(), size)
                || out.getStatus().failed())
            {
                temporary.deleteFile();
                return false;
            }

            out.flush();

            if (out.getStatus().failed())
            {
                temporary.deleteFile();
                return false;
            }
        }

        if (temporary.getSize() != static_cast<juce::int64>(size))
        {
            temporary.deleteFile();
            return false;
        }

        const bool replaced = userPresetFile.existsAsFile()
                                  ? temporary.replaceFileIn(userPresetFile)
                                  : temporary.moveFileTo(userPresetFile);

        if (! replaced)
            temporary.deleteFile();

        return replaced;
    }
}
