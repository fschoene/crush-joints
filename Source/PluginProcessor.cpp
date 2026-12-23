#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Common/ValueText.h"
#include "CutoffCurve.h"
#include <cmath>

using CrushJoints::decodeChainOrder;
using CrushJoints::encodeChainOrder;
using CrushJoints::kNumStages;

namespace
{
    namespace ValueText = CrushJoints::ValueText;

    // Hosts may send arbitrary normalised values to a two-state switch. Using a
    // two-choice parameter keeps the stored value discrete (0 or 1) and avoids
    // the raw-normalised-value behaviour of AudioParameterBool.
    bool isOn(const juce::AudioParameterChoice* parameter)
    {
        return parameter->getIndex() != 0;
    }

    // Bypass, chain-order and input-gain changes ramp instead of clicking.
    constexpr double kBypassFadeSeconds = 0.005;
    constexpr double kOrderFadeSeconds = 0.005;
    constexpr double kInputGainRampSeconds = 0.010;

    // Gain Match detector. It averages both signals over the same window and
    // updates the gain every kGainMatchHop samples.
    constexpr int kGainMatchHop = 32;
    constexpr double kGainMatchWindowSeconds = 0.050;
    constexpr double kGainMatchAttackSeconds = 0.020;
    constexpr double kGainMatchReleaseSeconds = 0.300;
    constexpr float kGainMatchMinGain = 0.001f;    // -60 dB
    constexpr float kGainMatchMaxGain = 15.849f;   // +24 dB

    // Far above any real signal; keeps the DSP finite for broken input.
    constexpr float kMaxInputMagnitude = 1000.0f;

    // Controllers 120 to 127 are channel mode messages, not knobs.
    constexpr int kNumMappableControllers = 120;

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

    std::unique_ptr<juce::AudioParameterFloat> makeContinuous(const juce::String& id,
                                                              const juce::String& name,
                                                              float minimum, float maximum,
                                                              float defaultValue,
                                                              ValueText::Kind kind,
                                                              int versionHint)
    {
        return std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID { id, versionHint }, name,
            juce::NormalisableRange<float>(minimum, maximum, 0.01f), defaultValue,
            juce::AudioParameterFloatAttributes()
                .withLabel(kind == ValueText::Kind::decibels ? "dB" : "")
                .withStringFromValueFunction([](float value, int)
                {
                    // Rounding leaves tiny negative values, shown as "-0.00".
                    return juce::String(std::abs(value) < 0.005f ? 0.0f : value, 2);
                })
                .withValueFromStringFunction([kind](const juce::String& text)
                {
                    return ValueText::parse(text, kind);
                }));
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
                makeContinuous("tube", "Tube", 0.0f, 1.0f, 0.0f,
                               ValueText::Kind::amount, kLegacyParameterHint),
                makeContinuous("mech", "Mech", 0.0f, 1.0f, 0.0f,
                               ValueText::Kind::amount, kLegacyParameterHint),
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
                            return ValueText::parse(text, ValueText::Kind::frequency);
                        })),
                makeContinuous("res", "Resonance", 0.0f, 1.0f, 0.0f,
                               ValueText::Kind::amount, kLegacyParameterHint),
                std::unique_ptr<juce::AudioParameterChoice>(
                    makeOnOff("lpf_on", "Filter On", false, kLegacyParameterHint)),
                
                // Compressor parameters
                makeContinuous("amount", "Amount", 0.0f, 1.0f, 0.0f,
                               ValueText::Kind::amount, kLegacyParameterHint),
                std::unique_ptr<juce::AudioParameterChoice>(
                    makeOnOff("phat", "Phat Mode", false, kLegacyParameterHint)),
                std::unique_ptr<juce::AudioParameterChoice>(
                    makeOnOff("comp_on", "Compressor On", true, kLegacyParameterHint)),
                
                // Master parameters
                makeContinuous("volume", "Volume", -60.0f, 12.0f, 0.0f,
                               ValueText::Kind::decibels, kLegacyParameterHint),
                makeContinuous("mix", "Mix", 0.0f, 1.0f, 1.0f,
                               ValueText::Kind::amount, kLegacyParameterHint),
                std::unique_ptr<juce::AudioParameterChoice>(
                    makeOnOff("master_on", "Master On", true, kLegacyParameterHint)),

                // Gain staging
                makeContinuous("input_trim", "Input", -24.0f, 24.0f, 0.0f,
                               ValueText::Kind::decibels, kV2ParameterHint),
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

    startTimerHz(30);
}

