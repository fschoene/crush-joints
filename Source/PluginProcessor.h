#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Common/UiStyle.h"
#include <array>
#include <atomic>
#include "DSP/Distortion.h"
#include "DSP/LadderFilter.h"
#include "DSP/Compressor.h"
#include "DSP/Master.h"
#include "Common/Presets.h"

using CrushJoints::ChainOrder;
using CrushJoints::Stage;
using CrushJoints::kDefaultChainOrder;

//==============================================================================
class CrushJointsAudioProcessor : public juce::AudioProcessor,
                                   public juce::ChangeBroadcaster,
                                   private juce::AsyncUpdater
{
public:
    //==============================================================================
    explicit CrushJointsAudioProcessor(juce::File userPresetFile = CrushJoints::Presets::getDefaultUserPresetFile());
    ~CrushJointsAudioProcessor() override;

    //==============================================================================
    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;

    using AudioProcessor::processBlock;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    struct MeterLevels
    {
        float peak = 0.0f;   // linear, 1.0 = 0 dBFS
        bool clipped = false;
    };

    /** Peak levels of the last processed block, with a short decay. */
    MeterLevels getInputLevels() const noexcept;
    MeterLevels getOutputLevels() const noexcept;

    /** Clears the latched input/output clip indicators. */
    void clearClipIndicators() noexcept;

    /** Current Gain Match correction in dB (0 when inactive). */
    float getGainMatchDb() const noexcept;

    /** Recent raw-input samples for the Gain activity display, oldest first. */
    static constexpr int kInputScopeSize = 64;
    void copyInputScope(std::array<float, kInputScopeSize>& destination) const noexcept;

    /** Current compressor gain reduction in dB (always <= 0). */
    float getCompressorGainReductionDb() const noexcept;

    /** Editor skin preference. Not a parameter and not host-automatable. */
    CrushJoints::UiStyle getUiStyle() const noexcept;
    void setUiStyle(CrushJoints::UiStyle style) noexcept;

    //==============================================================================
    /** Order of the four reorderable stages; Master is always last. */
    ChainOrder getChainOrder() const noexcept;
    void setChainOrder(const ChainOrder& order);

    //==============================================================================
    // Knob drag mode and MIDI learn
    int getKnobDragMode() const noexcept;
    void setKnobDragMode(int mode) noexcept;

    void startMidiLearn(const juce::String& parameterID);
    void cancelMidiLearn();
    int getMidiLearnTarget() const noexcept;
    juce::String getMidiLearnTargetParameterID() const noexcept;
    int takeLastLearnedCC() noexcept;
    int getMidiCCForParameter(const juce::String& parameterID) const noexcept;
    void clearMidiMapping(const juce::String& parameterID);
    void clearAllMidiMappings();

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    //==============================================================================
    const juce::String getName() const override;

    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    //==============================================================================
    // Host program API. This intentionally exposes the factory bank only:
    // user presets are managed by the editor and live in the plugin state.
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int index, const juce::String& newName) override;

    //==============================================================================
    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    //==============================================================================
    // Presets
    /** Saves the current parameter values as a user preset. Returns the new
        program index, or -1 if the name is invalid or the file cannot be
        written. Overwrites a user preset with the same name. */
    int saveUserPreset(const juce::String& name);

    /** Deletes a user preset. Factory presets cannot be deleted. */
    bool deleteUserPreset(int programIndex);

    bool isUserPreset(int programIndex) const;
    int getNumFactoryPresets() const;
    CrushJoints::PresetCategory getPresetCategory(int programIndex) const;

    /** Re-reads the user preset library from disk (presets saved by other
        instances), keeping the current user preset selected by name. */
    void reloadUserPresets();

    /** Favourite presets, shared by all instances through the user library. */
    bool isFavouritePreset(int programIndex) const;
    bool setFavouritePreset(int programIndex, bool shouldBeFavourite);
    std::vector<int> getFavouritePresets() const;

    /** Writes the user presets to a separate library file. */
    bool exportUserPresets(const juce::File& destination) const;

    /** Adds the presets of a library file to the user presets, keeping the
        current user preset selected by name. */
    CrushJoints::Presets::ImportResult importUserPresets(const juce::File& source);

    /** Number of entries in the editor's combined factory + user list. */
    int getNumUiPrograms() const;

    /** Current entry in the editor's combined factory + user list. */
    int getCurrentUiProgram() const;

    /** Selects an entry from the editor's combined factory + user list. */
    void selectProgram(int index);

    //==============================================================================
    // A/B comparison
    int getActiveABSlot() const;
    void setActiveABSlot(int slot);
    void copyActiveABToInactive();

    //==============================================================================
    // Randomize / parameter locks
    enum LockableParameter
    {
        lockableTube = 0,
        lockableMech,
        lockableCutoff,
        lockableRes,
        lockableAmount,
        lockableVolume,
        lockableMix,
        numLockableParameters
    };

    /** Randomises the continuous parameters that are not locked. Module
        on/off and Phat switches are intentionally left unchanged. Safe ranges
        and joint limits are used unless YOLO mode is enabled. */
    void randomizeUnlockedParameters();

    bool isParameterLocked(int index) const;
    void setParameterLocked(int index, bool locked);

    bool isYoloRandomizeEnabled() const noexcept;
    void setYoloRandomizeEnabled(bool enabled) noexcept;

    //==============================================================================
    // Parameters
    juce::AudioParameterFloat* tubeParam;
    juce::AudioParameterFloat* mechParam;
    juce::AudioParameterChoice* tubeOnParam;
    
    juce::AudioParameterFloat* cutoffParam;
    juce::AudioParameterFloat* resParam;
    juce::AudioParameterChoice* lpfOnParam;
    
    juce::AudioParameterFloat* amountParam;
    juce::AudioParameterChoice* phatParam;
    juce::AudioParameterChoice* compOnParam;
    
    juce::AudioParameterFloat* volumeParam;
    juce::AudioParameterFloat* mixParam;
    juce::AudioParameterChoice* masterOnParam;
    juce::AudioParameterFloat* inputTrimParam;
    juce::AudioParameterChoice* gainMatchParam;

    //==============================================================================
    juce::AudioProcessorValueTreeState& getAPVTS() noexcept { return apvts; }

