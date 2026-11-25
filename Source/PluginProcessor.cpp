#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "CutoffCurve.h"
#include <cmath>

using CrushJoints::decodeChainOrder;
using CrushJoints::encodeChainOrder;
using CrushJoints::kNumStages;

namespace
{
    // Hosts may send arbitrary normalised values to a two-state switch. Using a
    // two-choice parameter keeps the stored value discrete (0 or 1) and avoids
    // the raw-normalised-value behaviour of AudioParameterBool.
    bool isOn(const juce::AudioParameterChoice* parameter)
    {
        return parameter->getIndex() != 0;
    }

    constexpr int kLegacyParameterHint = 1;
    constexpr int kV2ParameterHint = 2;

    // Safe Randomize ranges. These deliberately stop short of the full
    // parameter ranges: the corners are available through YOLO mode, but the
    // default randomizer should stay musical and monitor-safe.
    constexpr float kRandomizeMaxDistortion = 0.75f;
    constexpr float kRandomizeMaxCombinedDrive = 1.0f;
    constexpr float kRandomizeHighDrive = 0.80f;
    constexpr float kRandomizeCutoffMin = 0.20f;
    constexpr float kRandomizeCutoffMax = 0.95f;
    constexpr float kRandomizeLowCutoff = 0.40f;
    constexpr float kRandomizeMaxResonance = 0.60f;
    constexpr float kRandomizeMaxResonanceAtLowCutoff = 0.35f;
    constexpr float kRandomizeMinAmount = 0.05f;
    constexpr float kRandomizeMaxAmount = 0.75f;
    constexpr float kRandomizeMaxAmountAtHighDrive = 0.60f;
    constexpr float kRandomizeMinMix = 0.50f;
    constexpr float kRandomizeMinVolumeDb = -6.0f;
    constexpr float kRandomizeMaxVolumeDb = 0.0f;

    constexpr const char* kCurrentParameterIds[] = {
        "tube", "mech", "tube_on", "cutoff", "res", "lpf_on",
        "amount", "phat", "comp_on", "volume", "mix", "master_on",
        "input_trim", "gain_match"
    };

    constexpr const char* kPreBoomParameterIds[] = {
        "tube", "mech", "tube_on", "cutoff", "res", "lpf_on",
        "amount", "phat", "comp_on", "volume", "mix", "master_on"
    };

    constexpr const char* kPostBoomParameterIds[] = {
        "tube", "mech", "tube_on", "cutoff", "res", "lpf_on",
        "amount", "phat", "boom", "comp_on", "volume", "mix", "master_on"
    };

    constexpr const char* kOldFullParameterIds[] = {
        "tube", "mech", "tube_on", "cutoff", "res", "lpf_on",
        "amount", "phat", "boom", "comp_on", "volume", "mix", "master_on",
        "input_trim", "gain_match"
    };

    const char* const* legacyIdsForCount(int count) noexcept
    {
        if (count == 12)
            return kPreBoomParameterIds;
        if (count == 13)
            return kPostBoomParameterIds;
        if (count == 15)
            return kOldFullParameterIds;

        return nullptr;
    }

    juce::AudioParameterChoice* makeOnOff(const juce::String& id,
                                          const juce::String& name,
                                          bool defaultValue,
                                          int versionHint)
    {
        return new juce::AudioParameterChoice(
            juce::ParameterID { id, versionHint }, name,
            juce::StringArray { "Off", "On" },
            defaultValue ? 1 : 0);
    }
}

//==============================================================================
CrushJointsAudioProcessor::CrushJointsAudioProcessor(juce::File userPresetFile)
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "parameters", 
           {
                // Distortion parameters
                std::make_unique<juce::AudioParameterFloat>(
                    juce::ParameterID { "tube", kLegacyParameterHint }, "Tube", 0.0f, 1.0f, 0.0f),
                std::make_unique<juce::AudioParameterFloat>(
                    juce::ParameterID { "mech", kLegacyParameterHint }, "Mech", 0.0f, 1.0f, 0.0f),
                std::unique_ptr<juce::AudioParameterChoice>(
                    makeOnOff("tube_on", "Distortion On", true, kLegacyParameterHint)),
                
                // Filter parameters
                // The knob follows the original's cutoff curve (80 Hz .. 16 kHz).
                std::make_unique<juce::AudioParameterFloat>(
                    juce::ParameterID { "cutoff", kLegacyParameterHint }, "Cutoff",
                    juce::NormalisableRange<float>(
                        CrushJoints::CutoffCurve::kMinHz, CrushJoints::CutoffCurve::kMaxHz,
                        [](float, float, float proportion) { return CrushJoints::CutoffCurve::toHz(proportion); },
                        [](float, float, float hz) { return CrushJoints::CutoffCurve::toNormalised(hz); }),
                    CrushJoints::CutoffCurve::kMaxHz,
                    juce::AudioParameterFloatAttributes()
                        .withStringFromValueFunction([](float hz, int)
                        {
                            return hz >= 1000.0f ? juce::String(hz / 1000.0f, 1) + " kHz"
                                                 : juce::String(juce::roundToInt(hz)) + " Hz";
                        })
                        .withValueFromStringFunction([](const juce::String& text)
                        {
                            const auto lower = text.trim().toLowerCase();
                            const auto number = lower.getFloatValue();
                            return lower.contains("k") ? number * 1000.0f : number;
                        })),
                std::make_unique<juce::AudioParameterFloat>(
                    juce::ParameterID { "res", kLegacyParameterHint }, "Resonance", 0.0f, 1.0f, 0.0f),
                std::unique_ptr<juce::AudioParameterChoice>(
                    makeOnOff("lpf_on", "Filter On", false, kLegacyParameterHint)),
                
                // Compressor parameters
                std::make_unique<juce::AudioParameterFloat>(
                    juce::ParameterID { "amount", kLegacyParameterHint }, "Amount", 0.0f, 1.0f, 0.0f),
                std::unique_ptr<juce::AudioParameterChoice>(
                    makeOnOff("phat", "Phat Mode", false, kLegacyParameterHint)),
                std::unique_ptr<juce::AudioParameterChoice>(
                    makeOnOff("comp_on", "Compressor On", true, kLegacyParameterHint)),
                
                // Master parameters
                std::make_unique<juce::AudioParameterFloat>(
                    juce::ParameterID { "volume", kLegacyParameterHint }, "Volume", -60.0f, 12.0f, 0.0f),
                std::make_unique<juce::AudioParameterFloat>(
                    juce::ParameterID { "mix", kLegacyParameterHint }, "Mix", 0.0f, 1.0f, 1.0f),
                std::unique_ptr<juce::AudioParameterChoice>(
                    makeOnOff("master_on", "Master On", true, kLegacyParameterHint)),

                // Gain staging
                std::make_unique<juce::AudioParameterFloat>(
                    juce::ParameterID { "input_trim", kV2ParameterHint }, "Input", -24.0f, 24.0f, 0.0f),
                std::unique_ptr<juce::AudioParameterChoice>(
                    makeOnOff("gain_match", "Gain Match", false, kV2ParameterHint))
           }),
      presets(userPresetFile)
{
    // Get parameter references
    tubeParam = (juce::AudioParameterFloat*)apvts.getParameter("tube");
    mechParam = (juce::AudioParameterFloat*)apvts.getParameter("mech");
    tubeOnParam = (juce::AudioParameterChoice*)apvts.getParameter("tube_on");
    
    cutoffParam = (juce::AudioParameterFloat*)apvts.getParameter("cutoff");
    resParam = (juce::AudioParameterFloat*)apvts.getParameter("res");
    lpfOnParam = (juce::AudioParameterChoice*)apvts.getParameter("lpf_on");
    
    amountParam = (juce::AudioParameterFloat*)apvts.getParameter("amount");
    phatParam = (juce::AudioParameterChoice*)apvts.getParameter("phat");
    compOnParam = (juce::AudioParameterChoice*)apvts.getParameter("comp_on");
    
    volumeParam = (juce::AudioParameterFloat*)apvts.getParameter("volume");
    mixParam = (juce::AudioParameterFloat*)apvts.getParameter("mix");
    masterOnParam = (juce::AudioParameterChoice*)apvts.getParameter("master_on");
    inputTrimParam = (juce::AudioParameterFloat*)apvts.getParameter("input_trim");
    gainMatchParam = (juce::AudioParameterChoice*)apvts.getParameter("gain_match");
    
    parameterRefs = {
        tubeParam, mechParam, tubeOnParam,
        cutoffParam, resParam, lpfOnParam,
        amountParam, phatParam, compOnParam,
        volumeParam, mixParam, masterOnParam, inputTrimParam, gainMatchParam
    };

    // Initialize presets, A/B snapshots and parameter locks.
    presets.initPresets();
    initialiseABState();

    for (auto& lock : parameterLocks)
        lock.store(false);

    resetMidiMappings();

    for (auto& value : midiValue)
        value.store(0.0f);

    for (auto& pending : midiPending)
        pending.store(false);
}