CrushJointsAudioProcessor::~CrushJointsAudioProcessor()
{
    stopTimer();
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
    // The longest ring of the filter (80 Hz, full resonance) needs about
    // 190 ms to fall by 60 dB.
    return 0.25;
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

    const int bufferSize = juce::jmax(kGainMatchHop, samplesPerBlock);
    rawBuffer.setSize(numChannels, bufferSize, false, false, true);
    dryBuffer.setSize(numChannels, bufferSize, false, false, true);

    bypassFade.reset(sampleRate, kBypassFadeSeconds);
    inputGain.reset(sampleRate, kInputGainRampSeconds);
    orderFadeSamples = juce::jmax(1, juce::roundToInt(sampleRate * kOrderFadeSeconds));

    const auto coefficient = [sampleRate](double samples, double seconds)
    {
        return static_cast<float>(1.0 - std::exp(-samples / (sampleRate * seconds)));
    };

    gainMatchAveraging = coefficient(1.0, kGainMatchWindowSeconds);
    gainMatchAttack = coefficient(kGainMatchHop, kGainMatchAttackSeconds);
    gainMatchRelease = coefficient(kGainMatchHop, kGainMatchReleaseSeconds);
    gainMatchStartLength = juce::roundToInt(sampleRate * kGainMatchWindowSeconds / kGainMatchHop);

    meterSampleRate = sampleRate;
    inputPeak.store(0.0f);
    outputPeak.store(0.0f);
    inputClipped.store(false);
    outputClipped.store(false);
    resetDsp();

    // No oversampling in the current signal path, so the plugin reports no
    // added latency.
    setLatencySamples(0);
}

void CrushJointsAudioProcessor::releaseResources()
{
    resetDsp();
}

void CrushJointsAudioProcessor::reset()
{
    resetDsp();
}

void CrushJointsAudioProcessor::resetDsp() noexcept
{
    distortion.reset();
    filter.reset();
    compressor.reset();
    master.reset();
    rawBuffer.clear();
    dryBuffer.clear();

    gainMatchCurrent = 1.0f;
    gainMatchStep = 0.0f;
    gainMatchInputPower = 0.0f;
    gainMatchOutputPower = 0.0f;
    gainMatchCounter = 0;
    gainMatchStartHops = gainMatchStartLength;
    gainMatchWasOn = false;
    gainMatchDb.store(0.0f);

    orderFadeRemaining = 0;
    hasProcessed = false;
}

//==============================================================================
CrushJointsAudioProcessor::BlockParameters CrushJointsAudioProcessor::readParameters() const noexcept
{
    BlockParameters p;
    p.tube = tubeParam->get();
    p.mech = mechParam->get();
    p.tubeOn = isOn(tubeOnParam);
    p.cutoff = cutoffParam->get();
    p.res = resParam->get();
    p.lpfOn = isOn(lpfOnParam);
    p.amount = amountParam->get();
    p.phat = isOn(phatParam);
    p.compOn = isOn(compOnParam);
    p.volume = volumeParam->get();
    p.mix = mixParam->get();
    p.masterOn = isOn(masterOnParam);
    p.inputTrim = inputTrimParam->get();
    p.gainMatch = isOn(gainMatchParam);
    p.order = getChainOrder();
    return p;
}

void CrushJointsAudioProcessor::refreshBlockParameters() noexcept
{
    // A preset writes 14 parameters one by one. Never process a block with
    // half of them changed (for example high drive with the old volume).
    const auto countBefore = bulkChangeCount.load();
    const bool activeBefore = bulkChangesActive.load() > 0;
    const auto fresh = readParameters();
    const bool consistent = ! activeBefore
                            && bulkChangesActive.load() == 0
                            && bulkChangeCount.load() == countBefore;

    if (consistent || ! hasProcessed)
        blockParameters = fresh;
}

void CrushJointsAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    process(buffer, midiMessages, false);
}

void CrushJointsAudioProcessor::processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    process(buffer, midiMessages, true);
}