private:
    //==============================================================================
    static constexpr int kNumParameters = 14;

    struct ParameterSnapshot
    {
        std::array<float, kNumParameters> values {};
        ChainOrder chainOrder = kDefaultChainOrder;
    };

    ParameterSnapshot captureParameterSnapshot() const;
    void applyParameterSnapshot(const ParameterSnapshot& snapshot);
    void storeCurrentParametersInSlot(int slot);
    void initialiseABState();

    juce::String getCurrentUserPresetName() const;
    void reselectUserPreset(const juce::String& name);

    void applyPreset(const CrushJoints::Preset& preset);
    CrushJoints::Preset captureAsPreset(const juce::String& name) const;

    void handleAsyncUpdate() override;
    void updateMeterLevels(float inputBlockPeak, float outputBlockPeak, int numSamples);
    void handleMidiCC(int controller, float value);
    void mapMidiCC(int parameterIndex, int controller);
    int findParameterIndex(const juce::String& parameterID) const noexcept;
    void resetMidiMappings() noexcept;

    juce::AudioProcessorValueTreeState apvts;

    std::array<juce::RangedAudioParameter*, kNumParameters> parameterRefs {};

    // A/B parameter snapshots (normalised 0..1 values) and active slot.
    ParameterSnapshot abSlots[2] {};
    int activeABSlot = 0;
    // Combined editor index (factory first, then user).
    std::atomic<int> currentProgram { 0 };

    // Last factory program exposed to the host. When a UI-only user preset is
    // active, this stays on the last factory program so the hosted Program
    // parameter and the plugin state agree.
    std::atomic<int> hostProgram { 0 };
    mutable juce::CriticalSection abLock;

    std::array<std::atomic<bool>, numLockableParameters> parameterLocks {};

    // Meter state, written by the audio thread and read by the editor.
    std::atomic<float> inputPeak { 0.0f };
    std::atomic<float> outputPeak { 0.0f };
    std::atomic<bool> inputClipped { false };
    std::atomic<bool> outputClipped { false };
    double meterSampleRate = 44100.0;

    // MIDI learn. The audio thread only touches atomics and the async updater.
    std::array<std::atomic<int>, kNumParameters> midiCCForParameter {};
    std::array<std::atomic<int>, 128> midiParameterForCC {};
    std::array<std::atomic<float>, kNumParameters> midiValue {};
    std::array<std::atomic<bool>, kNumParameters> midiPending {};
    std::atomic<int> midiLearnTarget { -1 };
    std::atomic<bool> midiMappingChanged { false };
    std::atomic<int> lastLearnedCC { -1 };
    std::atomic<int> knobDragMode { 0 };
    std::atomic<bool> yoloRandomize { false };
    std::atomic<int> uiStyle { static_cast<int>(CrushJoints::UiStyle::risograph) };

    std::array<std::atomic<float>, kInputScopeSize> inputScope {};
    std::atomic<int> inputScopeWrite { 0 };
    std::atomic<float> compressorGainReductionDb { 0.0f };

    float gainMatchCurrent = 1.0f;
    std::atomic<float> gainMatchDb { 0.0f };
    std::atomic<std::uint32_t> chainOrderBits { encodeChainOrder(kDefaultChainOrder) };

    // DSP processors
    CrushJoints::Distortion distortion;
    CrushJoints::LadderFilter filter;
    CrushJoints::Compressor compressor;
    CrushJoints::Master master;

    // Pre-allocated buffer holding the pre-effects signal for dry/wet mixing.
    juce::AudioBuffer<float> dryBuffer;

    // Preset manager
    CrushJoints::Presets presets;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CrushJointsAudioProcessor)
};