CrushJointsAudioProcessor::~CrushJointsAudioProcessor()
{
}

//==============================================================================
const juce::String CrushJointsAudioProcessor::getName() const
{
    return JucePlugin_Name;
}

bool CrushJointsAudioProcessor::acceptsMidi() const
{
    return true;
}

bool CrushJointsAudioProcessor::producesMidi() const
{
    return false;
}

bool CrushJointsAudioProcessor::isMidiEffect() const
{
    return false;
}

double CrushJointsAudioProcessor::getTailLengthSeconds() const
{
    return 0.0;
}

bool CrushJointsAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto input = layouts.getMainInputChannelSet();
    const auto output = layouts.getMainOutputChannelSet();

    // Stereo is the primary path. Mono input is supported for mono tracks;
    // mono-in/stereo-out produces centred stereo.
    if (input == juce::AudioChannelSet::stereo()
        && output == juce::AudioChannelSet::stereo())
        return true;

    if (input == juce::AudioChannelSet::mono()
        && output == juce::AudioChannelSet::mono())
        return true;

    if (input == juce::AudioChannelSet::mono()
        && output == juce::AudioChannelSet::stereo())
        return true;

    return false;
}

//==============================================================================
void CrushJointsAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    const int numChannels = juce::jmax(1, getTotalNumOutputChannels());

    // Setup all DSP modules
    distortion.prepareToPlay(sampleRate);
    filter.prepareToPlay(sampleRate, samplesPerBlock, numChannels);
    compressor.prepareToPlay(sampleRate, samplesPerBlock, numChannels);
    master.prepareToPlay(sampleRate, samplesPerBlock, numChannels);

    dryBuffer.setSize(numChannels, samplesPerBlock, false, false, true);
    dryBuffer.clear();

    meterSampleRate = sampleRate;
    inputPeak.store(0.0f);
    outputPeak.store(0.0f);
    inputClipped.store(false);
    outputClipped.store(false);
    gainMatchCurrent = 1.0f;
    gainMatchDb.store(0.0f);

    // No oversampling in the current signal path, so the plugin reports no
    // added latency.
    setLatencySamples(0);
}

void CrushJointsAudioProcessor::releaseResources()
{
    distortion.reset();
    filter.reset();
    compressor.reset();
    master.reset();
    dryBuffer.clear();
}