void CrushJointsAudioProcessor::process(juce::AudioBuffer<float>& buffer,
                                        juce::MidiBuffer& midiMessages,
                                        bool hostBypass)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();

    // A mono track feeding a stereo output needs the mono signal in both
    // channels before the dry capture and the DSP chain.
    if (getTotalNumInputChannels() == 1 && getTotalNumOutputChannels() == 2 && numChannels >= 2)
        buffer.copyFrom(1, 0, buffer, 0, 0, numSamples);

    // Feed the Gain activity display with the raw input, even while the
    // plugin is bypassed. The editor reads the ring buffer at 30 Hz.
    {
        const int scopeStep = juce::jmax(1, numSamples / 32);
        int write = inputScopeWrite.load(std::memory_order_relaxed);

        for (int i = 0; i < numSamples; i += scopeStep)
        {
            float mono = 0.0f;

            for (int ch = 0; ch < numChannels; ++ch)
                mono += buffer.getSample(ch, i);

            inputScope[static_cast<size_t>(write)].store(
                mono / static_cast<float>(juce::jmax(1, numChannels)), std::memory_order_relaxed);
            write = (write + 1) % kInputScopeSize;
        }

        inputScopeWrite.store(write, std::memory_order_relaxed);
    }

    // MIDI learn and mapped controllers still work while the plugin is
    // bypassed, so a CC mapped to Master On can turn it back on.
    for (const auto metadata : midiMessages)
    {
        const auto message = metadata.getMessage();
        midiReceived.store(true, std::memory_order_relaxed);

        if (message.isController())
            handleMidiCC(message.getControllerNumber(),
                         static_cast<float>(message.getControllerValue()) / 127.0f);
    }

    refreshBlockParameters();

    if (numSamples == 0 || numChannels == 0)
        return;

    const bool active = blockParameters.masterOn && ! hostBypass;

    if (! hasProcessed)
    {
        bypassFade.setCurrentAndTargetValue(active ? 1.0f : 0.0f);
        activeOrder = blockParameters.order;
        inputGain.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(blockParameters.inputTrim));
        hasProcessed = true;
    }

    bypassFade.setTargetValue(active ? 1.0f : 0.0f);

    // Bypassed, the output is the untouched input. The effects keep running
    // unheard, so the filter, the compressor and above all Gain Match are up to
    // date when the plugin is switched back on.
    const bool bypassed = ! active && ! bypassFade.isSmoothing();
    const float rawPeak = bypassed ? buffer.getMagnitude(0, numSamples) : 0.0f;

    chunkInputPeak = 0.0f;

    // Work in chunks that fit the prepared buffers, and split where a
    // chain-order fade turns around.
    const int maxChunk = juce::jmin(rawBuffer.getNumSamples(), dryBuffer.getNumSamples());
    jassert(maxChunk > 0 && numChannels <= rawBuffer.getNumChannels());

    if (maxChunk <= 0 || numChannels > rawBuffer.getNumChannels())
        return;

    for (int start = 0; start < numSamples;)
    {
        if (orderFadeRemaining == 0 && blockParameters.order != activeOrder)
            orderFadeRemaining = orderFadeSamples;

        int length = juce::jmin(maxChunk, numSamples - start);

        if (orderFadeRemaining != 0)
            length = juce::jmin(length, std::abs(orderFadeRemaining));

        juce::AudioBuffer<float> chunk(buffer.getArrayOfWritePointers(), numChannels, start, length);
        processActiveChunk(chunk);
        start += length;
    }

    if (bypassed)
    {
        compressorGainReductionDb.store(0.0f);
        gainMatchDb.store(0.0f);
        updateMeterLevels(rawPeak, rawPeak, numSamples);
        return;
    }

    compressorGainReductionDb.store(compressor.getGainReductionDb());
    gainMatchDb.store(juce::Decibels::gainToDecibels(gainMatchCurrent, -60.0f));
    updateMeterLevels(chunkInputPeak, buffer.getMagnitude(0, numSamples), numSamples);
}

void CrushJointsAudioProcessor::processActiveChunk(juce::AudioBuffer<float>& buffer)
{
    const auto& p = blockParameters;
    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();

    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto* samples = buffer.getWritePointer(ch);

        // One NaN from another plugin would otherwise stay in the filter.
        for (int i = 0; i < numSamples; ++i)
            samples[i] = std::isfinite(samples[i])
                             ? juce::jlimit(-kMaxInputMagnitude, kMaxInputMagnitude, samples[i])
                             : 0.0f;

        // Gain Match measures the raw input, and bypass fades to it.
        rawBuffer.copyFrom(ch, 0, samples, numSamples);
    }

    // Input gain is global: both the wet chain and the dry side of Mix see it.
    // The IN meter reads after it, so its clip lamp shows an overdriven input.
    const bool boosting = p.inputTrim > 0.0f || inputGain.isSmoothing();
    inputGain.setTargetValue(juce::Decibels::decibelsToGain(p.inputTrim));
    inputGain.applyGain(buffer, numSamples);
    chunkInputPeak = juce::jmax(chunkInputPeak, buffer.getMagnitude(0, numSamples));

    // Push the current parameter values into the DSP modules.
    distortion.setTubeAmount(p.tube);
    distortion.setMechAmount(p.mech);
    distortion.setTubeOn(p.tubeOn);

    filter.setCutoff(p.cutoff);
    filter.setResonance(p.res);
    filter.setFilterOn(p.lpfOn);

    compressor.setAmount(p.amount);
    compressor.setPhatMode(p.phat);
    compressor.setCompressorOn(p.compOn);

    // Gain Match owns the output level; Master Volume is ignored while it is on.
    master.setVolume(p.gainMatch ? 0.0f : p.volume);
    master.setMix(p.mix);
    master.setMasterOn(true);

    // Master needs the dry signal while the mix target is below fully wet
    // and while a ramp towards fully wet is still running; dropping it early
    // would skip the 10 ms mix ramp and click.
    const bool needsDrySignal = master.needsDryBuffer();

    if (needsDrySignal)
        for (int ch = 0; ch < numChannels; ++ch)
            dryBuffer.copyFrom(ch, 0, buffer, ch, 0, numSamples);

    if (boosting)
        limitInputDrive(buffer);

    // Reorderable stages, then the fixed Master stage.
    for (const auto stage : activeOrder)
    {
        switch (stage)
        {
            case Stage::mech:       distortion.processMech(buffer); break;
            case Stage::filter:     filter.processBlock(buffer); break;
            case Stage::tube:       distortion.processTube(buffer); break;
            case Stage::compressor: compressor.processBlock(buffer); break;
        }
    }

    auto* dry = needsDrySignal ? &dryBuffer : nullptr;
    applyGainMatch(buffer, dry);
    master.processBlock(buffer, dry);

    // A new chain order takes over at a short dip to silence.
    if (orderFadeRemaining != 0)
    {
        const auto level = [this](int remaining)
        {
            const float position = static_cast<float>(std::abs(remaining))
                                   / static_cast<float>(orderFadeSamples);
            return remaining > 0 ? position : 1.0f - position;
        };

        const bool fadingOut = orderFadeRemaining > 0;
        const float from = level(orderFadeRemaining);
        orderFadeRemaining += fadingOut ? -numSamples : numSamples;
        const float to = orderFadeRemaining != 0 ? level(orderFadeRemaining)
                                                 : (fadingOut ? 0.0f : 1.0f);
        buffer.applyGainRamp(0, numSamples, from, to);

        if (fadingOut && orderFadeRemaining == 0)
        {
            activeOrder = p.order;
            orderFadeRemaining = -orderFadeSamples;
        }
    }

    if (bypassFade.isSmoothing())
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const float wet = bypassFade.getNextValue();

            for (int ch = 0; ch < numChannels; ++ch)
            {
                auto* samples = buffer.getWritePointer(ch);
                samples[i] = samples[i] * wet + rawBuffer.getSample(ch, i) * (1.0f - wet);
            }
        }
    }
    else if (bypassFade.getCurrentValue() <= 0.0f)
    {
        for (int ch = 0; ch < numChannels; ++ch)
            buffer.copyFrom(ch, 0, rawBuffer, ch, 0, numSamples);
    }
}