//==============================================================================
void CrushJointsAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;

    const int numInputChannels = getTotalNumInputChannels();
    const int numOutputChannels = getTotalNumOutputChannels();
    const int numSamples = buffer.getNumSamples();

    // A mono track feeding a stereo output needs the mono signal in both
    // channels before the dry capture and the DSP chain.
    if (numInputChannels == 1
        && numOutputChannels == 2
        && buffer.getNumChannels() >= 2)
    {
        buffer.copyFrom(1, 0, buffer, 0, 0, numSamples);
    }

    // Feed the Gain activity display with the raw input, even while the
    // plugin is bypassed. The editor reads the ring buffer at 30 Hz.
    {
        const int scopeStep = juce::jmax(1, numSamples / 32);
        int write = inputScopeWrite.load(std::memory_order_relaxed);
        const int channels = juce::jmax(1, buffer.getNumChannels());

        for (int i = 0; i < numSamples; i += scopeStep)
        {
            float mono = 0.0f;

            for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
                mono += buffer.getSample(ch, i);

            inputScope[static_cast<size_t>(write)].store(
                mono / static_cast<float>(channels), std::memory_order_relaxed);
            write = (write + 1) % kInputScopeSize;
        }

        inputScopeWrite.store(write, std::memory_order_relaxed);
    }

    const bool masterIsOn = isOn(masterOnParam);

    // MIDI learn and mapped controllers still work while the plugin is
    // bypassed, so a CC mapped to Master On can turn it back on.
    for (const auto metadata : midiMessages)
    {
        const auto message = metadata.getMessage();

        if (message.isController())
            handleMidiCC(message.getControllerNumber(),
                         static_cast<float>(message.getControllerValue()) / 127.0f);
    }

    // Master off now bypasses at the very start: no trim, no effects, no
    // volume, no clipping.
    if (! masterIsOn)
    {
        float peak = 0.0f;

        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            peak = juce::jmax(peak, buffer.getMagnitude(ch, 0, numSamples));

        compressorGainReductionDb.store(0.0f);
        updateMeterLevels(peak, peak, numSamples);
        return;
    }

    // Measure the raw input before Input gain so Gain Match can hold the
    // output at the original input level while Input drives the effects.
    float inputBlockPeak = 0.0f;
    double inputSumSquares = 0.0;

    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        inputBlockPeak = juce::jmax(inputBlockPeak, buffer.getMagnitude(ch, 0, numSamples));

        const auto* samples = buffer.getReadPointer(ch);
        for (int i = 0; i < numSamples; ++i)
            inputSumSquares += static_cast<double>(samples[i]) * samples[i];
    }

    const float inputRms = buffer.getNumChannels() > 0 && numSamples > 0
                               ? static_cast<float>(std::sqrt(
                                     inputSumSquares / (buffer.getNumChannels() * numSamples)))
                               : 0.0f;

    // Input gain is global: both the wet chain and the dry side of Mix see it.
    buffer.applyGain(juce::Decibels::decibelsToGain(inputTrimParam->get()));

    // Push the current parameter values into the DSP modules.
    distortion.setTubeAmount(tubeParam->get());
    distortion.setMechAmount(mechParam->get());
    distortion.setTubeOn(isOn(tubeOnParam));

    filter.setCutoff(cutoffParam->get());
    filter.setResonance(resParam->get());
    filter.setFilterOn(isOn(lpfOnParam));

    compressor.setAmount(amountParam->get());
    compressor.setPhatMode(isOn(phatParam));
    compressor.setCompressorOn(isOn(compOnParam));

    const bool gainMatch = isOn(gainMatchParam);
    const float mix = mixParam->get();

    // Gain Match owns the output level; Master Volume is ignored while it is on.
    master.setVolume(gainMatch ? 0.0f : volumeParam->get());
    master.setMix(mix);
    master.setMasterOn(true);

    // Master needs the dry signal while the mix target is below fully wet
    // and while a ramp towards fully wet is still running; dropping it early
    // would skip the 10 ms mix ramp and click.
    const bool needsDrySignal = master.needsDryBuffer();

    if (needsDrySignal)
    {
        jassert(buffer.getNumSamples() <= dryBuffer.getNumSamples());
        jassert(buffer.getNumChannels() <= dryBuffer.getNumChannels());
        dryBuffer.makeCopyOf(buffer, true);
    }

    // Reorderable stages, then the fixed Master stage.
    for (const auto stage : getChainOrder())
    {
        switch (stage)
        {
            case Stage::mech:
                distortion.processMech(buffer);
                break;

            case Stage::filter:
                filter.processBlock(buffer);
                break;

            case Stage::tube:
                distortion.processTube(buffer);
                break;

            case Stage::compressor:
                compressor.processBlock(buffer);
                break;
        }
    }

    // Gain Match compares the trimmed input with the mixed (dry/wet) signal,
    // then applies the correction to both branches before Master.
    {
        double mixedSumSquares = 0.0;

        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        {
            const auto* wet = buffer.getReadPointer(ch);
            const auto* dry = needsDrySignal ? dryBuffer.getReadPointer(ch) : nullptr;

            for (int i = 0; i < numSamples; ++i)
            {
                float mixed = wet[i] * mix;

                if (dry != nullptr)
                    mixed += dry[i] * (1.0f - mix);

                mixedSumSquares += static_cast<double>(mixed) * mixed;
            }
        }

        const float mixedRms = buffer.getNumChannels() > 0 && numSamples > 0
                                   ? static_cast<float>(std::sqrt(
                                         mixedSumSquares / (buffer.getNumChannels() * numSamples)))
                                   : 0.0f;

        const float blockSeconds = numSamples > 0 && meterSampleRate > 0.0
                                       ? static_cast<float>(numSamples / meterSampleRate)
                                       : 0.0f;

        if (! gainMatch)
        {
            // Release smoothly to unity when the switch is turned off.
            const float release = 1.0f - std::exp(-blockSeconds / 0.30f);
            gainMatchCurrent += (1.0f - gainMatchCurrent) * release;

            if (std::abs(gainMatchCurrent - 1.0f) < 1.0e-5f)
                gainMatchCurrent = 1.0f;
        }
        else if (inputRms > 1.0e-5f && mixedRms > 1.0e-6f)
        {
            const float target = juce::jlimit(0.001f, 1000.0f, inputRms / mixedRms);

            // Reduce quickly to catch transients, release slowly to avoid
            // pumping. Hold the last gain while the input is silent.
            const float time = target < gainMatchCurrent ? 0.020f : 0.30f;
            const float smoothing = 1.0f - std::exp(-blockSeconds / time);
            gainMatchCurrent += (target - gainMatchCurrent) * smoothing;
        }

        buffer.applyGain(gainMatchCurrent);

        if (needsDrySignal)
            dryBuffer.applyGain(gainMatchCurrent);

        gainMatchDb.store(juce::Decibels::gainToDecibels(gainMatchCurrent, -60.0f));
    }

    master.processBlock(buffer, needsDrySignal ? &dryBuffer : nullptr);

    compressorGainReductionDb.store(compressor.getGainReductionDb());

    float outputBlockPeak = 0.0f;
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        outputBlockPeak = juce::jmax(outputBlockPeak, buffer.getMagnitude(ch, 0, numSamples));

    updateMeterLevels(inputBlockPeak, outputBlockPeak, numSamples);
}

void CrushJointsAudioProcessor::updateMeterLevels(float inputBlockPeak,
                                                   float outputBlockPeak,
                                                   int numSamples)
{
    const float decay = numSamples > 0 && meterSampleRate > 0.0
                            ? std::exp(-static_cast<float>(numSamples)
                                       / (0.25f * static_cast<float>(meterSampleRate)))
                            : 1.0f;

    inputPeak.store(juce::jmax(inputBlockPeak, inputPeak.load() * decay));
    outputPeak.store(juce::jmax(outputBlockPeak, outputPeak.load() * decay));

    if (inputBlockPeak >= 1.0f)
        inputClipped.store(true);

    if (outputBlockPeak >= 0.9999f)
        outputClipped.store(true);
}

CrushJointsAudioProcessor::MeterLevels CrushJointsAudioProcessor::getInputLevels() const noexcept
{
    return { inputPeak.load(), inputClipped.load() };
}

CrushJointsAudioProcessor::MeterLevels CrushJointsAudioProcessor::getOutputLevels() const noexcept
{
    return { outputPeak.load(), outputClipped.load() };
}

void CrushJointsAudioProcessor::clearClipIndicators() noexcept
{
    inputClipped.store(false);
    outputClipped.store(false);
}

float CrushJointsAudioProcessor::getGainMatchDb() const noexcept
{
    return gainMatchDb.load();
}

void CrushJointsAudioProcessor::copyInputScope(
    std::array<float, kInputScopeSize>& destination) const noexcept
{
    const int write = inputScopeWrite.load(std::memory_order_relaxed);

    for (int i = 0; i < kInputScopeSize; ++i)
        destination[static_cast<size_t>(i)] =
            inputScope[static_cast<size_t>((write + i) % kInputScopeSize)]
                .load(std::memory_order_relaxed);
}