void CrushJointsAudioProcessor::limitInputDrive(juce::AudioBuffer<float>& buffer) noexcept
{
    // The original's Tube and compressor curves all peak at 0 dBFS and turn
    // around above it: more level makes them quieter, then inverted. The
    // original has no Input knob, so the boost must not push a signal past
    // that point. It rounds off from kKnee and approaches 0 dBFS. A signal
    // that is already hotter without the boost passes as in the original.
    constexpr float kKnee = 0.7f;

    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        auto* samples = buffer.getWritePointer(ch);
        const auto* raw = rawBuffer.getReadPointer(ch);

        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            const float level = std::abs(samples[i]);
            const float knee = juce::jmax(kKnee, std::abs(raw[i]));

            if (level <= knee)
                continue;

            const float room = 1.0f - knee;
            const float limited = room > 1.0e-4f
                                      ? knee + room * std::tanh((level - knee) / room)
                                      : knee;
            samples[i] = std::copysign(limited, samples[i]);
        }
    }
}

void CrushJointsAudioProcessor::applyGainMatch(juce::AudioBuffer<float>& buffer,
                                               juce::AudioBuffer<float>* dry)
{
    const bool enabled = blockParameters.gainMatch;

    if (enabled && ! gainMatchWasOn)
    {
        gainMatchInputPower = 0.0f;
        gainMatchOutputPower = 0.0f;
    }

    gainMatchWasOn = enabled;

    if (! enabled && juce::exactlyEqual(gainMatchCurrent, 1.0f) && juce::exactlyEqual(gainMatchStep, 0.0f))
        return;

    // Compares the raw input (before Input gain) with the mixed dry/wet
    // signal and applies the correction to both branches before Master.
    const float mix = blockParameters.mix;
    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();
    const float perChannel = 1.0f / static_cast<float>(numChannels);

    const auto addPower = [&](int i, float& inputPower, float& outputPower)
    {
        for (int ch = 0; ch < numChannels; ++ch)
        {
            const float raw = rawBuffer.getSample(ch, i);
            float mixed = buffer.getSample(ch, i);

            if (dry != nullptr)
                mixed = mixed * mix + dry->getSample(ch, i) * (1.0f - mix);

            inputPower += raw * raw;
            outputPower += mixed * mixed;
        }
    };

    // The very first sound after a reset: look ahead, because nothing has
    // been measured yet that could turn a loud setting down.
    if (enabled && gainMatchStartHops == gainMatchStartLength)
    {
        float inputPower = 0.0f;
        float outputPower = 0.0f;

        for (int i = 0; i < juce::jmin(numSamples, kGainMatchHop); ++i)
            addPower(i, inputPower, outputPower);

        if (inputPower > 0.0f && outputPower > inputPower)
        {
            gainMatchCurrent = juce::jmax(kGainMatchMinGain, std::sqrt(inputPower / outputPower));
            gainMatchStep = 0.0f;
        }
    }

    for (int i = 0; i < numSamples; ++i)
    {
        float inputPower = 0.0f;
        float outputPower = 0.0f;
        addPower(i, inputPower, outputPower);

        gainMatchInputPower += (inputPower * perChannel - gainMatchInputPower) * gainMatchAveraging;
        gainMatchOutputPower += (outputPower * perChannel - gainMatchOutputPower) * gainMatchAveraging;

        if (++gainMatchCounter >= kGainMatchHop)
        {
            gainMatchCounter = 0;
            updateGainMatchTarget();
        }

        gainMatchCurrent += gainMatchStep;

        for (int ch = 0; ch < numChannels; ++ch)
        {
            buffer.getWritePointer(ch)[i] *= gainMatchCurrent;

            if (dry != nullptr)
                dry->getWritePointer(ch)[i] *= gainMatchCurrent;
        }
    }
}

void CrushJointsAudioProcessor::updateGainMatchTarget() noexcept
{
    float next = gainMatchCurrent;

    if (! blockParameters.gainMatch)
    {
        // Release smoothly to unity when the switch is turned off.
        next += (1.0f - next) * gainMatchRelease;

        if (std::abs(next - 1.0f) < 1.0e-4f)
        {
            gainMatchCurrent = 1.0f;
            next = 1.0f;
        }
    }
    else if (gainMatchInputPower > 1.0e-10f && gainMatchOutputPower > 1.0e-12f)
    {
        const float target = juce::jlimit(kGainMatchMinGain, kGainMatchMaxGain,
                                          std::sqrt(gainMatchInputPower / gainMatchOutputPower));

        // Reduce quickly to catch transients, release slowly to avoid
        // pumping. Hold the last gain while the input is silent.
        // Right after a reset there is no earlier gain to keep, so a loud
        // setting is followed at once. Boosts always rise slowly.
        const bool starting = gainMatchStartHops > 0;
        gainMatchStartHops = juce::jmax(0, gainMatchStartHops - 1);

        if (starting && target < 1.0f)
            next = target;
        else
            next += (target - next) * (target < next ? gainMatchAttack : gainMatchRelease);
    }

    gainMatchStep = (next - gainMatchCurrent) / static_cast<float>(kGainMatchHop);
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

    if (outputBlockPeak >= CrushJoints::Master::kLimiterCeiling)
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
        notifyStateChanged();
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

    if (chainOrderBits.exchange(encodeChainOrder(order)) != encodeChainOrder(order))
        notifyStateChanged();
}

//==============================================================================
int CrushJointsAudioProcessor::getKnobDragMode() const noexcept
{
    return knobDragMode.load();
}

void CrushJointsAudioProcessor::setKnobDragMode(int mode) noexcept
{
    knobDragMode.store(juce::jlimit(0, 1, mode));
    notifyStateChanged();
}

void CrushJointsAudioProcessor::startMidiLearn(const juce::String& parameterID)
{
    const int index = findParameterIndex(parameterID);

    if (index < 0)
        return;

    midiReceived.store(false);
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

    {
        const juce::SpinLock::ScopedLockType lock(midiMappingLock);
        const int controller = midiCCForParameter[static_cast<size_t>(index)].load();

        if (controller >= 0)
            midiParameterForCC[static_cast<size_t>(controller)].store(-1);

        midiCCForParameter[static_cast<size_t>(index)].store(-1);
    }

    notifyStateChanged();
}

void CrushJointsAudioProcessor::clearAllMidiMappings()
{
    resetMidiMappings();
    notifyStateChanged();
}

void CrushJointsAudioProcessor::resetMidiMappings() noexcept
{
    const juce::SpinLock::ScopedLockType lock(midiMappingLock);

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
        || controller < 0 || controller >= kNumMappableControllers)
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
    if (controller < 0 || controller >= kNumMappableControllers)
        return;

    if (midiLearnTarget.load() >= 0)
    {
        // Never wait for the message thread. If it is editing the mappings
        // right now, the next controller message is learned instead.
        const juce::SpinLock::ScopedTryLockType lock(midiMappingLock);

        if (lock.isLocked())
        {
            const int learnTarget = midiLearnTarget.exchange(-1);

            if (learnTarget >= 0)
            {
                mapMidiCC(learnTarget, controller);
                lastLearnedCC.store(controller);
                midiMappingChanged.store(true);
            }
        }
    }

    const int parameterIndex = midiParameterForCC[static_cast<size_t>(controller)].load();

    if (parameterIndex < 0)
        return;

    const auto index = static_cast<size_t>(parameterIndex);
    const float newValue = juce::jlimit(0.0f, 1.0f, value);

    // Takes effect in this block, also in an offline render. The host and the
    // editor are told from timerCallback().
    static_cast<juce::AudioProcessorParameter*>(parameterRefs[index])->setValue(newValue);
    midiValue[index].store(newValue);
    midiPending[index].store(true);
}

void CrushJointsAudioProcessor::timerCallback()
{
    for (int i = 0; i < kNumParameters; ++i)
        if (midiPending[static_cast<size_t>(i)].exchange(false))
            parameterRefs[static_cast<size_t>(i)]->setValueNotifyingHost(
                midiValue[static_cast<size_t>(i)].load());

    if (midiMappingChanged.exchange(false))
        notifyStateChanged();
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

    loadProgram(index, false);
}

void CrushJointsAudioProcessor::selectProgram(int index)
{
    loadProgram(index, true);
}

void CrushJointsAudioProcessor::notifyProgramChanged()
{
    updateHostDisplay(ChangeDetails().withProgramChanged(true)
                                     .withNonParameterStateChanged(true));
    sendChangeMessage();
}