float CrushJointsAudioProcessor::getCompressorGainReductionDb() const noexcept
{
    return compressorGainReductionDb.load();
}

CrushJoints::UiStyle CrushJointsAudioProcessor::getUiStyle() const noexcept
{
    return uiStyle.load() == static_cast<int>(CrushJoints::UiStyle::duotone)
               ? CrushJoints::UiStyle::duotone
               : CrushJoints::UiStyle::risograph;
}

void CrushJointsAudioProcessor::setUiStyle(CrushJoints::UiStyle style) noexcept
{
    const int value = static_cast<int>(style);

    if (uiStyle.exchange(value) != value)
        sendChangeMessage();
}

ChainOrder CrushJointsAudioProcessor::getChainOrder() const noexcept
{
    const auto order = decodeChainOrder(chainOrderBits.load());
    return isValidChainOrder(order) ? order : kDefaultChainOrder;
}

void CrushJointsAudioProcessor::setChainOrder(const ChainOrder& order)
{
    if (! isValidChainOrder(order))
        return;

    chainOrderBits.store(encodeChainOrder(order));
    sendChangeMessage();
}

//==============================================================================
int CrushJointsAudioProcessor::getKnobDragMode() const noexcept
{
    return knobDragMode.load();
}

void CrushJointsAudioProcessor::setKnobDragMode(int mode) noexcept
{
    knobDragMode.store(juce::jlimit(0, 1, mode));
    sendChangeMessage();
}

void CrushJointsAudioProcessor::startMidiLearn(const juce::String& parameterID)
{
    const int index = findParameterIndex(parameterID);

    if (index < 0)
        return;

    midiLearnTarget.store(index);
    sendChangeMessage();
}

void CrushJointsAudioProcessor::cancelMidiLearn()
{
    midiLearnTarget.store(-1);
    sendChangeMessage();
}

int CrushJointsAudioProcessor::getMidiLearnTarget() const noexcept
{
    return midiLearnTarget.load();
}

juce::String CrushJointsAudioProcessor::getMidiLearnTargetParameterID() const noexcept
{
    const int target = midiLearnTarget.load();

    if (target < 0 || target >= kNumParameters)
        return {};

    return parameterRefs[static_cast<size_t>(target)]->getParameterID();
}

int CrushJointsAudioProcessor::takeLastLearnedCC() noexcept
{
    return lastLearnedCC.exchange(-1);
}

int CrushJointsAudioProcessor::getMidiCCForParameter(const juce::String& parameterID) const noexcept
{
    const int index = findParameterIndex(parameterID);
    return index >= 0 ? midiCCForParameter[static_cast<size_t>(index)].load() : -1;
}

void CrushJointsAudioProcessor::clearMidiMapping(const juce::String& parameterID)
{
    const int index = findParameterIndex(parameterID);

    if (index < 0)
        return;

    const int controller = midiCCForParameter[static_cast<size_t>(index)].load();

    if (controller >= 0)
        midiParameterForCC[static_cast<size_t>(controller)].store(-1);

    midiCCForParameter[static_cast<size_t>(index)].store(-1);
    sendChangeMessage();
}

void CrushJointsAudioProcessor::clearAllMidiMappings()
{
    resetMidiMappings();
    sendChangeMessage();
}

void CrushJointsAudioProcessor::resetMidiMappings() noexcept
{
    for (auto& cc : midiCCForParameter)
        cc.store(-1);

    for (auto& parameter : midiParameterForCC)
        parameter.store(-1);

    for (auto& pending : midiPending)
        pending.store(false);
}

int CrushJointsAudioProcessor::findParameterIndex(const juce::String& parameterID) const noexcept
{
    for (int i = 0; i < kNumParameters; ++i)
        if (parameterRefs[static_cast<size_t>(i)]->getParameterID() == parameterID)
            return i;

    return -1;
}

void CrushJointsAudioProcessor::mapMidiCC(int parameterIndex, int controller)
{
    if (parameterIndex < 0 || parameterIndex >= kNumParameters
        || controller < 0 || controller >= 128)
        return;

    const int oldController = midiCCForParameter[static_cast<size_t>(parameterIndex)].load();

    if (oldController >= 0)
        midiParameterForCC[static_cast<size_t>(oldController)].store(-1);

    const int oldParameter = midiParameterForCC[static_cast<size_t>(controller)].load();

    if (oldParameter >= 0)
        midiCCForParameter[static_cast<size_t>(oldParameter)].store(-1);

    midiCCForParameter[static_cast<size_t>(parameterIndex)].store(controller);
    midiParameterForCC[static_cast<size_t>(controller)].store(parameterIndex);
}

void CrushJointsAudioProcessor::handleMidiCC(int controller, float value)
{
    if (controller < 0 || controller >= 128)
        return;

    const int learnTarget = midiLearnTarget.load();

    if (learnTarget >= 0)
    {
        mapMidiCC(learnTarget, controller);
        midiLearnTarget.store(-1);
        lastLearnedCC.store(controller);
        midiMappingChanged.store(true);
    }

    const int parameterIndex = midiParameterForCC[static_cast<size_t>(controller)].load();

    if (parameterIndex >= 0)
    {
        midiValue[static_cast<size_t>(parameterIndex)].store(juce::jlimit(0.0f, 1.0f, value));
        midiPending[static_cast<size_t>(parameterIndex)].store(true);
        triggerAsyncUpdate();
    }
}

void CrushJointsAudioProcessor::handleAsyncUpdate()
{
    for (int i = 0; i < kNumParameters; ++i)
    {
        if (midiPending[static_cast<size_t>(i)].exchange(false))
            parameterRefs[static_cast<size_t>(i)]->setValueNotifyingHost(
                midiValue[static_cast<size_t>(i)].load());
    }

    if (midiMappingChanged.exchange(false))
        sendChangeMessage();
}

//==============================================================================
bool CrushJointsAudioProcessor::hasEditor() const
{
    return true;
}

juce::AudioProcessorEditor* CrushJointsAudioProcessor::createEditor()
{
    // Pick up presets saved by other instances since this one was created.
    reloadUserPresets();
    return new CrushJointsAudioProcessorEditor(*this);
}

//==============================================================================
int CrushJointsAudioProcessor::getNumPrograms()
{
    return presets.getNumFactoryPresets();
}

int CrushJointsAudioProcessor::getNumFactoryPresets() const
{
    return presets.getNumFactoryPresets();
}

int CrushJointsAudioProcessor::getNumUiPrograms() const
{
    return presets.getNumPresets();
}

bool CrushJointsAudioProcessor::isUserPreset(int programIndex) const
{
    return presets.isUserPreset(programIndex);
}

CrushJoints::PresetCategory CrushJointsAudioProcessor::getPresetCategory(int programIndex) const
{
    return presets.getPresetCategory(programIndex);
}

int CrushJointsAudioProcessor::getCurrentProgram()
{
    const int factoryCount = presets.getNumFactoryPresets();

    if (factoryCount <= 0)
        return 0;

    return juce::jlimit(0, factoryCount - 1, hostProgram.load());
}

int CrushJointsAudioProcessor::getCurrentUiProgram() const
{
    return juce::jlimit(0, juce::jmax(0, getNumUiPrograms() - 1),
                        currentProgram.load());
}

void CrushJointsAudioProcessor::setCurrentProgram(int index)
{
    // Hosts only see the factory bank. User presets are editor-only.
    if (index < 0 || index >= presets.getNumFactoryPresets())
        return;

    selectProgram(index);
}

void CrushJointsAudioProcessor::selectProgram(int index)
{
    if (index < 0 || index >= getNumUiPrograms())
        return;

    applyPreset(presets.getPreset(index));
    currentProgram.store(index);

    if (index < presets.getNumFactoryPresets())
        hostProgram.store(index);

    storeCurrentParametersInSlot(getActiveABSlot());

    updateHostDisplay();
    sendChangeMessage();
}

const juce::String CrushJointsAudioProcessor::getProgramName(int index)
{
    if (index >= 0 && index < getNumUiPrograms())
        return presets.getPreset(index).name;

    return "Default";
}

juce::String CrushJointsAudioProcessor::getCurrentUserPresetName() const
{
    const int current = currentProgram.load();
    return presets.isUserPreset(current) ? presets.getPreset(current).name : juce::String();
}

void CrushJointsAudioProcessor::reselectUserPreset(const juce::String& name)
{
    // User preset indices can shift when the library is re-read from disk
    // (another instance may have added or removed presets). Follow the
    // current preset by name; factory indices never move.
    if (name.isEmpty())
        return;

    const int index = presets.findUserPreset(name);

    if (index >= 0)
        currentProgram.store(index);
    else
        currentProgram.store(juce::jlimit(0, juce::jmax(0, getNumUiPrograms() - 1),
                                          currentProgram.load()));
}

void CrushJointsAudioProcessor::reloadUserPresets()
{
    const auto currentName = getCurrentUserPresetName();
    presets.reloadUserPresets();
    reselectUserPreset(currentName);
    sendChangeMessage();
}

bool CrushJointsAudioProcessor::isFavouritePreset(int programIndex) const
{
    return presets.isFavourite(programIndex);
}

bool CrushJointsAudioProcessor::setFavouritePreset(int programIndex, bool shouldBeFavourite)
{
    const auto currentName = getCurrentUserPresetName();

    // Writing re-reads the library, which can move user preset indices.
    const bool changed = presets.setFavourite(programIndex, shouldBeFavourite);
    reselectUserPreset(currentName);
    sendChangeMessage();
    return changed;
}

std::vector<int> CrushJointsAudioProcessor::getFavouritePresets() const
{
    return presets.getFavouriteIndices();
}

bool CrushJointsAudioProcessor::exportUserPresets(const juce::File& destination) const
{
    return presets.exportUserPresets(destination);
}

CrushJoints::Presets::ImportResult CrushJointsAudioProcessor::importUserPresets(const juce::File& source)
{
    const auto currentName = getCurrentUserPresetName();
    const auto result = presets.importUserPresets(source);
    reselectUserPreset(currentName);
    sendChangeMessage();
    return result;
}

void CrushJointsAudioProcessor::changeProgramName(int index, const juce::String& newName)
{
    auto currentName = getCurrentUserPresetName();

    if (index == currentProgram.load())
        currentName = newName.trim().substring(0, 64);

    if (! presets.renameUserPreset(index, newName))
        return;

    reselectUserPreset(currentName);

    updateHostDisplay();
    sendChangeMessage();
}

//==============================================================================
int CrushJointsAudioProcessor::saveUserPreset(const juce::String& name)
{
    const auto preset = captureAsPreset(name);

    if (preset.name.isEmpty())
        return -1;

    const int index = presets.saveUserPreset(preset);

    if (index < 0)
        return -1;

    currentProgram.store(index);
    storeCurrentParametersInSlot(getActiveABSlot());

    updateHostDisplay();
    sendChangeMessage();
    return index;
}

bool CrushJointsAudioProcessor::deleteUserPreset(int programIndex)
{
    if (! presets.isUserPreset(programIndex))
        return false;

    const int current = currentProgram.load();
    const bool wasCurrent = programIndex == current;
    const auto currentName = getCurrentUserPresetName();

    if (! presets.deleteUserPreset(programIndex))
        return false;

    if (wasCurrent)
    {
        const int fallback = juce::jlimit(0, juce::jmax(0, getNumUiPrograms() - 1),
                                          programIndex > 0 ? programIndex - 1 : 0);
        currentProgram.store(fallback);

        if (fallback < presets.getNumFactoryPresets())
            hostProgram.store(fallback);

        applyPreset(presets.getPreset(fallback));
        storeCurrentParametersInSlot(getActiveABSlot());
    }
    else
    {
        reselectUserPreset(currentName);
    }

    updateHostDisplay();
    sendChangeMessage();
    return true;
}

//==============================================================================
// A/B comparison
int CrushJointsAudioProcessor::getActiveABSlot() const
{
    const juce::ScopedLock lock(abLock);
    return activeABSlot;
}

void CrushJointsAudioProcessor::setActiveABSlot(int slot)
{
    slot = juce::jlimit(0, 1, slot);

    ParameterSnapshot snapshotToApply {};

    {
        const juce::ScopedLock lock(abLock);

        if (slot == activeABSlot)
            return;

        // Preserve any edits made to the slot we are leaving.
        abSlots[activeABSlot] = captureParameterSnapshot();
        activeABSlot = slot;
        snapshotToApply = abSlots[slot];
    }

    applyParameterSnapshot(snapshotToApply);
    sendChangeMessage();
}

void CrushJointsAudioProcessor::copyActiveABToInactive()
{
    {
        const juce::ScopedLock lock(abLock);
        abSlots[activeABSlot] = captureParameterSnapshot();
        abSlots[1 - activeABSlot] = abSlots[activeABSlot];
    }

    sendChangeMessage();
}

bool CrushJointsAudioProcessor::isParameterLocked(int index) const
{
    if (index < 0 || index >= numLockableParameters)
        return false;

    return parameterLocks[static_cast<size_t>(index)].load();
}

void CrushJointsAudioProcessor::setParameterLocked(int index, bool locked)
{
    if (index < 0 || index >= numLockableParameters)
        return;

    parameterLocks[static_cast<size_t>(index)].store(locked);
}