void CrushJointsAudioProcessor::notifyStateChanged()
{
    // Chain order, locks, MIDI mappings, A/B and editor settings are saved
    // with the project, so the host has to know that it changed.
    updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
    sendChangeMessage();
}

void CrushJointsAudioProcessor::loadProgram(int index, bool withGestures)
{
    if (index < 0 || index >= getNumUiPrograms())
        return;

    applyPreset(presets.getPreset(index), withGestures);
    currentProgram.store(index);

    if (index < presets.getNumFactoryPresets())
        hostProgram.store(index);

    storeCurrentParametersInSlot(getActiveABSlot());

    notifyProgramChanged();
}

const juce::String CrushJointsAudioProcessor::getProgramName(int index)
{
    if (index >= 0 && index < getNumUiPrograms())
        return presets.getPreset(index).name;

    return "Default";
}

int CrushJointsAudioProcessor::findUserPreset(const juce::String& name) const
{
    return presets.findUserPreset(name);
}

int CrushJointsAudioProcessor::findProgram(const juce::String& name) const
{
    if (name.isEmpty())
        return -1;

    for (int i = 0; i < presets.getNumFactoryPresets(); ++i)
        if (presets.getPreset(i).name == name)
            return i;

    return presets.findUserPreset(name);
}

bool CrushJointsAudioProcessor::isCurrentPresetEdited() const
{
    const auto preset = presets.getPreset(getCurrentUiProgram());
    const auto values = toParameterValues(preset);

    for (int i = 0; i < getNumPresetParameters(preset); ++i)
        if (std::abs(parameterRefs[static_cast<size_t>(i)]->getValue()
                     - values[static_cast<size_t>(i)]) > 1.0e-4f)
            return true;

    return getChainOrder() != preset.chainOrder;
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
        currentProgram.store(getCurrentProgram());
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

    notifyProgramChanged();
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

    notifyProgramChanged();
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
        // Only the selection moves. Loading another preset here would throw
        // away the current sound.
        currentProgram.store(getCurrentProgram());
        storeCurrentParametersInSlot(getActiveABSlot());
    }
    else
    {
        reselectUserPreset(currentName);
    }

    notifyProgramChanged();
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

    // Show the preset this slot came from. The host's program stays as it is:
    // changing it could make the host load that preset over the slot's edits.
    if (const int program = findProgram(snapshotToApply.presetName); program >= 0)
        currentProgram.store(program);

    notifyStateChanged();
}

void CrushJointsAudioProcessor::copyActiveABToInactive()
{
    {
        const juce::ScopedLock lock(abLock);
        abSlots[activeABSlot] = captureParameterSnapshot();
        abSlots[1 - activeABSlot] = abSlots[activeABSlot];
    }

    notifyStateChanged();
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

    if (parameterLocks[static_cast<size_t>(index)].exchange(locked) != locked)
        notifyStateChanged();
}