void CrushJointsAudioProcessor::randomizeUnlockedParameters()
{
    juce::Random random;

    auto randomBetween = [&random](float low, float high)
    {
        return low + (high - low) * random.nextFloat();
    };

    auto write = [this](int index, juce::RangedAudioParameter* parameter, float normalised)
    {
        if (! isParameterLocked(index))
            parameter->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, normalised));
    };

    if (yoloRandomize.load())
    {
        // YOLO mode: the original full-range behaviour, including the corners
        // that safe mode avoids.
        write(lockableTube, tubeParam, random.nextFloat());
        write(lockableMech, mechParam, random.nextFloat());
        write(lockableCutoff, cutoffParam, randomBetween(0.15f, 1.0f));
        write(lockableRes, resParam, random.nextFloat());
        write(lockableAmount, amountParam, random.nextFloat());
        write(lockableVolume, volumeParam,
              volumeParam->convertTo0to1(randomBetween(-12.0f, 6.0f)));
        write(lockableMix, mixParam, random.nextFloat());

        // tube_on, lpf_on, phat, comp_on and master_on are deliberately not
        // randomised: flipping a module off would often produce silence.
        return;
    }

    // Safe mode: keep every value inside a musical range and avoid the
    // combinations that are harsh or dangerous to monitor.
    float tube = randomBetween(0.0f, kRandomizeMaxDistortion);
    float mech = randomBetween(0.0f, kRandomizeMaxDistortion);
    float cutoff = randomBetween(kRandomizeCutoffMin, kRandomizeCutoffMax);
    float res = randomBetween(0.0f, kRandomizeMaxResonance);
    float amount = randomBetween(kRandomizeMinAmount, kRandomizeMaxAmount);
    float mix = randomBetween(kRandomizeMinMix, 1.0f);
    const float volumeDb = randomBetween(kRandomizeMinVolumeDb, kRandomizeMaxVolumeDb);

    // Locked parameters keep their current values, and the joint limits below
    // must see those real values.
    const auto current = [](juce::RangedAudioParameter* parameter)
    {
        return parameter->getValue();
    };

    if (isParameterLocked(lockableTube))
        tube = current(tubeParam);
    if (isParameterLocked(lockableMech))
        mech = current(mechParam);
    if (isParameterLocked(lockableCutoff))
        cutoff = current(cutoffParam);
    if (isParameterLocked(lockableRes))
        res = current(resParam);
    if (isParameterLocked(lockableAmount))
        amount = current(amountParam);

    // Distortion: cap the sum of the two waveshapers. If one is locked, the
    // other gives way; if both are locked, the user's values win.
    if (tube + mech > kRandomizeMaxCombinedDrive)
    {
        const bool tubeUnlocked = ! isParameterLocked(lockableTube);
        const bool mechUnlocked = ! isParameterLocked(lockableMech);

        if (tubeUnlocked && mechUnlocked)
        {
            const float scale = kRandomizeMaxCombinedDrive / (tube + mech);
            tube *= scale;
            mech *= scale;
        }
        else if (tubeUnlocked)
        {
            tube = juce::jmax(0.0f, kRandomizeMaxCombinedDrive - mech);
        }
        else if (mechUnlocked)
        {
            mech = juce::jmax(0.0f, kRandomizeMaxCombinedDrive - tube);
        }
    }

    // Filter: high resonance is only safe above a certain cutoff.
    if (cutoff < kRandomizeLowCutoff && res > kRandomizeMaxResonanceAtLowCutoff)
    {
        if (! isParameterLocked(lockableRes))
            res = kRandomizeMaxResonanceAtLowCutoff;
        else if (! isParameterLocked(lockableCutoff))
            cutoff = kRandomizeLowCutoff;
    }

    // Compression: do not stack the heaviest drive with the heaviest squash.
    const float drive = tube + mech;

    if (drive > kRandomizeHighDrive && amount > kRandomizeMaxAmountAtHighDrive)
    {
        if (! isParameterLocked(lockableAmount))
        {
            amount = kRandomizeMaxAmountAtHighDrive;
        }
        else
        {
            const bool tubeUnlocked = ! isParameterLocked(lockableTube);
            const bool mechUnlocked = ! isParameterLocked(lockableMech);

            if (tubeUnlocked && mechUnlocked)
            {
                const float scale = kRandomizeHighDrive / drive;
                tube *= scale;
                mech *= scale;
            }
            else if (tubeUnlocked)
            {
                tube = juce::jmax(0.0f, kRandomizeHighDrive - mech);
            }
            else if (mechUnlocked)
            {
                mech = juce::jmax(0.0f, kRandomizeHighDrive - tube);
            }
        }
    }

    write(lockableTube, tubeParam, tube);
    write(lockableMech, mechParam, mech);
    write(lockableCutoff, cutoffParam, cutoff);
    write(lockableRes, resParam, res);
    write(lockableAmount, amountParam, amount);
    write(lockableVolume, volumeParam, volumeParam->convertTo0to1(volumeDb));
    write(lockableMix, mixParam, mix);

    // tube_on, lpf_on, phat, comp_on and master_on stay unchanged in both modes.
}

bool CrushJointsAudioProcessor::isYoloRandomizeEnabled() const noexcept
{
    return yoloRandomize.load();
}

void CrushJointsAudioProcessor::setYoloRandomizeEnabled(bool enabled) noexcept
{
    yoloRandomize.store(enabled);
    sendChangeMessage();
}

//==============================================================================
// Parameter snapshots and preset helpers
CrushJointsAudioProcessor::ParameterSnapshot CrushJointsAudioProcessor::captureParameterSnapshot() const
{
    ParameterSnapshot snapshot {};
    snapshot.chainOrder = getChainOrder();

    for (int i = 0; i < kNumParameters; ++i)
        snapshot.values[static_cast<size_t>(i)] = parameterRefs[static_cast<size_t>(i)]->getValue();

    return snapshot;
}

void CrushJointsAudioProcessor::applyParameterSnapshot(const ParameterSnapshot& snapshot)
{
    for (int i = 0; i < kNumParameters; ++i)
        parameterRefs[static_cast<size_t>(i)]->setValueNotifyingHost(
            juce::jlimit(0.0f, 1.0f, snapshot.values[static_cast<size_t>(i)]));

    setChainOrder(snapshot.chainOrder);
}

void CrushJointsAudioProcessor::storeCurrentParametersInSlot(int slot)
{
    const juce::ScopedLock lock(abLock);
    abSlots[juce::jlimit(0, 1, slot)] = captureParameterSnapshot();
}

void CrushJointsAudioProcessor::initialiseABState()
{
    const juce::ScopedLock lock(abLock);
    abSlots[0] = captureParameterSnapshot();
    abSlots[1] = abSlots[0];
    activeABSlot = 0;
}