void CrushJointsAudioProcessor::randomizeUnlockedParameters()
{
    const ScopedBulkChange bulkChange(*this);
    juce::Random random;

    auto randomBetween = [&random](float low, float high)
    {
        return low + (high - low) * random.nextFloat();
    };

    auto write = [this](int index, juce::RangedAudioParameter* parameter, float normalised)
    {
        if (! isParameterLocked(index))
            writeParameter(*parameter, normalised, true);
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
    notifyStateChanged();
}

//==============================================================================
// Parameter snapshots and preset helpers
CrushJointsAudioProcessor::ParameterSnapshot CrushJointsAudioProcessor::captureParameterSnapshot() const
{
    ParameterSnapshot snapshot {};
    snapshot.chainOrder = getChainOrder();
    snapshot.presetName = presets.getPreset(getCurrentUiProgram()).name;

    for (int i = 0; i < kNumParameters; ++i)
        snapshot.values[static_cast<size_t>(i)] = parameterRefs[static_cast<size_t>(i)]->getValue();

    return snapshot;
}

void CrushJointsAudioProcessor::applyParameterSnapshot(const ParameterSnapshot& snapshot)
{
    const ScopedBulkChange bulkChange(*this);

    for (int i = 0; i < kNumParameters; ++i)
        writeParameter(*parameterRefs[static_cast<size_t>(i)],
                       snapshot.values[static_cast<size_t>(i)], true);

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

void CrushJointsAudioProcessor::writeParameter(juce::RangedAudioParameter& parameter,
                                               float normalised, bool withGesture)
{
    const float value = juce::jlimit(0.0f, 1.0f, normalised);

    if (juce::exactlyEqual(parameter.getValue(), value))
        return;

    if (withGesture)
        parameter.beginChangeGesture();

    parameter.setValueNotifyingHost(value);

    if (withGesture)
        parameter.endChangeGesture();
}

int CrushJointsAudioProcessor::getNumPresetParameters(const CrushJoints::Preset& preset) noexcept
{
    // Factory presets know nothing about Input and Gain Match, the last two
    // parameters. They stay as they are, so presets can be compared at one
    // level. User presets store both.
    return preset.category == CrushJoints::PresetCategory::user ? kNumParameters
                                                                : kNumParameters - 2;
}

std::array<float, CrushJointsAudioProcessor::kNumParameters>
CrushJointsAudioProcessor::toParameterValues(const CrushJoints::Preset& preset) const
{
    const auto onOff = [](bool on) { return on ? 1.0f : 0.0f; };

    std::array<float, kNumParameters> values {
        preset.tube, preset.mech, onOff(preset.tubeOn),
        preset.cutoff, preset.res, onOff(preset.lpfOn),
        preset.amount, onOff(preset.phat), onOff(preset.compOn),
        preset.volume, preset.mix, onOff(preset.masterOn),
        preset.inputTrim, onOff(preset.gainMatch)
    };

    for (int i = 0; i < kNumParameters; ++i)
        values[static_cast<size_t>(i)] =
            parameterRefs[static_cast<size_t>(i)]->convertTo0to1(values[static_cast<size_t>(i)]);

    return values;
}

void CrushJointsAudioProcessor::applyPreset(const CrushJoints::Preset& preset, bool withGestures)
{
    const ScopedBulkChange bulkChange(*this);

    const auto values = toParameterValues(preset);

    for (int i = 0; i < getNumPresetParameters(preset); ++i)
        writeParameter(*parameterRefs[static_cast<size_t>(i)],
                       values[static_cast<size_t>(i)], withGestures);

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
    state.setProperty("editorWidth", editorWidth.load(), nullptr);
    state.setProperty("presetName", presets.getPreset(getCurrentUiProgram()).name, nullptr);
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

        abState.setProperty("presetA", abSlots[0].presetName, nullptr);
        abState.setProperty("presetB", abSlots[1].presetName, nullptr);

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

    const ScopedBulkChange bulkChange(*this);

    currentProgram.store(static_cast<int>(state.getProperty("currentProgram", 0)));
    editorWidth.store(static_cast<int>(state.getProperty("editorWidth", 0)));
    const auto restoredPresetName = state.getProperty("presetName").toString();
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
    state.removeProperty("presetName", nullptr);
    state.removeProperty("editorWidth", nullptr);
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
        const juce::SpinLock::ScopedLockType mappingLock(midiMappingLock);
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

                if (controller >= 0 && controller < kNumMappableControllers)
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

                if (controller < 0 || controller >= kNumMappableControllers)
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

            // A damaged project must not put NaN into a parameter.
            for (auto& slot : abSlots)
                for (int i = 0; i < kNumParameters; ++i)
                {
                    auto& value = slot.values[static_cast<size_t>(i)];
                    value = std::isfinite(value)
                                ? juce::jlimit(0.0f, 1.0f, value)
                                : parameterRefs[static_cast<size_t>(i)]->getValue();
                }

            abSlots[0].presetName = abState.getProperty("presetA").toString();
            abSlots[1].presetName = abState.getProperty("presetB").toString();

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

    if (restoredPresetName.isNotEmpty())
    {
        // The library may have changed since the project was saved, or be a
        // different one on this computer. Never show another preset's name.
        const int program = findProgram(restoredPresetName);
        currentProgram.store(program >= 0 ? program : getCurrentProgram());
    }
    else
    {
        currentProgram.store(juce::jlimit(0, juce::jmax(0, getNumUiPrograms() - 1),
                                          currentProgram.load()));
    }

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