void CrushJointsAudioProcessor::applyPreset(const CrushJoints::Preset& preset)
{
    *tubeParam     = preset.tube;
    *mechParam     = preset.mech;
    *tubeOnParam   = preset.tubeOn ? 1 : 0;
    *cutoffParam   = preset.cutoff;
    *resParam      = preset.res;
    *lpfOnParam    = preset.lpfOn ? 1 : 0;
    *amountParam   = preset.amount;
    *phatParam     = preset.phat ? 1 : 0;
    *compOnParam   = preset.compOn ? 1 : 0;
    *volumeParam   = preset.volume;
    *mixParam      = preset.mix;
    *masterOnParam = preset.masterOn ? 1 : 0;
    *inputTrimParam = preset.inputTrim;
    *gainMatchParam = preset.gainMatch ? 1 : 0;
    setChainOrder(preset.chainOrder);
}

CrushJoints::Preset CrushJointsAudioProcessor::captureAsPreset(const juce::String& name) const
{
    CrushJoints::Preset preset;
    preset.name = name.trim().substring(0, 64);
    preset.tube = tubeParam->get();
    preset.mech = mechParam->get();
    preset.tubeOn = isOn(tubeOnParam);
    preset.cutoff = cutoffParam->get();
    preset.res = resParam->get();
    preset.lpfOn = isOn(lpfOnParam);
    preset.amount = amountParam->get();
    preset.phat = isOn(phatParam);
    preset.compOn = isOn(compOnParam);
    preset.volume = volumeParam->get();
    preset.mix = mixParam->get();
    preset.masterOn = isOn(masterOnParam);
    preset.inputTrim = inputTrimParam->get();
    preset.gainMatch = isOn(gainMatchParam);
    preset.chainOrder = getChainOrder();
    preset.category = CrushJoints::PresetCategory::user;
    return preset;
}

//==============================================================================
void CrushJointsAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty("currentProgram", currentProgram.load(), nullptr);
    state.setProperty("knobDragMode", knobDragMode.load(), nullptr);
    state.setProperty("yoloRandomize", yoloRandomize.load() ? 1 : 0, nullptr);
    state.setProperty("uiStyle", uiStyle.load(), nullptr);
    state.setProperty("hostProgram", hostProgram.load(), nullptr);

    juce::ValueTree abState("AB");
    abState.setProperty("version", 2, nullptr);
    {
        const juce::ScopedLock lock(abLock);

        // Capture any edits made to the active slot before serialising.
        abSlots[activeABSlot] = captureParameterSnapshot();
        abState.setProperty("active", activeABSlot, nullptr);

        for (int i = 0; i < kNumParameters; ++i)
        {
            const auto id = parameterRefs[static_cast<size_t>(i)]->getParameterID();
            abState.setProperty("a_" + id,
                                static_cast<double>(abSlots[0].values[static_cast<size_t>(i)]), nullptr);
            abState.setProperty("b_" + id,
                                static_cast<double>(abSlots[1].values[static_cast<size_t>(i)]), nullptr);
        }

        for (int i = 0; i < kNumStages; ++i)
        {
            const auto index = juce::String(i);
            abState.setProperty("ca" + index,
                                static_cast<int>(abSlots[0].chainOrder[static_cast<size_t>(i)]), nullptr);
            abState.setProperty("cb" + index,
                                static_cast<int>(abSlots[1].chainOrder[static_cast<size_t>(i)]), nullptr);
        }
    }

    // The restored APVTS state may already contain an AB child; never let
    // repeated save/load cycles accumulate duplicates.
    if (auto existing = state.getChildWithName("AB"); existing.isValid())
        state.removeChild(existing, nullptr);

    state.appendChild(abState, nullptr);

    juce::ValueTree lockState("LOCKS");

    for (int i = 0; i < numLockableParameters; ++i)
        lockState.setProperty("l" + juce::String(i), parameterLocks[static_cast<size_t>(i)].load(), nullptr);

    if (auto existing = state.getChildWithName("LOCKS"); existing.isValid())
        state.removeChild(existing, nullptr);

    state.appendChild(lockState, nullptr);

    juce::ValueTree midiState("MIDI");
    midiState.setProperty("version", 2, nullptr);

    for (int i = 0; i < kNumParameters; ++i)
    {
        const int controller = midiCCForParameter[static_cast<size_t>(i)].load();

        if (controller >= 0)
            midiState.setProperty("cc_" + parameterRefs[static_cast<size_t>(i)]->getParameterID(),
                                  controller, nullptr);
    }

    if (auto existing = state.getChildWithName("MIDI"); existing.isValid())
        state.removeChild(existing, nullptr);

    state.appendChild(midiState, nullptr);

    juce::ValueTree chainState("CHAIN");
    const auto order = getChainOrder();

    for (int i = 0; i < kNumStages; ++i)
        chainState.setProperty("s" + juce::String(i),
                               static_cast<int>(order[static_cast<size_t>(i)]), nullptr);

    if (auto existing = state.getChildWithName("CHAIN"); existing.isValid())
        state.removeChild(existing, nullptr);

    state.appendChild(chainState, nullptr);

    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void CrushJointsAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState(getXmlFromBinary(data, sizeInBytes));

    if (xmlState == nullptr)
        return;

    auto state = juce::ValueTree::fromXml(*xmlState);

    if (! state.isValid() || ! state.hasType(apvts.state.getType()))
        return;

    currentProgram.store(static_cast<int>(state.getProperty("currentProgram", 0)));
    knobDragMode.store(juce::jlimit(0, 1, static_cast<int>(state.getProperty("knobDragMode", 0))));
    yoloRandomize.store(static_cast<int>(state.getProperty("yoloRandomize", 0)) != 0);
    uiStyle.store(juce::jlimit(0, 1, static_cast<int>(state.getProperty("uiStyle", 0))));
    hostProgram.store(juce::jlimit(0, juce::jmax(0, presets.getNumFactoryPresets() - 1),
                                   static_cast<int>(state.getProperty("hostProgram", 0))));

    auto abState = state.getChildWithName("AB");
    auto lockState = state.getChildWithName("LOCKS");
    auto midiState = state.getChildWithName("MIDI");
    auto chainState = state.getChildWithName("CHAIN");

    // Keep APVTS.state limited to parameter data; program, A/B, lock, MIDI and
    // editor state are re-attached on every save.
    state.removeProperty("currentProgram", nullptr);
    state.removeProperty("knobDragMode", nullptr);
    state.removeProperty("yoloRandomize", nullptr);
    state.removeProperty("uiStyle", nullptr);
    state.removeProperty("hostProgram", nullptr);

    if (abState.isValid())
        state.removeChild(abState, nullptr);

    if (lockState.isValid())
        state.removeChild(lockState, nullptr);

    if (midiState.isValid())
        state.removeChild(midiState, nullptr);

    if (chainState.isValid())
        state.removeChild(chainState, nullptr);

    apvts.replaceState(state);

    ChainOrder restoredOrder = kDefaultChainOrder;

    if (chainState.isValid())
    {
        ChainOrder candidate = kDefaultChainOrder;

        for (int i = 0; i < kNumStages; ++i)
        {
            const int value = static_cast<int>(chainState.getProperty(
                "s" + juce::String(i), static_cast<int>(candidate[static_cast<size_t>(i)])));

            if (value >= 0 && value < kNumStages)
                candidate[static_cast<size_t>(i)] = static_cast<Stage>(value);
        }

        if (isValidChainOrder(candidate))
            restoredOrder = candidate;
    }

    chainOrderBits.store(encodeChainOrder(restoredOrder));

    resetMidiMappings();
    midiLearnTarget.store(-1);

    if (midiState.isValid())
    {
        const int midiVersion = static_cast<int>(midiState.getProperty("version", 1));

        int abPositionalCount = 0;

        if (abState.isValid() && static_cast<int>(abState.getProperty("version", 1)) < 2)
            while (abState.hasProperty("a" + juce::String(abPositionalCount)))
                ++abPositionalCount;

        const char* const* legacyIds = legacyIdsForCount(abPositionalCount);

        if (midiVersion >= 2)
        {
            for (int i = 0; i < kNumParameters; ++i)
            {
                const int controller = static_cast<int>(
                    midiState.getProperty(
                        "cc_" + parameterRefs[static_cast<size_t>(i)]->getParameterID(), -1));

                if (controller >= 0 && controller < 128)
                    mapMidiCC(i, controller);
            }
        }
        else
        {
            // Without a readable A/B slot we fall back to the full pre-v2
            // positional list (which still contained Boom).
            const char* const* ids = legacyIds != nullptr ? legacyIds : kOldFullParameterIds;
            const int positions = legacyIds != nullptr ? abPositionalCount : 15;

            for (int position = 0; position < positions; ++position)
            {
                const int controller = static_cast<int>(
                    midiState.getProperty("cc" + juce::String(position), -1));

                if (controller < 0 || controller >= 128)
                    continue;

                const char* id = ids[position];

                if (juce::String(id) == "boom")
                    continue;

                const int parameterIndex = findParameterIndex(id);

                if (parameterIndex >= 0)
                    mapMidiCC(parameterIndex, controller);
            }
        }
    }

    {
        const juce::ScopedLock lock(abLock);

        if (abState.isValid())
        {
            activeABSlot = juce::jlimit(0, 1, static_cast<int>(abState.getProperty("active", 0)));

            const int abVersion = static_cast<int>(abState.getProperty("version", 1));
            const bool idKeyed = abVersion >= 2;

            int positionalCount = 0;
            while (abState.hasProperty("a" + juce::String(positionalCount)))
                ++positionalCount;

            const char* const* legacyIds = idKeyed ? nullptr : legacyIdsForCount(positionalCount);

            for (int i = 0; i < kNumParameters; ++i)
            {
                const auto defaultValue = static_cast<double>(
                    parameterRefs[static_cast<size_t>(i)]->getValue());
                abSlots[0].values[static_cast<size_t>(i)] = static_cast<float>(defaultValue);
                abSlots[1].values[static_cast<size_t>(i)] = static_cast<float>(defaultValue);
            }

            if (idKeyed)
            {
                for (int i = 0; i < kNumParameters; ++i)
                {
                    const auto id = parameterRefs[static_cast<size_t>(i)]->getParameterID();
                    const auto defaultValue = static_cast<double>(
                        abSlots[0].values[static_cast<size_t>(i)]);

                    abSlots[0].values[static_cast<size_t>(i)] = static_cast<float>(
                        static_cast<double>(abState.getProperty("a_" + id, defaultValue)));
                    abSlots[1].values[static_cast<size_t>(i)] = static_cast<float>(
                        static_cast<double>(abState.getProperty("b_" + id, defaultValue)));
                }
            }
            else
            {
                const int count = legacyIds != nullptr
                                      ? positionalCount
                                      : juce::jmin(positionalCount, kNumParameters);

                for (int position = 0; position < count; ++position)
                {
                    const char* id = legacyIds != nullptr
                                         ? legacyIds[position]
                                         : kCurrentParameterIds[position];

                    if (legacyIds != nullptr && juce::String(id) == "boom")
                        continue;

                    const int destination = legacyIds != nullptr
                                                ? findParameterIndex(id)
                                                : position;

                    if (destination < 0 || destination >= kNumParameters)
                        continue;

                    const auto index = juce::String(position);
                    const auto defaultValue = static_cast<double>(
                        abSlots[0].values[static_cast<size_t>(destination)]);

                    abSlots[0].values[static_cast<size_t>(destination)] = static_cast<float>(
                        static_cast<double>(abState.getProperty("a" + index, defaultValue)));
                    abSlots[1].values[static_cast<size_t>(destination)] = static_cast<float>(
                        static_cast<double>(abState.getProperty("b" + index, defaultValue)));
                }
            }

            for (int i = 0; i < kNumStages; ++i)
            {
                const auto index = juce::String(i);
                const auto defaultStage = static_cast<int>(kDefaultChainOrder[static_cast<size_t>(i)]);
                const int stageA = static_cast<int>(abState.getProperty("ca" + index, defaultStage));
                const int stageB = static_cast<int>(abState.getProperty("cb" + index, defaultStage));

                abSlots[0].chainOrder[static_cast<size_t>(i)] =
                    static_cast<Stage>(juce::jlimit(0, kNumStages - 1, stageA));
                abSlots[1].chainOrder[static_cast<size_t>(i)] =
                    static_cast<Stage>(juce::jlimit(0, kNumStages - 1, stageB));
            }

            if (! isValidChainOrder(abSlots[0].chainOrder))
                abSlots[0].chainOrder = kDefaultChainOrder;

            if (! isValidChainOrder(abSlots[1].chainOrder))
                abSlots[1].chainOrder = kDefaultChainOrder;
        }
        else
        {
            // Legacy state without A/B data: both slots start from the
            // restored parameter values.
            activeABSlot = 0;
            abSlots[0] = captureParameterSnapshot();
            abSlots[1] = abSlots[0];
        }

        // The active slot is authoritative for the current order.
        if (abState.isValid())
            chainOrderBits.store(encodeChainOrder(abSlots[activeABSlot].chainOrder));
    }

    for (int i = 0; i < numLockableParameters; ++i)
    {
        const auto propertyName = "l" + juce::String(i);
        parameterLocks[static_cast<size_t>(i)].store(
            lockState.isValid() && static_cast<bool>(lockState.getProperty(propertyName, false)));
    }

    currentProgram.store(juce::jlimit(0, juce::jmax(0, getNumUiPrograms() - 1),
                                      currentProgram.load()));

    // The host already owns the state it just restored. Notifying it here can
    // make it re-read parameters from the edit controller before that
    // controller has been synchronised, which shows up as a state-restoration
    // race in pluginval.
    sendChangeMessage();
}

//==============================================================================
// This creates new instances of the plugin. It is required by the JUCE
// plugin wrappers and must have exactly this signature.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new CrushJointsAudioProcessor();
}