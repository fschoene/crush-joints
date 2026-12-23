#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_graphics/juce_graphics.h>

#include "PluginProcessor.h"
#include "Common/ValueText.h"
#include "GUI/ChainStrip.h"
#include "GUI/PresetBrowser.h"
#include "GUI/CrushJointsLookAndFeel.h"
#include "DSP/Distortion.h"
#include "DSP/LadderFilter.h"
#include "DSP/Master.h"

#include <iostream>
#include <cstdlib>
#include <functional>
#include <limits>
#include <vector>

namespace
{
    int failures = 0;

    void check(bool condition, const juce::String& message)
    {
        if (! condition)
        {
            ++failures;
            std::cerr << "FAIL: " << message << '\n';
        }
    }

    void checkClose(float actual, float expected, float tolerance, const juce::String& message)
    {
        if (std::abs(actual - expected) > tolerance)
        {
            ++failures;
            std::cerr << "FAIL: " << message
                      << " (expected " << expected << ", got " << actual << ")\n";
        }
    }

    juce::Component* findComponentByID(juce::Component& root, const juce::String& id)
    {
        if (root.getComponentID() == id)
            return &root;

        for (int i = 0; i < root.getNumChildComponents(); ++i)
            if (auto* found = findComponentByID(*root.getChildComponent(i), id))
                return found;

        return nullptr;
    }

    juce::RangedAudioParameter* getParam(CrushJointsAudioProcessor& processor, const char* id)
    {
        return processor.getAPVTS().getParameter(id);
    }

    void setValue(CrushJointsAudioProcessor& processor, const char* id, float value)
    {
        auto* parameter = getParam(processor, id);
        parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
    }

    float getValue(CrushJointsAudioProcessor& processor, const char* id)
    {
        auto* parameter = getParam(processor, id);
        return parameter->convertFrom0to1(parameter->getValue());
    }

    void testABComparison()
    {
        CrushJointsAudioProcessor processor;

        processor.setActiveABSlot(0);
        setValue(processor, "tube", 0.8f);

        processor.setActiveABSlot(1);
        checkClose(getValue(processor, "tube"), 0.0f, 1.0e-4f, "B starts from defaults");

        processor.setActiveABSlot(0);
        checkClose(getValue(processor, "tube"), 0.8f, 1.0e-4f, "A restores the edited value");

        processor.copyActiveABToInactive(); // A -> B
        setValue(processor, "tube", 0.2f);

        processor.setActiveABSlot(1);
        checkClose(getValue(processor, "tube"), 0.8f, 1.0e-4f, "copy A to B");

        processor.setActiveABSlot(0);
        checkClose(getValue(processor, "tube"), 0.2f, 1.0e-4f, "A retains its edit after copy");
    }

    void testLegacyABMigration()
    {
        CrushJointsAudioProcessor processor;
        processor.prepareToPlay(44100.0, 512);

        // Take a current state, replace its A/B child with the pre-Boom
        // positional layout (a0..a11) and restore it.
        juce::MemoryBlock currentState;
        processor.getStateInformation(currentState);

        std::unique_ptr<juce::XmlElement> xml(
            juce::AudioProcessor::getXmlFromBinary(currentState.getData(),
                                                  static_cast<int>(currentState.getSize())));
        check(xml != nullptr, "current state parses");

        auto tree = juce::ValueTree::fromXml(*xml);
        auto currentAB = tree.getChildWithName("AB");
        check(currentAB.isValid(), "current state has an AB child");
        tree.removeChild(currentAB, nullptr);

        juce::ValueTree legacyAB("AB");
        legacyAB.setProperty("active", 0, nullptr);

        // Old order: tube, mech, tube_on, cutoff, res, lpf_on, amount, phat,
        // comp_on, volume, mix, master_on.
        const float oldValues[] = { 0.25f, 0.5f, 0.0f, 0.5f, 0.4f, 0.0f,
                                    0.6f, 0.0f, 1.0f, 0.5f, 1.0f, 1.0f };

        for (int i = 0; i < 12; ++i)
        {
            legacyAB.setProperty("a" + juce::String(i), oldValues[i], nullptr);
            legacyAB.setProperty("b" + juce::String(i), oldValues[i], nullptr);
        }

        tree.appendChild(legacyAB, nullptr);

        if (auto currentMidi = tree.getChildWithName("MIDI"); currentMidi.isValid())
            tree.removeChild(currentMidi, nullptr);

        juce::ValueTree legacyMidi("MIDI");
        legacyMidi.setProperty("cc8", 42, nullptr); // old comp_on position
        tree.appendChild(legacyMidi, nullptr);

        juce::MemoryBlock legacyState;
        juce::AudioProcessor::copyXmlToBinary(*tree.createXml(), legacyState);
        processor.setStateInformation(legacyState.getData(), static_cast<int>(legacyState.getSize()));

        processor.setActiveABSlot(1);

        checkClose(getValue(processor, "tube"), 0.25f, 1.0e-4f,
                   "legacy A/B tube migrates");
        checkClose(getValue(processor, "mech"), 0.5f, 1.0e-4f,
                   "legacy A/B mech migrates");
        checkClose(getValue(processor, "comp_on"), 1.0f, 0.0f,
                   "legacy comp_on stays comp_on");
        check(processor.getMidiCCForParameter("comp_on") == 42,
              "legacy MIDI mapping follows the parameter, not the old index");

        // A v2 state saved while Boom existed has thirteen positional values,
        // with Boom at index 8. Its slot is dropped rather than shifted into
        // comp_on, and the MIDI mapping follows the same layout.
        juce::MemoryBlock postBoomState;
        processor.getStateInformation(postBoomState);

        std::unique_ptr<juce::XmlElement> postBoomXml(
            juce::AudioProcessor::getXmlFromBinary(postBoomState.getData(),
                                                  static_cast<int>(postBoomState.getSize())));
        check(postBoomXml != nullptr, "post-Boom state parses");

        auto postBoomTree = juce::ValueTree::fromXml(*postBoomXml);
        auto postBoomAB = postBoomTree.getChildWithName("AB");

        if (postBoomAB.isValid())
            postBoomTree.removeChild(postBoomAB, nullptr);

        if (auto postBoomMidi = postBoomTree.getChildWithName("MIDI"); postBoomMidi.isValid())
            postBoomTree.removeChild(postBoomMidi, nullptr);

        juce::ValueTree boomAB("AB");
        boomAB.setProperty("active", 0, nullptr);

        // Old order: tube, mech, tube_on, cutoff, res, lpf_on, amount, phat,
        // boom, comp_on, volume, mix, master_on.
        const float boomValues[] = { 0.2f, 0.3f, 1.0f, 0.5f, 0.2f, 1.0f,
                                     0.4f, 1.0f, 1.0f, 0.0f, 0.3f, 0.8f, 1.0f };

        for (int i = 0; i < 13; ++i)
        {
            boomAB.setProperty("a" + juce::String(i), boomValues[i], nullptr);
            boomAB.setProperty("b" + juce::String(i), boomValues[i], nullptr);
        }

        postBoomTree.appendChild(boomAB, nullptr);

        juce::ValueTree boomMidi("MIDI");
        boomMidi.setProperty("cc8", 44, nullptr); // old Boom position
        boomMidi.setProperty("cc9", 43, nullptr); // old comp_on position
        postBoomTree.appendChild(boomMidi, nullptr);

        juce::MemoryBlock boomState;
        juce::AudioProcessor::copyXmlToBinary(*postBoomTree.createXml(), boomState);
        processor.setStateInformation(boomState.getData(), static_cast<int>(boomState.getSize()));
        processor.setActiveABSlot(1);

        const float expectedVolume = getParam(processor, "volume")->convertFrom0to1(0.3f);

        checkClose(getValue(processor, "comp_on"), 0.0f, 0.0f,
                   "Boom-era comp_on keeps its value");
        checkClose(getValue(processor, "volume"), expectedVolume, 1.0e-4f,
                   "Boom-era volume keeps its value");
        checkClose(getValue(processor, "mix"), 0.8f, 1.0e-4f,
                   "Boom-era mix keeps its value");
        check(processor.getMidiCCForParameter("comp_on") == 43,
              "Boom-era MIDI comp_on follows the parameter");
        check(processor.getMidiCCForParameter("volume") == -1,
              "Boom-era MIDI mapping does not shift into volume");
    }

    void testParameterVersionHints()
    {
        CrushJointsAudioProcessor processor;
        auto* apvts = &processor.getAPVTS();

        check(apvts->getParameter("tube")->getVersionHint() == 1,
              "pre-v2 parameters use AU version hint 1");
        check(apvts->getParameter("input_trim")->getVersionHint() == 2,
              "Input gain uses AU version hint 2");
        check(apvts->getParameter("gain_match")->getVersionHint() == 2,
              "Gain Match uses AU version hint 2");
    }

    void testProgramsAndState()
    {
        CrushJointsAudioProcessor processor;

        check(processor.getNumPrograms() >= 12, "factory program count");
        check(processor.getCurrentProgram() == 0, "initial program is Default");

        processor.setCurrentProgram(-1);
        check(processor.getCurrentProgram() == 0, "invalid negative program is ignored");
        processor.setCurrentProgram(9999);
        check(processor.getCurrentProgram() == 0, "invalid high program is ignored");

        processor.setCurrentProgram(3); // GTR Crunch
        setValue(processor, "input_trim", 6.0f);
        setValue(processor, "gain_match", 1.0f);
        processor.setCurrentProgram(4);
        checkClose(getValue(processor, "input_trim"), 6.0f, 1.0e-4f, "factory presets keep the Input gain");
        checkClose(getValue(processor, "gain_match"), 1.0f, 0.0f, "factory presets keep Gain Match");
        check(! processor.isCurrentPresetEdited(), "Input and Gain Match do not mark a factory preset");
        setValue(processor, "input_trim", 0.0f);
        setValue(processor, "gain_match", 0.0f);
        processor.setCurrentProgram(3);
        check(processor.getCurrentProgram() == 3, "current program index");
        checkClose(getValue(processor, "tube"), 0.4f, 1.0e-4f, "GTR Crunch tube");
        checkClose(getValue(processor, "cutoff"), 6000.0f, 1.0e-3f, "GTR Crunch cutoff");
        check(processor.getProgramName(3) == "GTR Crunch", "GTR Crunch name");

        // Set up a known A/B pair, then save and mutate the state.
        processor.setActiveABSlot(0);
        setValue(processor, "tube", 0.6f);
        processor.setActiveABSlot(1);
        setValue(processor, "tube", 0.3f);
        processor.setCurrentProgram(3); // active B becomes GTR Crunch

        const CrushJoints::ChainOrder customOrder {
            CrushJoints::Stage::compressor,
            CrushJoints::Stage::mech,
            CrushJoints::Stage::tube,
            CrushJoints::Stage::filter
        };
        processor.setChainOrder(customOrder);

        juce::MemoryBlock state;
        processor.getStateInformation(state);

        processor.setCurrentProgram(0);
        setValue(processor, "tube", 0.9f);

        processor.setStateInformation(state.getData(), static_cast<int>(state.getSize()));

        check(processor.getCurrentProgram() == 3, "program index survives state restore");
        check(processor.getActiveABSlot() == 1, "active A/B slot survives state restore");
        checkClose(getValue(processor, "tube"), 0.4f, 1.0e-4f, "parameters survive state restore");
        check(processor.getChainOrder() == customOrder, "chain order survives state restore");

        processor.setActiveABSlot(0);
        checkClose(getValue(processor, "tube"), 0.6f, 1.0e-4f, "slot A survives state restore");
        check(processor.getChainOrder() == CrushJoints::kDefaultChainOrder,
              "slot A keeps the default chain order");

        processor.setActiveABSlot(1);
        checkClose(getValue(processor, "tube"), 0.4f, 1.0e-4f, "slot B survives state restore");
        check(processor.getChainOrder() == customOrder, "slot B keeps its chain order");

        const auto tubeBeforeBadState = getValue(processor, "tube");
        juce::XmlElement wrongRoot("not-a-crushjoints-state");
        wrongRoot.setAttribute("tube", 0.9);
        juce::MemoryBlock wrongState;
        juce::AudioProcessor::copyXmlToBinary(wrongRoot, wrongState);
        processor.setStateInformation(wrongState.getData(), static_cast<int>(wrongState.getSize()));
        checkClose(getValue(processor, "tube"), tubeBeforeBadState, 1.0e-6f,
                   "a state with a foreign root tag is ignored");
    }

    void renderEditorSnapshot()
    {
        if (juce::SystemStats::getEnvironmentVariable("CRUSHJOINTS_RENDER_UI", {}).isEmpty())
            return;

        // The editor with the preset browser open, to check its placement.
        {
            CrushJointsAudioProcessor processor;
            std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
            editor->setVisible(true);
            editor->setSize(860, 440);

            std::function<juce::ComboBox*(juce::Component&)> findCombo = [&findCombo](juce::Component& parent) -> juce::ComboBox*
            {
                for (auto* child : parent.getChildren())
                {
                    if (auto* combo = dynamic_cast<juce::ComboBox*>(child))
                        return combo;

                    if (auto* found = findCombo(*child))
                        return found;
                }

                return nullptr;
            };

            if (auto* combo = findCombo(*editor))
            {
                combo->showPopup();
                const auto image = editor->createComponentSnapshot(editor->getLocalBounds(), true, 2.0f);
                const juce::File file("/tmp/crush-editor-preset-browser.png");
                file.deleteFile();

                if (auto stream = file.createOutputStream())
                {
                    juce::PNGImageFormat png;
                    png.writeImageToStream(image, *stream);
                    std::cout << "Wrote " << file.getFullPathName() << "\n";
                }
            }
        }

        // The preset browser in both skins: one bank view, one search.
        for (const auto style : { CrushJoints::UiStyle::risograph, CrushJoints::UiStyle::duotone })
        {
            CrushJointsAudioProcessor processor;

            for (const auto& query : { juce::String(), juce::String("cru") })
            {
                CrushJoints::CrushJointsLookAndFeel lookAndFeel;
                lookAndFeel.setStyle(style);

                CrushJoints::PresetBrowser browser;
                browser.setLookAndFeel(&lookAndFeel);

                std::vector<CrushJoints::PresetBrowserEntry> entries;

                for (int i = 0; i < processor.getNumUiPrograms(); ++i)
                    entries.push_back({ i, processor.getProgramName(i), processor.getPresetCategory(i),
                                        i == 12 || i == 3 });

                browser.setEntries(entries, { 12, 3 }, 14);
                browser.setSearchText(query);
                browser.highlightResult(2);

                const auto scale = 2.0f;
                juce::Image image(juce::Image::ARGB,
                                  juce::roundToInt(static_cast<float>(browser.getWidth() + 16) * scale),
                                  juce::roundToInt(static_cast<float>(browser.getHeight() + 16) * scale),
                                  true);
                {
                    juce::Graphics g(image);
                    g.addTransform(juce::AffineTransform::scale(scale));
                    g.fillAll(lookAndFeel.getTokens().paper2);
                    g.setOrigin(8, 8);
                    browser.paintEntireComponent(g, true);
                }

                const juce::File file("/tmp/crush-preset-browser-"
                                      + juce::String(style == CrushJoints::UiStyle::duotone ? "duotone" : "risograph")
                                      + (query.isEmpty() ? "" : "-search") + ".png");
                file.deleteFile();

                if (auto stream = file.createOutputStream())
                {
                    juce::PNGImageFormat png;
                    png.writeImageToStream(image, *stream);
                    std::cout << "Wrote " << file.getFullPathName() << "\n";
                }

                browser.setLookAndFeel(nullptr);
            }
        }

        auto renderState = [](const juce::String& tag, bool masterOff, int program = -1,
                              bool lockParameters = true, float scale = 1.0f,
                              CrushJoints::UiStyle style = CrushJoints::UiStyle::risograph,
                              std::function<void(CrushJointsAudioProcessor&)> setup = {},
                              float inputAmplitude = 0.20f)
        {
            CrushJointsAudioProcessor processor;
            processor.setUiStyle(style);

            if (lockParameters)
            {
                processor.setParameterLocked(CrushJointsAudioProcessor::lockableTube, true);
                processor.setParameterLocked(CrushJointsAudioProcessor::lockableRes, true);
            }

            if (masterOff)
            {
                auto* masterOn = processor.getAPVTS().getParameter("master_on");
                masterOn->setValueNotifyingHost(0.0f);
            }

            if (program >= 0)
                processor.setCurrentProgram(program);

            if (setup)
                setup(processor);

            // Feed a short tone so the meters, scope and compressor bars have
            // something to show in the static snapshot.
            processor.prepareToPlay(44100.0, 512);
            juce::MidiBuffer midi;

            for (int block = 0; block < 4; ++block)
            {
                juce::AudioBuffer<float> audio(2, 512);

                for (int i = 0; i < 512; ++i)
                {
                    const auto sample = inputAmplitude * std::sin(
                        juce::MathConstants<float>::twoPi * 220.0f
                        * static_cast<float>(block * 512 + i) / 44100.0f);
                    audio.setSample(0, i, sample);
                    audio.setSample(1, i, sample);
                }

                processor.processBlock(audio, midi);
            }

            std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());

            if (editor == nullptr)
                return;

            editor->setVisible(true);

            for (const auto& size : { std::pair<int, int> { 688, 352 },
                                      std::pair<int, int> { 860, 440 },
                                      std::pair<int, int> { 1290, 660 } })
            {
                editor->setSize(size.first, size.second);

                const auto image = editor->createComponentSnapshot(editor->getLocalBounds(), true, scale);
                const juce::File file("/tmp/crush-editor-" + tag + "-"
                                      + juce::String(size.first) + "x"
                                      + juce::String(size.second) + ".png");
                file.deleteFile();
                auto stream = file.createOutputStream();

                if (stream != nullptr)
                {
                    juce::PNGImageFormat png;
                    png.writeImageToStream(image, *stream);
                    std::cout << "Wrote " << file.getFullPathName() << "\n";
                }
            }
        };

        renderState("default", false);
        renderState("master-off", true);

        // Whole-UI snapshot for the README, with a factory preset and at 2x.
        renderState("preset", false, 13, false);
        renderState("readme", false, 13, false, 2.0f);
        renderState("preset-f", false, 13, false, 1.0f, CrushJoints::UiStyle::duotone);
        renderState("readme-f", false, 13, false, 2.0f, CrushJoints::UiStyle::duotone);

        renderState("yolo-f", false, 13, false, 1.0f, CrushJoints::UiStyle::duotone,
                    [](CrushJointsAudioProcessor& processor)
                    {
                        processor.setYoloRandomizeEnabled(true);
                    });

        renderState("learn-f", false, 13, false, 1.0f, CrushJoints::UiStyle::duotone,
                    [](CrushJointsAudioProcessor& processor)
                    {
                        processor.startMidiLearn("tube");
                    });

        renderState("module-off-f", false, 13, false, 1.0f, CrushJoints::UiStyle::duotone,
                    [](CrushJointsAudioProcessor& processor)
                    {
                        auto* filterOn = processor.getAPVTS().getParameter("lpf_on");
                        filterOn->setValueNotifyingHost(0.0f);
                    });

        renderState("clip-f", false, 13, false, 1.0f, CrushJoints::UiStyle::duotone,
                    {}, 1.2f);
    }

    juce::AudioBuffer<float> renderProcessor(CrushJointsAudioProcessor& processor,
                                             const juce::AudioBuffer<float>& input)
    {
        juce::AudioBuffer<float> output;
        output.makeCopyOf(input);

        constexpr int blockSize = 512;
        juce::MidiBuffer midi;

        for (int offset = 0; offset < output.getNumSamples(); offset += blockSize)
        {
            const int count = juce::jmin(blockSize, output.getNumSamples() - offset);
            juce::AudioBuffer<float> block(output.getNumChannels(), count);

            for (int ch = 0; ch < output.getNumChannels(); ++ch)
                block.copyFrom(ch, 0, output, ch, offset, count);

            processor.processBlock(block, midi);

            for (int ch = 0; ch < output.getNumChannels(); ++ch)
                output.copyFrom(ch, offset, block, ch, 0, count);
        }

        return output;
    }

    float rmsOfBuffer(const juce::AudioBuffer<float>& buffer)
    {
        double sum = 0.0;
        const int count = buffer.getNumSamples() * buffer.getNumChannels();

        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            for (int i = 0; i < buffer.getNumSamples(); ++i)
                sum += static_cast<double>(buffer.getSample(ch, i))
                     * static_cast<double>(buffer.getSample(ch, i));

        return static_cast<float>(std::sqrt(sum / juce::jmax(1, count)));
    }

    void testProcessorDspWiring()
    {
        constexpr double sampleRate = 48000.0;
        constexpr int numSamples = 96000;
        constexpr float inputAmplitude = 0.1f;
        constexpr float toneFrequency = 1000.0f;

        juce::AudioBuffer<float> input(2, numSamples);
        juce::AudioBuffer<float> lowInput(2, numSamples);

        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < numSamples; ++i)
            {
                input.setSample(ch, i,
                                inputAmplitude * std::sin(2.0f * juce::MathConstants<float>::pi
                                                          * toneFrequency
                                                          * static_cast<float>(i)
                                                          / static_cast<float>(sampleRate)));

                lowInput.setSample(ch, i,
                                   inputAmplitude * std::sin(2.0f * juce::MathConstants<float>::pi
                                                             * 80.0f
                                                             * static_cast<float>(i)
                                                             / static_cast<float>(sampleRate)));
            }

        // Filter resonance: a tone at the cutoff should get louder with Q.
        {
            CrushJointsAudioProcessor processor;
            processor.prepareToPlay(sampleRate, 512);

            setValue(processor, "tube_on", 0.0f);
            setValue(processor, "lpf_on", 1.0f);
            setValue(processor, "cutoff", toneFrequency);
            setValue(processor, "comp_on", 0.0f);
            setValue(processor, "master_on", 1.0f);
            setValue(processor, "mix", 1.0f);
            setValue(processor, "volume", 0.0f);

            setValue(processor, "res", 0.0f);
            const auto flat = renderProcessor(processor, input);

            setValue(processor, "res", 1.0f);
            const auto resonant = renderProcessor(processor, input);

            // Look at the settled second half to avoid the filter's start-up.
            juce::AudioBuffer<float> flatTail(2, numSamples / 2);
            juce::AudioBuffer<float> resonantTail(2, numSamples / 2);
            for (int ch = 0; ch < 2; ++ch)
            {
                flatTail.copyFrom(ch, 0, flat, ch, numSamples / 2, numSamples / 2);
                resonantTail.copyFrom(ch, 0, resonant, ch, numSamples / 2, numSamples / 2);
            }

            const auto flatRms = rmsOfBuffer(flatTail);
            const auto resonantRms = rmsOfBuffer(resonantTail);

            std::cout << "Filter RMS: flat=" << flatRms << " resonant=" << resonantRms << "\n";
            check(resonantRms > flatRms * 1.5f, "filter resonance clearly boosts the cutoff");
        }

        // Compressor amount and Phat must change the output.
        {
            CrushJointsAudioProcessor processor;
            processor.prepareToPlay(sampleRate, 512);

            setValue(processor, "tube_on", 0.0f);
            setValue(processor, "lpf_on", 0.0f);
            setValue(processor, "comp_on", 1.0f);
            setValue(processor, "master_on", 1.0f);
            setValue(processor, "mix", 1.0f);
            setValue(processor, "volume", 0.0f);
            setValue(processor, "phat", 0.0f);

            setValue(processor, "amount", 0.0f);
            const auto uncompressed = renderProcessor(processor, input);

            setValue(processor, "amount", 1.0f);
            const auto compressed = renderProcessor(processor, input);

            const auto uncompressedRms = rmsOfBuffer(uncompressed);
            const auto compressedRms = rmsOfBuffer(compressed);

            std::cout << "Compressor RMS: off=" << uncompressedRms
                      << " on=" << compressedRms << "\n";
            check(std::abs(compressedRms - uncompressedRms) > 0.01f,
                  "compressor amount changes the output");

            const auto compressedLow = renderProcessor(processor, lowInput);
            setValue(processor, "phat", 1.0f);
            const auto phatLow = renderProcessor(processor, lowInput);
            check(std::abs(rmsOfBuffer(phatLow) - rmsOfBuffer(compressedLow)) > 0.001f,
                  "phat mode changes the low-frequency output");

            // Phat is independent of Amount.
            setValue(processor, "amount", 0.0f);
            setValue(processor, "phat", 0.0f);
            const auto amountZeroNoPhat = renderProcessor(processor, lowInput);
            setValue(processor, "phat", 1.0f);
            const auto amountZeroPhat = renderProcessor(processor, lowInput);
            check(std::abs(rmsOfBuffer(amountZeroPhat) - rmsOfBuffer(amountZeroNoPhat)) > 0.0005f,
                  "phat mode is audible at Amount 0");

        }
    }

    void testMeters()
    {
        constexpr double sampleRate = 44100.0;
        static constexpr int numSamples = 4410; // static: MSVC wants a capture otherwise

        CrushJointsAudioProcessor processor;
        processor.prepareToPlay(sampleRate, 512);

        setValue(processor, "tube_on", 0.0f);
        setValue(processor, "comp_on", 0.0f);
        setValue(processor, "lpf_on", 0.0f);
        setValue(processor, "master_on", 1.0f);
        setValue(processor, "volume", 0.0f);
        setValue(processor, "mix", 1.0f);

        auto makeInput = [](float amplitude)
        {
            juce::AudioBuffer<float> buffer(2, numSamples);
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < numSamples; ++i)
                    buffer.setSample(ch, i, amplitude * std::sin(
                        2.0f * juce::MathConstants<float>::pi * 440.0f
                        * static_cast<float>(i) / 44100.0f));
            return buffer;
        };

        renderProcessor(processor, makeInput(0.5f));

        auto input = processor.getInputLevels();
        auto output = processor.getOutputLevels();
        check(input.peak > 0.4f && ! input.clipped, "input meter reports the input peak");
        check(output.peak > 0.4f && ! output.clipped, "output meter reports the output peak");

        renderProcessor(processor, makeInput(2.0f));

        input = processor.getInputLevels();
        output = processor.getOutputLevels();
        check(input.clipped, "input clip indicator latches");
        check(output.clipped, "output clip indicator latches");

        processor.clearClipIndicators();
        check(! processor.getInputLevels().clipped && ! processor.getOutputLevels().clipped,
              "clip indicators clear");
    }

    void testGainStaging()
    {
        constexpr double sampleRate = 44100.0;
        constexpr int numSamples = 44100;

        CrushJointsAudioProcessor processor;
        processor.prepareToPlay(sampleRate, 512);

        setValue(processor, "tube_on", 0.0f);
        setValue(processor, "comp_on", 0.0f);
        setValue(processor, "lpf_on", 0.0f);
        setValue(processor, "master_on", 1.0f);
        setValue(processor, "volume", 0.0f);
        setValue(processor, "mix", 1.0f);
        setValue(processor, "gain_match", 0.0f);
        setValue(processor, "input_trim", 0.0f);

        juce::AudioBuffer<float> input(2, numSamples);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < numSamples; ++i)
                input.setSample(ch, i, 0.1f * std::sin(
                    2.0f * juce::MathConstants<float>::pi * 440.0f
                    * static_cast<float>(i) / 44100.0f));

        const auto baseRms = rmsOfBuffer(renderProcessor(processor, input));

        setValue(processor, "input_trim", 12.0f);
        const auto boostedRms = rmsOfBuffer(renderProcessor(processor, input));
        check(boostedRms > baseRms * 3.5f, "input gain boosts the signal");

        setValue(processor, "gain_match", 1.0f);
        renderProcessor(processor, input); // let the detector settle
        const auto matchedRms = rmsOfBuffer(renderProcessor(processor, input));
        checkClose(matchedRms, baseRms, baseRms * 0.10f,
                   "gain match holds the raw input level");

        // Silence must not reset the correction and cause a level spike when
        // audio returns.
        juce::AudioBuffer<float> silence(2, numSamples);
        silence.clear();
        renderProcessor(processor, silence);
        renderProcessor(processor, silence);
        const auto afterSilenceRms = rmsOfBuffer(renderProcessor(processor, input));
        checkClose(afterSilenceRms, baseRms, baseRms * 0.15f,
                   "gain match holds through silence");

        // With matching on, input gain is a drive control: the output stays at
        // the raw input level.
        setValue(processor, "mix", 0.0f);
        const auto dryAtMatch = rmsOfBuffer(renderProcessor(processor, input));
        checkClose(dryAtMatch, baseRms, baseRms * 0.10f,
                   "gain match controls the dry side too");
        setValue(processor, "mix", 1.0f);

        // Gain Match owns the output level, so Master Volume is ignored.
        setValue(processor, "volume", -60.0f);
        renderProcessor(processor, input);
        const auto matchWithVolumeDown = rmsOfBuffer(renderProcessor(processor, input));
        checkClose(matchWithVolumeDown, baseRms, baseRms * 0.10f,
                   "Master Volume is ignored while Gain Match is on");
        setValue(processor, "volume", 0.0f);

        setValue(processor, "gain_match", 0.0f);
        renderProcessor(processor, input);
        setValue(processor, "input_trim", 0.0f);
        renderProcessor(processor, input);
        const auto restoredRms = rmsOfBuffer(renderProcessor(processor, input));
        checkClose(restoredRms, baseRms, baseRms * 0.05f,
                   "gain match releases back to unity");

        // Master off bypasses at the start, before trim or matching.
        setValue(processor, "input_trim", 24.0f);
        setValue(processor, "gain_match", 1.0f);
        setValue(processor, "master_on", 0.0f);
        const auto bypassedRms = rmsOfBuffer(renderProcessor(processor, input));
        checkClose(bypassedRms, baseRms, baseRms * 0.01f,
                   "Master off bypasses the whole chain");
        setValue(processor, "master_on", 1.0f);
        setValue(processor, "input_trim", 0.0f);
        setValue(processor, "gain_match", 0.0f);
        renderProcessor(processor, input);

        setValue(processor, "input_trim", 6.0f);
        setValue(processor, "gain_match", 1.0f);
        juce::MemoryBlock state;
        processor.getStateInformation(state);

        setValue(processor, "input_trim", 0.0f);
        setValue(processor, "gain_match", 0.0f);
        processor.setStateInformation(state.getData(), static_cast<int>(state.getSize()));

        checkClose(getValue(processor, "input_trim"), 6.0f, 1.0e-4f,
                   "input trim survives state restore");
        checkClose(getValue(processor, "gain_match"), 1.0f, 0.0f,
                   "gain match survives state restore");
    }

    void testMidiLearn()
    {
        CrushJointsAudioProcessor processor;
        processor.prepareToPlay(44100.0, 512);

        processor.startMidiLearn("tube");
        check(processor.getMidiLearnTarget() >= 0, "MIDI learn arms a parameter");

        juce::AudioBuffer<float> audio(2, 512);
        audio.clear();
        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::controllerEvent(1, 74, 127), 0);
        processor.processBlock(audio, midi);

        check(processor.getMidiCCForParameter("tube") == 74, "MIDI CC is mapped to the knob");
        check(processor.getMidiLearnTarget() == -1, "MIDI learn disarms after a CC");

        processor.setKnobDragMode(1);
        juce::MemoryBlock state;
        processor.getStateInformation(state);

        processor.clearAllMidiMappings();
        processor.setKnobDragMode(0);
        check(processor.getMidiCCForParameter("tube") == -1, "MIDI mappings clear");

        processor.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
        check(processor.getMidiCCForParameter("tube") == 74, "MIDI mapping survives state restore");
        check(processor.getKnobDragMode() == 1, "knob drag mode survives state restore");
    }

    // The original runs Mech -> Filter -> Tube -> Compressor (docs/MEASUREMENTS.md
    // section 7). The processor must match that chain built by hand.
    void testMixRampContinuity()
    {
        // Mix jumps into and out of fully wet must ramp, not step (BUGS.md M6).
        constexpr double sampleRate = 44100.0;
        constexpr int blockSize = 512;
        constexpr float dryLevel = 0.25f;

        CrushJointsAudioProcessor processor;
        processor.prepareToPlay(sampleRate, blockSize);

        setValue(processor, "tube_on", 1.0f);
        setValue(processor, "tube", 1.0f);
        setValue(processor, "mech", 0.0f);
        setValue(processor, "lpf_on", 0.0f);
        setValue(processor, "comp_on", 0.0f);
        setValue(processor, "gain_match", 0.0f);
        setValue(processor, "input_trim", 0.0f);
        setValue(processor, "volume", 0.0f);
        setValue(processor, "master_on", 1.0f);
        setValue(processor, "mix", 0.3f);

        juce::MidiBuffer midi;
        float previous = 0.0f;
        float maxStep = 0.0f;
        bool havePrevious = false;

        auto runBlocks = [&](int count)
        {
            for (int b = 0; b < count; ++b)
            {
                juce::AudioBuffer<float> block(2, blockSize);

                for (int ch = 0; ch < 2; ++ch)
                    juce::FloatVectorOperations::fill(block.getWritePointer(ch), dryLevel, blockSize);

                processor.processBlock(block, midi);

                for (int i = 0; i < blockSize; ++i)
                {
                    const float sample = block.getSample(0, i);

                    if (havePrevious)
                        maxStep = juce::jmax(maxStep, std::abs(sample - previous));

                    previous = sample;
                    havePrevious = true;
                }
            }
        };

        runBlocks(4);
        const float partlyWet = previous;

        // Settle fully wet to learn the wet level, on a separate instance so
        // the instance under test keeps its ramp history.
        float wetLevel = 0.0f;
        {
            CrushJointsAudioProcessor reference;
            reference.prepareToPlay(sampleRate, blockSize);
            setValue(reference, "tube_on", 1.0f);
            setValue(reference, "tube", 1.0f);
            setValue(reference, "lpf_on", 0.0f);
            setValue(reference, "comp_on", 0.0f);
            setValue(reference, "mix", 1.0f);

            juce::AudioBuffer<float> block(2, blockSize);
            for (int ch = 0; ch < 2; ++ch)
                juce::FloatVectorOperations::fill(block.getWritePointer(ch), dryLevel, blockSize);

            reference.processBlock(block, midi);
            wetLevel = block.getSample(0, blockSize - 1);
        }

        check(std::abs(wetLevel - dryLevel) > 0.1f, "mix ramp test needs wet != dry");

        maxStep = 0.0f;
        setValue(processor, "mix", 1.0f);
        runBlocks(4);

        // 10 ms linear ramp at 44.1 kHz: about 441 steps for the 0.7 change.
        const float rampStep = std::abs(wetLevel - dryLevel) * 0.7f / 400.0f;
        check(maxStep <= rampStep * 1.5f,
              "mix 0.3 -> 1.0 ramps instead of stepping (max step "
                  + juce::String(maxStep) + ", jump " + juce::String(std::abs(wetLevel - partlyWet)) + ")");
        checkClose(previous, wetLevel, 1.0e-4f, "mix 1.0 settles fully wet");

        // Back below fully wet: the ramp must start from fully wet, not from a
        // stale smoother value.
        maxStep = 0.0f;
        setValue(processor, "mix", 0.5f);
        runBlocks(4);
        check(maxStep <= rampStep * 1.5f,
              "mix 1.0 -> 0.5 ramps from fully wet (max step " + juce::String(maxStep) + ")");
        checkClose(previous, 0.5f * wetLevel + 0.5f * dryLevel, 1.0e-3f, "mix 0.5 settles half wet");
    }

    void testSignalChainOrder()
    {
        constexpr double sampleRate = 44100.0;
        constexpr int numSamples = 44100;
        constexpr int blockSize = 512;

        juce::AudioBuffer<float> input(2, numSamples);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < numSamples; ++i)
            {
                const float t = static_cast<float>(i) / static_cast<float>(sampleRate);
                input.setSample(ch, i, 0.2f * std::sin(2.0f * juce::MathConstants<float>::pi * 200.0f * t)
                                           + 0.2f * std::sin(2.0f * juce::MathConstants<float>::pi * 3000.0f * t));
            }

        CrushJointsAudioProcessor processor;
        processor.prepareToPlay(sampleRate, blockSize);
        setValue(processor, "tube", 0.6f);
        setValue(processor, "mech", 0.4f);
        setValue(processor, "tube_on", 1.0f);
        setValue(processor, "cutoff", 1278.0f);
        setValue(processor, "res", 0.6f);
        setValue(processor, "lpf_on", 1.0f);
        setValue(processor, "comp_on", 0.0f);
        setValue(processor, "mix", 1.0f);
        setValue(processor, "volume", -6.0f);
        setValue(processor, "master_on", 1.0f);

        const auto actual = renderProcessor(processor, input);

        CrushJoints::Distortion distortion;
        CrushJoints::LadderFilter filter;
        CrushJoints::Master master;
        distortion.prepareToPlay(sampleRate);
        filter.prepareToPlay(sampleRate, blockSize, 2);
        master.prepareToPlay(sampleRate, blockSize, 2);
        distortion.setTubeAmount(0.6f);
        distortion.setMechAmount(0.4f);
        distortion.setTubeOn(true);
        filter.setCutoff(1278.0f);
        filter.setResonance(0.6f);
        filter.setFilterOn(true);
        master.setVolume(-6.0f);
        master.setMix(1.0f);
        master.setMasterOn(true);

        float maxDifference = 0.0f;

        for (int offset = 0; offset < numSamples; offset += blockSize)
        {
            const int count = juce::jmin(blockSize, numSamples - offset);
            juce::AudioBuffer<float> block(2, count);

            for (int ch = 0; ch < 2; ++ch)
                block.copyFrom(ch, 0, input, ch, offset, count);

            distortion.processMech(block);
            filter.processBlock(block);
            distortion.processTube(block);
            master.processBlock(block, nullptr);

            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < count; ++i)
                    maxDifference = juce::jmax(maxDifference,
                                               std::abs(block.getSample(ch, i) - actual.getSample(ch, offset + i)));
        }

        checkClose(maxDifference, 0.0f, 1.0e-5f, "processor chain is Mech -> Filter -> Tube");
    }

    void testCustomChainOrder()
    {
        constexpr double sampleRate = 44100.0;
        constexpr int numSamples = 44100;
        constexpr int blockSize = 512;

        juce::AudioBuffer<float> input(2, numSamples);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < numSamples; ++i)
            {
                const float t = static_cast<float>(i) / static_cast<float>(sampleRate);
                input.setSample(ch, i, 0.2f * std::sin(2.0f * juce::MathConstants<float>::pi * 200.0f * t)
                                           + 0.2f * std::sin(2.0f * juce::MathConstants<float>::pi * 3000.0f * t));
            }

        CrushJointsAudioProcessor processor;
        processor.prepareToPlay(sampleRate, blockSize);
        setValue(processor, "tube", 0.7f);
        setValue(processor, "mech", 0.5f);
        setValue(processor, "tube_on", 1.0f);
        setValue(processor, "cutoff", 1200.0f);
        setValue(processor, "res", 0.5f);
        setValue(processor, "lpf_on", 1.0f);
        setValue(processor, "amount", 0.6f);
        setValue(processor, "comp_on", 1.0f);
        setValue(processor, "mix", 1.0f);
        setValue(processor, "volume", 0.0f);
        setValue(processor, "master_on", 1.0f);

        const CrushJoints::ChainOrder custom {
            CrushJoints::Stage::compressor,
            CrushJoints::Stage::tube,
            CrushJoints::Stage::filter,
            CrushJoints::Stage::mech
        };

        processor.setChainOrder(custom);
        check(processor.getChainOrder() == custom, "custom chain order is stored");

        const auto actual = renderProcessor(processor, input);

        CrushJoints::Distortion distortion;
        CrushJoints::LadderFilter filter;
        CrushJoints::Compressor compressor;
        CrushJoints::Master master;
        distortion.prepareToPlay(sampleRate);
        filter.prepareToPlay(sampleRate, blockSize, 2);
        compressor.prepareToPlay(sampleRate, blockSize, 2);
        master.prepareToPlay(sampleRate, blockSize, 2);
        distortion.setTubeAmount(0.7f);
        distortion.setMechAmount(0.5f);
        distortion.setTubeOn(true);
        filter.setCutoff(1200.0f);
        filter.setResonance(0.5f);
        filter.setFilterOn(true);
        compressor.setAmount(0.6f);
        compressor.setPhatMode(false);
        compressor.setCompressorOn(true);
        compressor.reset();
        master.setVolume(0.0f);
        master.setMix(1.0f);
        master.setMasterOn(true);

        float maxDifference = 0.0f;

        for (int offset = 0; offset < numSamples; offset += blockSize)
        {
            const int count = juce::jmin(blockSize, numSamples - offset);
            juce::AudioBuffer<float> block(2, count);

            for (int ch = 0; ch < 2; ++ch)
                block.copyFrom(ch, 0, input, ch, offset, count);

            for (const auto stage : custom)
            {
                switch (stage)
                {
                    case CrushJoints::Stage::mech:       distortion.processMech(block); break;
                    case CrushJoints::Stage::filter:     filter.processBlock(block); break;
                    case CrushJoints::Stage::tube:       distortion.processTube(block); break;
                    case CrushJoints::Stage::compressor: compressor.processBlock(block); break;
                }
            }

            master.processBlock(block, nullptr);

            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < count; ++i)
                    maxDifference = juce::jmax(maxDifference,
                                               std::abs(block.getSample(ch, i) - actual.getSample(ch, offset + i)));
        }

        checkClose(maxDifference, 0.0f, 1.0e-5f, "processor follows a custom stage order");

        const auto before = processor.getChainOrder();
        processor.setChainOrder({ CrushJoints::Stage::mech, CrushJoints::Stage::mech,
                                  CrushJoints::Stage::tube, CrushJoints::Stage::compressor });
        check(processor.getChainOrder() == before, "invalid chain order is rejected");
    }

    void testLegacyPresets()
    {
        CrushJointsAudioProcessor processor;

        check(processor.getNumFactoryPresets() == 32, "32 factory presets exposed");
        check(processor.getPresetCategory(12) == CrushJoints::PresetCategory::legacy,
              "Annihilate is legacy");
        check(processor.getPresetCategory(31) == CrushJoints::PresetCategory::legacy,
              "Turn it to 11 is legacy");

        processor.setCurrentProgram(12); // Annihilate
        check(processor.getCurrentProgram() == 12, "Annihilate program index");
        check(processor.getProgramName(12) == "Annihilate", "Annihilate program name");
        checkClose(getValue(processor, "tube"), 0.34f, 1.0e-4f, "Annihilate tube");
        checkClose(getValue(processor, "mech"), 0.0f, 1.0e-4f, "Annihilate mech");
        checkClose(getValue(processor, "lpf_on"), 0.0f, 0.0f, "Annihilate filter off");
        checkClose(getValue(processor, "phat"), 1.0f, 0.0f, "Annihilate Phat on");
        checkClose(getValue(processor, "amount"), 0.91f, 1.0e-4f, "Annihilate amount");

        processor.setCurrentProgram(13); // American Crunch
        checkClose(getValue(processor, "tube"), 1.0f, 1.0e-4f, "American Crunch tube");
        checkClose(getValue(processor, "mech"), 0.28f, 1.0e-4f, "American Crunch mech");
        checkClose(getValue(processor, "mix"), 1.0f, 1.0e-4f, "American Crunch 100% wet");

        processor.setCurrentProgram(31); // Turn it to 11
        check(processor.getProgramName(31) == "Turn it to 11", "Turn it to 11 name");
        checkClose(getValue(processor, "tube"), 1.0f, 1.0e-4f, "Turn it to 11 tube");
        checkClose(getValue(processor, "mech"), 1.0f, 1.0e-4f, "Turn it to 11 mech");
        checkClose(getValue(processor, "phat"), 1.0f, 0.0f, "Turn it to 11 Phat on");
    }

    void testMonoStereoLayouts()
    {
        const auto makeLayout = [](const juce::AudioChannelSet& input,
                                   const juce::AudioChannelSet& output)
        {
            juce::AudioProcessor::BusesLayout layout;
            layout.inputBuses.add(input);
            layout.outputBuses.add(output);
            return layout;
        };

        {
            CrushJointsAudioProcessor processor;
            const auto layout = makeLayout(juce::AudioChannelSet::mono(),
                                           juce::AudioChannelSet::mono());
            check(processor.setBusesLayout(layout), "mono in / mono out accepted");
            check(processor.getTotalNumInputChannels() == 1, "mono input channel count");
            check(processor.getTotalNumOutputChannels() == 1, "mono output channel count");

            processor.prepareToPlay(48000.0, 512);
            juce::AudioBuffer<float> buffer(1, 512);
            auto* data = buffer.getWritePointer(0);

            for (int i = 0; i < buffer.getNumSamples(); ++i)
                data[i] = 0.25f * std::sin(0.031f * static_cast<float>(i));

            const auto inputRms = rmsOfBuffer(buffer);
            juce::MidiBuffer midi;
            processor.processBlock(buffer, midi);

            check(std::isfinite(buffer.getSample(0, 0)), "mono output is finite");
            check(rmsOfBuffer(buffer) > inputRms * 0.1f, "mono output carries signal");
        }

        {
            CrushJointsAudioProcessor processor;
            const auto layout = makeLayout(juce::AudioChannelSet::mono(),
                                           juce::AudioChannelSet::stereo());
            check(processor.setBusesLayout(layout), "mono in / stereo out accepted");
            check(processor.getTotalNumInputChannels() == 1, "mono-to-stereo input count");
            check(processor.getTotalNumOutputChannels() == 2, "mono-to-stereo output count");

            processor.prepareToPlay(48000.0, 512);
            juce::AudioBuffer<float> buffer(2, 512);
            auto* left = buffer.getWritePointer(0);
            auto* right = buffer.getWritePointer(1);

            for (int i = 0; i < buffer.getNumSamples(); ++i)
            {
                left[i] = 0.25f * std::sin(0.031f * static_cast<float>(i));
                right[i] = 0.0f;
            }

            juce::MidiBuffer midi;
            processor.processBlock(buffer, midi);

            check(std::isfinite(buffer.getSample(0, 0)), "mono-to-stereo left is finite");
            check(std::isfinite(buffer.getSample(1, 0)), "mono-to-stereo right is finite");
            check(rmsOfBuffer(buffer) > 0.0001f, "mono-to-stereo output carries signal");

            for (int i = 0; i < buffer.getNumSamples(); ++i)
                checkClose(buffer.getSample(0, i), buffer.getSample(1, i), 1.0e-6f,
                           "mono-to-stereo is centred");
        }

        {
            CrushJointsAudioProcessor processor;
            const auto layout = makeLayout(juce::AudioChannelSet::stereo(),
                                           juce::AudioChannelSet::stereo());
            check(processor.setBusesLayout(layout), "stereo in / stereo out accepted");

            processor.prepareToPlay(48000.0, 512);
            juce::AudioBuffer<float> buffer(2, 512);

            for (int i = 0; i < buffer.getNumSamples(); ++i)
            {
                buffer.setSample(0, i, 0.25f * std::sin(0.031f * static_cast<float>(i)));
                buffer.setSample(1, i, 0.10f * std::sin(0.017f * static_cast<float>(i)));
            }

            juce::MidiBuffer midi;
            processor.processBlock(buffer, midi);

            check(std::isfinite(buffer.getSample(0, 10)), "stereo left is finite");
            check(std::isfinite(buffer.getSample(1, 10)), "stereo right is finite");
            check(std::abs(buffer.getSample(0, 10) - buffer.getSample(1, 10)) > 1.0e-4f,
                  "stereo channels remain independent");
        }

        CrushJointsAudioProcessor processor;
        check(! processor.isBusesLayoutSupported(
                  makeLayout(juce::AudioChannelSet::stereo(),
                             juce::AudioChannelSet::mono())),
              "stereo in / mono out is rejected");
    }

    void testParameterLocksAndRandomize()
    {
        CrushJointsAudioProcessor processor;

        for (int i = 0; i < CrushJointsAudioProcessor::numLockableParameters; ++i)
        {
            check(! processor.isParameterLocked(i), "locks start disabled");
            processor.setParameterLocked(i, true);
        }

        setValue(processor, "tube", 0.42f);
        setValue(processor, "mech", 0.17f);
        setValue(processor, "cutoff", 5000.0f);
        setValue(processor, "res", 0.3f);
        setValue(processor, "amount", 0.6f);
        setValue(processor, "volume", -3.0f);
        setValue(processor, "mix", 0.8f);
        setValue(processor, "tube_on", 1.0f);
        setValue(processor, "lpf_on", 0.0f);
        setValue(processor, "phat", 0.0f);
        setValue(processor, "comp_on", 1.0f);
        setValue(processor, "master_on", 1.0f);

        const float expectedTube = getValue(processor, "tube");
        const float expectedMech = getValue(processor, "mech");
        const float expectedCutoff = getValue(processor, "cutoff");
        const float expectedRes = getValue(processor, "res");
        const float expectedAmount = getValue(processor, "amount");
        const float expectedVolume = getValue(processor, "volume");
        const float expectedMix = getValue(processor, "mix");

        for (int i = 0; i < 20; ++i)
            processor.randomizeUnlockedParameters();

        checkClose(getValue(processor, "tube"), expectedTube, 1.0e-6f, "locked tube is untouched");
        checkClose(getValue(processor, "mech"), expectedMech, 1.0e-6f, "locked mech is untouched");
        checkClose(getValue(processor, "cutoff"), expectedCutoff, 1.0e-3f, "locked cutoff is untouched");
        checkClose(getValue(processor, "res"), expectedRes, 1.0e-6f, "locked res is untouched");
        checkClose(getValue(processor, "amount"), expectedAmount, 1.0e-6f, "locked amount is untouched");
        checkClose(getValue(processor, "volume"), expectedVolume, 1.0e-3f, "locked volume is untouched");
        checkClose(getValue(processor, "mix"), expectedMix, 1.0e-6f, "locked mix is untouched");

        // On/off switches are never randomised, even when unlocked.
        checkClose(getValue(processor, "tube_on"), 1.0f, 0.0f, "tube_on is not randomised");
        checkClose(getValue(processor, "lpf_on"), 0.0f, 0.0f, "lpf_on is not randomised");
        checkClose(getValue(processor, "phat"), 0.0f, 0.0f, "phat is not randomised");
        checkClose(getValue(processor, "comp_on"), 1.0f, 0.0f, "comp_on is not randomised");
        checkClose(getValue(processor, "master_on"), 1.0f, 0.0f, "master_on is not randomised");

        // Unlocking one continuous parameter lets randomize change it.
        processor.setParameterLocked(CrushJointsAudioProcessor::lockableTube, false);
        bool tubeChanged = false;

        for (int i = 0; i < 50 && ! tubeChanged; ++i)
        {
            processor.randomizeUnlockedParameters();
            tubeChanged = std::abs(getValue(processor, "tube") - expectedTube) > 1.0e-5f;
        }

        check(tubeChanged, "unlocked tube is randomised");

        // Lock state survives a plugin-state round-trip.
        processor.setParameterLocked(CrushJointsAudioProcessor::lockableMech, true);
        processor.setParameterLocked(CrushJointsAudioProcessor::lockableCutoff, false);

        juce::MemoryBlock state;
        processor.getStateInformation(state);
        processor.setParameterLocked(CrushJointsAudioProcessor::lockableMech, false);

        processor.setStateInformation(state.getData(), static_cast<int>(state.getSize()));

        check(processor.isParameterLocked(CrushJointsAudioProcessor::lockableMech),
              "locked state survives state restore");
        check(! processor.isParameterLocked(CrushJointsAudioProcessor::lockableCutoff),
              "unlocked state survives state restore");

        // Safe randomize keeps every value inside its musical range and avoids
        // the harshest combinations.
        for (int i = 0; i < CrushJointsAudioProcessor::numLockableParameters; ++i)
            processor.setParameterLocked(i, false);

        const auto normalised = [&processor](const char* id)
        {
            return getParam(processor, id)->getValue();
        };

        for (int i = 0; i < 200; ++i)
        {
            processor.randomizeUnlockedParameters();

            const float tube = getValue(processor, "tube");
            const float mech = getValue(processor, "mech");
            const float cutoff = normalised("cutoff");
            const float res = getValue(processor, "res");
            const float amount = getValue(processor, "amount");
            const float volume = getValue(processor, "volume");
            const float mix = getValue(processor, "mix");

            check(tube <= 0.75f + 1.0e-4f, "safe tube range");
            check(mech <= 0.75f + 1.0e-4f, "safe mech range");
            check(tube + mech <= 1.0f + 1.0e-4f, "safe combined drive");
            check(cutoff >= 0.20f - 1.0e-4f && cutoff <= 0.95f + 1.0e-4f,
                  "safe cutoff range");
            check(res <= 0.60f + 1.0e-4f, "safe resonance range");

            if (cutoff < 0.40f - 1.0e-4f)
                check(res <= 0.35f + 1.0e-4f, "safe resonance at low cutoff");

            check(amount >= 0.05f - 1.0e-4f && amount <= 0.75f + 1.0e-4f,
                  "safe amount range");

            if (tube + mech > 0.80f + 1.0e-4f)
                check(amount <= 0.60f + 1.0e-4f, "safe amount at high drive");

            check(mix >= 0.50f - 1.0e-4f, "safe mix range");
            check(volume >= -6.0f - 1.0e-3f && volume <= 0.0f + 1.0e-3f,
                  "safe volume range");
        }

        // YOLO mode is opt-in and restores the original full ranges.
        check(! processor.isYoloRandomizeEnabled(), "YOLO mode defaults off");
        processor.setYoloRandomizeEnabled(true);
        check(processor.isYoloRandomizeEnabled(), "YOLO mode can be enabled");

        bool sawFullRange = false;

        for (int i = 0; i < 200 && ! sawFullRange; ++i)
        {
            processor.randomizeUnlockedParameters();
            sawFullRange = getValue(processor, "tube") > 0.80f
                           || normalised("cutoff") < 0.20f
                           || getValue(processor, "volume") > 0.0f;
        }

        check(sawFullRange, "YOLO mode uses the unconstrained ranges");

        processor.setParameterLocked(CrushJointsAudioProcessor::lockableMix, true);
        const float lockedMix = getValue(processor, "mix");

        for (int i = 0; i < 20; ++i)
            processor.randomizeUnlockedParameters();

        checkClose(getValue(processor, "mix"), lockedMix, 1.0e-6f,
                   "YOLO mode respects locks");
        processor.setParameterLocked(CrushJointsAudioProcessor::lockableMix, false);

        // The mode is a saved preference, not a parameter.
        juce::MemoryBlock yoloState;
        processor.getStateInformation(yoloState);
        processor.setYoloRandomizeEnabled(false);
        processor.setStateInformation(yoloState.getData(),
                                      static_cast<int>(yoloState.getSize()));

        check(processor.isYoloRandomizeEnabled(), "YOLO mode survives state restore");
    }

    void testUiStyleAndActivity()
    {
        CrushJointsAudioProcessor processor;

        check(processor.getUiStyle() == CrushJoints::UiStyle::risograph,
              "UI style defaults to risograph");

        processor.setUiStyle(CrushJoints::UiStyle::duotone);
        check(processor.getUiStyle() == CrushJoints::UiStyle::duotone,
              "UI style can be switched");

        juce::MemoryBlock state;
        processor.getStateInformation(state);
        processor.setUiStyle(CrushJoints::UiStyle::risograph);
        processor.setStateInformation(state.getData(), static_cast<int>(state.getSize()));

        check(processor.getUiStyle() == CrushJoints::UiStyle::duotone,
              "UI style survives state restore");

        // The Style button must switch the processor preference and repaint the
        // editor without touching any parameter.
        {
            CrushJointsAudioProcessor editorProcessor;
            std::unique_ptr<juce::AudioProcessorEditor> editor(editorProcessor.createEditor());
            check(editor != nullptr, "editor can be created for the style test");

            if (editor != nullptr)
            {
                editor->setSize(860, 440);
                auto* styleButton = findComponentByID(*editor, "style");
                check(styleButton != nullptr, "Style button exists");

                if (auto* button = dynamic_cast<juce::Button*>(styleButton))
                {
                    check(editorProcessor.getUiStyle() == CrushJoints::UiStyle::risograph,
                          "editor starts on the risograph skin");

                    button->onClick();
                    check(editorProcessor.getUiStyle() == CrushJoints::UiStyle::duotone,
                          "Style button switches to duotone");

                    button->onClick();
                    check(editorProcessor.getUiStyle() == CrushJoints::UiStyle::risograph,
                          "Style button switches back to risograph");
                }
            }
        }

        // The activity strips read these values: a loud tone must leave both
        // a non-empty scope and a non-zero compressor reduction.
        processor.setUiStyle(CrushJoints::UiStyle::risograph);
        processor.prepareToPlay(48000.0, 512);
        setValue(processor, "amount", 0.8f);
        setValue(processor, "comp_on", 1.0f);

        juce::MidiBuffer midi;

        for (int block = 0; block < 4; ++block)
        {
            juce::AudioBuffer<float> audio(2, 512);

            for (int i = 0; i < 512; ++i)
            {
                const auto sample = 0.5f * std::sin(
                    juce::MathConstants<float>::twoPi * 220.0f
                    * static_cast<float>(block * 512 + i) / 48000.0f);
                audio.setSample(0, i, sample);
                audio.setSample(1, i, sample);
            }

            processor.processBlock(audio, midi);
        }

        check(processor.getCompressorGainReductionDb() < -0.01f,
              "compressor activity reports gain reduction");

        std::array<float, CrushJointsAudioProcessor::kInputScopeSize> scope {};
        processor.copyInputScope(scope);

        float scopePeak = 0.0f;
        for (const auto sample : scope)
            scopePeak = juce::jmax(scopePeak, std::abs(sample));

        check(scopePeak > 0.01f, "input scope receives audio");
    }

    void testCustomPresetFromProcessor()
    {
        const auto tempFile = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                  .getNonexistentChildFile("CrushJointsProcessorPresets", ".xml");

        {
            CrushJointsAudioProcessor processor(tempFile);

            check(processor.getNumFactoryPresets() == 32, "32 factory presets exposed");
            check(! processor.isUserPreset(0), "factory preset is not user-owned");
            check(processor.getPresetCategory(0) == CrushJoints::PresetCategory::defaultPreset,
                  "Default is outside the categories");
            check(processor.getPresetCategory(1) == CrushJoints::PresetCategory::crushClone,
                  "DRM BigBadBeat is in the CrushClone category");
            check(processor.getPresetCategory(12) == CrushJoints::PresetCategory::legacy,
                  "Annihilate is in the legacy category");

            setValue(processor, "tube", 0.55f);
            setValue(processor, "cutoff", 2345.0f);

            const int index = processor.saveUserPreset("Processor Test");
            check(index == 32, "processor saves a user preset at the end of the bank");
            check(processor.getNumPrograms() == 32,
                  "the host program list stays factory-only");
            check(processor.getNumUiPrograms() == 33,
                  "the editor list includes the user preset");
            check(processor.isUserPreset(32), "saved preset is user-owned");
            check(processor.getPresetCategory(32) == CrushJoints::PresetCategory::user,
                  "saved preset is in the user category");
            check(processor.getCurrentUiProgram() == 32,
                  "saved preset becomes the editor current program");
            check(processor.getCurrentProgram() == 0,
                  "the host current program falls back to Default for a user preset");
            check(processor.getProgramName(32) == "Processor Test", "saved preset name");

            // Host program calls cannot select the editor-only user preset.
            processor.setCurrentProgram(3);
            check(processor.getCurrentUiProgram() == 3,
                  "host program selection updates the editor index");
            processor.setCurrentProgram(32);
            check(processor.getCurrentUiProgram() == 3,
                  "host program selection ignores user preset indices");

            processor.selectProgram(32);
            check(processor.getCurrentUiProgram() == 32,
                  "the editor can select the user preset");
            check(processor.getCurrentProgram() == 3,
                  "the host current program stays on the last factory program");

            const auto userTube = getValue(processor, "tube");
            const auto userCutoff = getValue(processor, "cutoff");
            juce::MemoryBlock userState;
            processor.getStateInformation(userState);

            processor.setCurrentProgram(0);
            processor.setStateInformation(userState.getData(),
                                          static_cast<int>(userState.getSize()));

            check(processor.getCurrentUiProgram() == 32,
                  "the editor user selection survives state restore");
            check(processor.getCurrentProgram() == 3,
                  "the host program index survives state restore");
            checkClose(getValue(processor, "tube"), userTube, 1.0e-4f,
                       "user preset parameters survive state restore");
            checkClose(getValue(processor, "cutoff"), userCutoff, 1.0e-3f,
                       "user preset cutoff survives state restore");
            check(processor.getNumPrograms() == 32,
                  "host program count is unaffected by the user bank");

            check(processor.deleteUserPreset(32), "processor deletes a user preset");
            check(processor.getNumPrograms() == 32,
                  "delete leaves the host program count unchanged");
            check(processor.getNumUiPrograms() == 32,
                  "delete restores the editor factory count");
            check(processor.getCurrentUiProgram() == 3 && processor.getCurrentProgram() == 3,
                  "delete selects the last factory program");
            checkClose(getValue(processor, "tube"), userTube, 1.0e-4f,
                       "delete keeps the current sound");
            check(processor.isCurrentPresetEdited(), "the kept sound is marked as edited");
        }

        tempFile.deleteFile();

        // A processor created with the same file should not see the deleted preset.
        {
            CrushJointsAudioProcessor processor(tempFile);
            check(processor.getNumPrograms() == 32, "deleted preset does not reappear");
        }

        tempFile.deleteFile();
    }
    void testSharedPresetLibrary()
    {
        // The current user preset follows its name when other instances
        // change the shared library (BUGS.md M7).
        const auto tempFile = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                  .getNonexistentChildFile("CrushJointsSharedProcessorPresets", ".xml");

        {
            CrushJointsAudioProcessor first(tempFile);
            check(first.saveUserPreset("X") == 32, "first instance saves X");
            check(first.saveUserPreset("Y") == 33, "first instance saves Y");
            check(first.getCurrentUiProgram() == 33, "Y is current");

            CrushJointsAudioProcessor second(tempFile);
            check(second.deleteUserPreset(32), "second instance deletes X");

            first.reloadUserPresets();
            check(first.getNumUiPrograms() == 33, "first instance sees the deletion");
            check(first.getCurrentUiProgram() == 32
                      && first.getProgramName(first.getCurrentUiProgram()) == "Y",
                  "Y stays selected after its index moved");

            check(second.saveUserPreset("Z") == 33, "second instance saves Z");
            check(first.saveUserPreset("W") == 34, "first instance saves W after Z");

            CrushJointsAudioProcessor third(tempFile);
            check(third.getNumUiPrograms() == 35, "Y, Z and W all survive");
        }

        tempFile.deleteFile();
    }

    void testFavouritesFromProcessor()
    {
        const auto tempFile = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                  .getNonexistentChildFile("CrushJointsFavouriteProcessorPresets", ".xml");

        {
            CrushJointsAudioProcessor first(tempFile);
            check(first.saveUserPreset("A") == 32, "first instance saves A");
            check(first.saveUserPreset("B") == 33, "first instance saves B");
            check(first.getCurrentUiProgram() == 33, "B is current");

            CrushJointsAudioProcessor second(tempFile);
            check(second.deleteUserPreset(32), "second instance deletes A");

            // Toggling a favourite re-reads the library, so B moves to 32.
            check(first.setFavouritePreset(3, true), "factory favourite from the processor");
            check(first.getCurrentUiProgram() == 32
                      && first.getProgramName(first.getCurrentUiProgram()) == "B",
                  "current user preset follows its name after a favourite write");

            check(first.setFavouritePreset(32, true), "user favourite from the processor");
            const auto favourites = second.getFavouritePresets();
            check(favourites.empty(), "other instance shows favourites only after reload");
            second.reloadUserPresets();
            check(second.getFavouritePresets().size() == 2 && second.isFavouritePreset(32),
                  "favourites are shared between instances");

            const auto exportFile = tempFile.getSiblingFile("CrushJointsProcessorExport.xml");
            check(first.exportUserPresets(exportFile), "processor exports user presets");
            check(second.deleteUserPreset(32), "second instance deletes B");
            const auto result = first.importUserPresets(exportFile);
            check(result.ok && result.added == 1 && first.getNumUiPrograms() == 33,
                  "processor imports the exported preset");
            exportFile.deleteFile();
        }

        tempFile.deleteFile();
    }

    void testPresetBrowser()
    {
        using CrushJoints::PresetCategory;

        std::vector<CrushJoints::PresetBrowserEntry> entries {
            { 0, "Default", PresetCategory::defaultPreset, false },
            { 1, "Crunchy Drums", PresetCategory::crushClone, false },
            { 12, "Annihilate", PresetCategory::legacy, true },
            { 13, "American Crunch", PresetCategory::legacy, false },
            { 32, "My Crunch", PresetCategory::user, true },
        };

        CrushJoints::PresetBrowser browser;
        browser.setEntries(entries, { 32, 12 }, 13);

        check(browser.getNumBanks() == 5, "browser lists Favourites, Default and three banks");
        check(browser.getShownBank() == 2, "browser opens the current preset's bank");
        check(browser.getNumVisibleResults() == 2, "Legacy bank shows its presets");

        browser.showBank(0);
        check(browser.getNumVisibleResults() == 2 && browser.getVisibleResultIndex(0) == 32
                  && browser.getVisibleResultIndex(1) == 12,
              "Favourites bank keeps the favourite order");

        browser.showBank(4);
        check(browser.getNumVisibleResults() == 1 && browser.getVisibleResultIndex(0) == 32,
              "User bank shows user presets");

        browser.setSearchText("crunch");
        check(browser.getNumVisibleResults() == 3, "search spans every bank");

        browser.setSearchText("crunch user");
        check(browser.getNumVisibleResults() == 1 && browser.getVisibleResultIndex(0) == 32,
              "search matches bank names");

        browser.setSearchText("zzz");
        check(browser.getNumVisibleResults() == 0, "search can match nothing");

        browser.setSearchText("");
        check(browser.getShownBank() == 4 && browser.getNumVisibleResults() == 1,
              "clearing the search returns to the bank");

        int chosen = -1;
        browser.onChoose = [&chosen](int index) { chosen = index; };
        browser.setSearchText("anni");
        check(browser.getVisibleResultIndex(0) == 12 && chosen == -1,
              "searching does not load a preset");

        entries[2].favourite = false;
        browser.setEntries(entries, { 32 }, 13);
        browser.setSearchText("");
        browser.showBank(0);
        check(browser.getNumVisibleResults() == 1, "refreshed entries update the Favourites bank");
    }

    //==========================================================================
    // Real-time behaviour around bypass, resets, block sizes and MIDI.
    using Generator = std::function<float(int)>;

    /** Runs a mono generator through the processor and returns the left (or
        chosen) channel. */
    std::vector<float> stream(CrushJointsAudioProcessor& processor, int numSamples, int blockSize,
                              const Generator& generate, int channel = 0,
                              bool hostBypass = false)
    {
        std::vector<float> output;
        output.reserve(static_cast<size_t>(numSamples));
        juce::MidiBuffer midi;

        for (int start = 0; start < numSamples; start += blockSize)
        {
            const int length = juce::jmin(blockSize, numSamples - start);
            juce::AudioBuffer<float> block(2, length);
            block.clear();

            for (int ch = 0; ch < processor.getTotalNumInputChannels(); ++ch)
                for (int i = 0; i < length; ++i)
                    block.setSample(ch, i, generate(start + i));

            if (hostBypass)
                processor.processBlockBypassed(block, midi);
            else
                processor.processBlock(block, midi);

            for (int i = 0; i < length; ++i)
                output.push_back(block.getSample(channel, i));
        }

        return output;
    }

    Generator sine(float frequency, float amplitude, double sampleRate = 48000.0)
    {
        return [=](int i)
        {
            return amplitude * static_cast<float>(std::sin(
                juce::MathConstants<double>::twoPi * frequency * i / sampleRate));
        };
    }

    float peakOf(const std::vector<float>& samples, size_t from = 0)
    {
        float peak = 0.0f;

        for (size_t i = from; i < samples.size(); ++i)
            peak = juce::jmax(peak, std::abs(samples[i]));

        return peak;
    }

    float rmsOf(const std::vector<float>& samples, size_t from = 0)
    {
        double sum = 0.0;

        for (size_t i = from; i < samples.size(); ++i)
            sum += static_cast<double>(samples[i]) * samples[i];

        return static_cast<float>(std::sqrt(sum / static_cast<double>(samples.size() - from)));
    }

    float largestStep(const std::vector<float>& samples)
    {
        float step = 0.0f;

        for (size_t i = 1; i < samples.size(); ++i)
            step = juce::jmax(step, std::abs(samples[i] - samples[i - 1]));

        return step;
    }

    void testPresetSelectionAndState()
    {
        const auto tempFile = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                  .getNonexistentChildFile("CrushJointsSelectionPresets", ".xml");
        const auto otherFile = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                   .getNonexistentChildFile("CrushJointsOtherPresets", ".xml");

        // Counts what the host is told.
        struct HostListener : juce::AudioProcessorListener
        {
            void audioProcessorParameterChanged(juce::AudioProcessor*, int, float) override { ++changes; }
            void audioProcessorChanged(juce::AudioProcessor*, const ChangeDetails& details) override
            {
                dirty += details.nonParameterStateChanged ? 1 : 0;
                program += details.programChanged ? 1 : 0;
                other += details.latencyChanged || details.parameterInfoChanged ? 1 : 0;
            }
            void audioProcessorParameterChangeGestureBegin(juce::AudioProcessor*, int) override { ++gestures; }
            void audioProcessorParameterChangeGestureEnd(juce::AudioProcessor*, int) override { --gestures; ++finished; }

            int changes = 0, dirty = 0, program = 0, other = 0, gestures = 0, finished = 0;
        };

        {
            CrushJointsAudioProcessor processor(tempFile);
            HostListener host;
            processor.addListener(&host);

            // A/B slots remember their preset.
            processor.selectProgram(13);
            check(host.program == 1 && host.other == 0, "loading a preset only reports a program change");
            check(host.changes > 0 && host.finished == host.changes && host.gestures == 0,
                  "every preset change is a complete gesture");
            check(! processor.isCurrentPresetEdited(), "a loaded preset is not edited");
            processor.setActiveABSlot(1);
            processor.selectProgram(20);
            processor.setActiveABSlot(0);
            check(processor.getCurrentUiProgram() == 13, "slot A shows its own preset");
            setValue(processor, "tube", 0.123f);
            check(processor.isCurrentPresetEdited(), "a changed knob marks the preset as edited");
            processor.setActiveABSlot(1);
            check(processor.getCurrentUiProgram() == 20 && ! processor.isCurrentPresetEdited(),
                  "slot B shows its own preset");

            // Host-driven program changes must not open gestures.
            const int gesturesBefore = host.finished;
            processor.setCurrentProgram(2);
            check(host.finished == gesturesBefore, "a host program change opens no gestures");

            // Settings outside the parameters mark the project as changed.
            auto expectDirty = [&host](const juce::String& what, const std::function<void()>& change)
            {
                const int before = host.dirty;
                change();
                check(host.dirty > before, what + " marks the project as changed");
            };

            expectDirty("chain order", [&] { processor.setChainOrder({ Stage::tube, Stage::mech, Stage::filter, Stage::compressor }); });
            expectDirty("a lock", [&] { processor.setParameterLocked(0, true); });
            expectDirty("the knob mode", [&] { processor.setKnobDragMode(1); });
            expectDirty("the skin", [&] { processor.setUiStyle(CrushJoints::UiStyle::duotone); });
            expectDirty("YOLO mode", [&] { processor.setYoloRandomizeEnabled(true); });
            expectDirty("A/B copy", [&] { processor.copyActiveABToInactive(); });
            expectDirty("clearing MIDI", [&] { processor.clearAllMidiMappings(); });

            // The selected user preset is restored by name.
            check(processor.saveUserPreset("First") == 32, "first preset");
            setValue(processor, "tube", 0.77f);
            check(processor.saveUserPreset("Second") == 33, "second preset");
            juce::MemoryBlock state;
            processor.getStateInformation(state);
            check(processor.deleteUserPreset(processor.findUserPreset("First")), "first is deleted");
            processor.selectProgram(0);
            processor.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
            check(processor.getProgramName(processor.getCurrentUiProgram()) == "Second",
                  "the project finds its preset by name");

            CrushJointsAudioProcessor elsewhere(otherFile);
            elsewhere.saveUserPreset("Unrelated A");
            elsewhere.saveUserPreset("Unrelated B");
            elsewhere.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
            check(! elsewhere.isUserPreset(elsewhere.getCurrentUiProgram()),
                  "a missing preset is not replaced by another user preset");
            checkClose(getValue(elsewhere, "tube"), 0.77f, 1.0e-4f, "the sound is restored anyway");

            // NaN in a damaged A/B slot is dropped.
            auto xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), static_cast<int>(state.getSize()));
            xml->getChildByName("AB")->setAttribute("a_tube", "nan");
            juce::MemoryBlock damaged;
            juce::AudioProcessor::copyXmlToBinary(*xml, damaged);
            processor.setStateInformation(damaged.getData(), static_cast<int>(damaged.getSize()));
            processor.setActiveABSlot(1 - processor.getActiveABSlot());
            processor.setActiveABSlot(0);
            check(std::isfinite(getValue(processor, "tube")), "NaN in an A/B slot is dropped");
            processor.removeListener(&host);
        }

        tempFile.deleteFile();
        otherFile.deleteFile();
    }

    void testBypassAndReset()
    {
        const Generator silence = [](int) { return 0.0f; };

        auto makeRinging = [](CrushJointsAudioProcessor& processor)
        {
            processor.prepareToPlay(48000.0, 480);
            setValue(processor, "lpf_on", 1.0f);
            setValue(processor, "cutoff", 120.0f);
            setValue(processor, "res", 1.0f);
            stream(processor, 48000, 480, sine(120.0f, 0.3f));
        };

        {
            CrushJointsAudioProcessor processor;
            makeRinging(processor);
            setValue(processor, "master_on", 0.0f);
            const auto bypassed = stream(processor, 9600, 480, sine(120.0f, 0.3f));
            checkClose(bypassed.back(), sine(120.0f, 0.3f)(9599), 1.0e-6f,
                       "Master off passes the input unchanged");
            stream(processor, 24000, 480, silence);
            setValue(processor, "master_on", 1.0f);
            check(peakOf(stream(processor, 9600, 480, silence)) < 1.0e-6f,
                  "Master on does not release old filter sound");
        }

        {
            CrushJointsAudioProcessor processor;
            makeRinging(processor);
            processor.reset();
            check(peakOf(stream(processor, 9600, 480, silence)) < 1.0e-6f,
                  "a host reset clears the filter");
        }

        // Gain Match keeps following while the plugin is bypassed, so switching
        // back on is as loud as before. A first start must not spike either.
        for (const bool hostBypass : { false, true })
        {
            CrushJointsAudioProcessor processor;
            processor.prepareToPlay(48000.0, 480);
            setValue(processor, "tube", 1.0f);
            setValue(processor, "mech", 1.0f);
            setValue(processor, "amount", 1.0f);
            setValue(processor, "gain_match", 1.0f);
            const auto input = sine(220.0f, 0.05f);
            const auto start = stream(processor, 48000, 480, input);
            const float steady = rmsOf(start, 43200);
            check(processor.getGainMatchDb() < -10.0f, "the test setting needs a strong reduction");
            check(peakOf(start) < 3.0f * steady, "Gain Match starts without a spike");

            if (hostBypass)
                stream(processor, 48000, 480, input, 0, true);
            else
            {
                setValue(processor, "master_on", 0.0f);
                stream(processor, 48000, 480, input);
                setValue(processor, "master_on", 1.0f);
            }

            const auto back = stream(processor, 9600, 480, input);
            // During the short fade the untouched input (0.05) is still heard.
            check(peakOf(back) < 1.02f * juce::jmax(0.05f, peakOf(start, 43200)),
                  "switching back on has no loudness spike");
        }

        // Switching Master must not click: Volume -20 dB against a steady level.
        {
            CrushJointsAudioProcessor processor;
            processor.prepareToPlay(48000.0, 480);
            setValue(processor, "comp_on", 0.0f);
            setValue(processor, "volume", -20.0f);
            const Generator steady = [](int) { return 0.5f; };
            auto output = stream(processor, 4800, 480, steady);

            for (const float on : { 0.0f, 1.0f, 0.0f })
            {
                setValue(processor, "master_on", on);
                const auto next = stream(processor, 4800, 480, steady);
                output.insert(output.end(), next.begin(), next.end());
            }

            check(largestStep(output) < 0.005f, "Master on/off fades instead of clicking");
        }

        // Host bypass on a mono-to-stereo track keeps both channels.
        {
            CrushJointsAudioProcessor processor;
            juce::AudioProcessor::BusesLayout layout;
            layout.inputBuses.add(juce::AudioChannelSet::mono());
            layout.outputBuses.add(juce::AudioChannelSet::stereo());
            check(processor.setBusesLayout(layout), "mono to stereo is accepted");
            processor.prepareToPlay(48000.0, 480);
            const auto right = stream(processor, 9600, 480, sine(440.0f, 0.5f), 1, true);
            checkClose(peakOf(right, 4800), 0.5f, 0.01f, "host bypass keeps the right channel");
        }

        CrushJointsAudioProcessor processor;
        check(processor.getTailLengthSeconds() >= 0.19, "the filter tail is reported");
    }

    void testBlockSizeIndependence()
    {
        // Gain Match: the same result for every buffer size.
        std::vector<float> reference;

        for (const int blockSize : { 32, 100, 512, 2048 })
        {
            CrushJointsAudioProcessor processor;
            processor.prepareToPlay(48000.0, blockSize);
            setValue(processor, "comp_on", 0.0f);
            setValue(processor, "lpf_on", 1.0f);
            setValue(processor, "cutoff", 120.0f);
            setValue(processor, "res", 0.5f);
            setValue(processor, "gain_match", 1.0f);
            const auto output = stream(processor, 96000, blockSize, sine(50.0f, 0.3f));
            const auto rms = rmsOf(output, 48000);
            checkClose(juce::Decibels::gainToDecibels(rms / (0.3f / std::sqrt(2.0f))), 0.0f, 0.3f,
                       "gain match reaches the input level at block size " + juce::String(blockSize));

            if (reference.empty())
                reference = output;

            float difference = 0.0f;
            for (size_t i = 0; i < output.size(); ++i)
                difference = juce::jmax(difference, std::abs(output[i] - reference[i]));

            check(difference < 1.0e-4f, "gain match does not depend on block size "
                                            + juce::String(blockSize) + " (difference "
                                            + juce::String(difference) + ")");
        }

        // The boost is capped at +24 dB.
        {
            CrushJointsAudioProcessor processor;
            processor.prepareToPlay(48000.0, 480);
            setValue(processor, "comp_on", 0.0f);
            setValue(processor, "lpf_on", 1.0f);
            setValue(processor, "cutoff", 80.0f);
            setValue(processor, "gain_match", 1.0f);
            stream(processor, 192000, 480, sine(12000.0f, 0.5f));
            checkClose(processor.getGainMatchDb(), 24.0f, 0.1f, "gain match boost is capped");
        }

        // Input gain ramps.
        {
            CrushJointsAudioProcessor processor;
            processor.prepareToPlay(48000.0, 480);
            setValue(processor, "comp_on", 0.0f);
            setValue(processor, "tube_on", 0.0f);
            const Generator steady = [](int) { return 0.1f; };
            auto output = stream(processor, 4800, 480, steady);
            setValue(processor, "input_trim", 12.0f);
            const auto next = stream(processor, 4800, 480, steady);
            output.insert(output.end(), next.begin(), next.end());
            check(largestStep(output) < 0.005f, "Input gain ramps instead of stepping");
        }

        // A chain-order change and a drive jump must not click.
        {
            CrushJointsAudioProcessor processor;
            processor.prepareToPlay(48000.0, 480);
            setValue(processor, "comp_on", 0.0f);
            setValue(processor, "mech", 1.0f);
            const Generator steady = [](int) { return 0.2f; };
            auto output = stream(processor, 4800, 480, steady);
            processor.setChainOrder({ Stage::tube, Stage::compressor, Stage::filter, Stage::mech });
            auto next = stream(processor, 4800, 480, steady);
            output.insert(output.end(), next.begin(), next.end());
            setValue(processor, "tube", 1.0f);
            next = stream(processor, 4800, 480, steady);
            output.insert(output.end(), next.begin(), next.end());
            check(largestStep(output) < 0.03f, "chain order and drive changes ramp (step "
                                                   + juce::String(largestStep(output)) + ")");
        }

        // Blocks larger than announced are processed completely.
        {
            CrushJointsAudioProcessor smallBlocks, largeBlocks;
            smallBlocks.prepareToPlay(48000.0, 128);
            largeBlocks.prepareToPlay(48000.0, 4096);

            for (auto* processor : { &smallBlocks, &largeBlocks })
            {
                setValue(*processor, "tube", 0.5f);
                setValue(*processor, "mix", 0.5f);
            }

            const auto a = stream(smallBlocks, 8192, 4096, sine(440.0f, 0.5f));
            const auto b = stream(largeBlocks, 8192, 4096, sine(440.0f, 0.5f));
            float difference = 0.0f;
            for (size_t i = 0; i < a.size(); ++i)
                difference = juce::jmax(difference, std::abs(a[i] - b[i]));
            check(difference < 1.0e-5f, "blocks larger than prepared are handled");
        }

        // One broken sample must not silence the filter.
        {
            CrushJointsAudioProcessor processor;
            processor.prepareToPlay(48000.0, 480);
            setValue(processor, "lpf_on", 1.0f);
            stream(processor, 480, 480, [](int i)
            {
                return i == 10 ? std::numeric_limits<float>::quiet_NaN()
                               : (i == 20 ? std::numeric_limits<float>::infinity() : 0.1f);
            });
            check(peakOf(stream(processor, 9600, 480, sine(440.0f, 0.3f)), 4800) > 0.25f,
                  "the filter recovers from NaN and infinity");
        }
    }

    void testInputDrive()
    {
        // More Input must never make the chain quieter or invert it.
        const auto inPhase = [](float trim, float tube)
        {
            CrushJointsAudioProcessor processor;
            processor.prepareToPlay(48000.0, 480);
            setValue(processor, "tube", tube);
            setValue(processor, "input_trim", trim);
            const auto output = stream(processor, 48000, 480, sine(1000.0f, 0.5f));
            const auto reference = sine(1000.0f, 0.5f);
            double sum = 0.0;

            for (int i = 24000; i < 48000; ++i)
                sum += static_cast<double>(output[static_cast<size_t>(i)]) * reference(i);

            return sum / 24000.0;
        };

        for (const float tube : { 0.0f, 0.5f, 1.0f })
        {
            double previous = 0.0;

            for (const float trim : { -6.0f, 0.0f, 6.0f, 12.0f, 18.0f, 24.0f })
            {
                const auto level = inPhase(trim, tube);
                check(level > previous * 0.98,
                      "Input +" + juce::String(trim) + " dB keeps rising at tube " + juce::String(tube));
                previous = level;
            }
        }

        // The IN meter shows the overdriven input.
        CrushJointsAudioProcessor processor;
        processor.prepareToPlay(48000.0, 480);
        stream(processor, 4800, 480, sine(1000.0f, 0.5f));
        check(! processor.getInputLevels().clipped, "no overload at Input 0 dB");
        setValue(processor, "input_trim", 12.0f);
        stream(processor, 4800, 480, sine(1000.0f, 0.5f));
        check(processor.getInputLevels().clipped, "the IN meter shows the overload");
    }

    //==========================================================================
    template <typename Visitor>
    void visitComponents(juce::Component& parent, const Visitor& visitor)
    {
        visitor(parent);

        for (auto* child : parent.getChildren())
            visitComponents(*child, visitor);
    }

    /** Finds a component by its accessibility title. */
    template <typename ComponentType>
    ComponentType* findByTitle(juce::Component& parent, const juce::String& title)
    {
        ComponentType* found = nullptr;

        visitComponents(parent, [&](juce::Component& component)
        {
            if (found == nullptr && component.getTitle() == title)
                found = dynamic_cast<ComponentType*>(&component);
        });

        return found;
    }

    /** Counts the repaints that reach the window. */
    struct RepaintCounter : juce::CachedComponentImage
    {
        RepaintCounter(juce::Component& c, int& counterToUse) : component(c), counter(counterToUse) {}

        void paint(juce::Graphics& g) override { component.paintEntireComponent(g, false); }
        bool invalidateAll() override { ++counter; return true; }
        bool invalidate(const juce::Rectangle<int>&) override { ++counter; return true; }
        void releaseResources() override {}

        juce::Component& component;
        int& counter;
    };

    void runEditorTimers(int milliseconds)
    {
        const auto end = juce::Time::getMillisecondCounter() + static_cast<juce::uint32>(milliseconds);

        while (juce::Time::getMillisecondCounter() < end)
        {
            juce::Thread::sleep(10);
            juce::Timer::callPendingTimersSynchronously();
        }
    }

    void testValueText()
    {
        using CrushJoints::ValueText::Kind;
        using CrushJoints::ValueText::parse;

        checkClose(parse("1,5k", Kind::frequency), 1500.0f, 0.01f, "1,5k is 1500 Hz");
        checkClose(parse("1.5", Kind::frequency), 1500.0f, 0.01f, "1.5 is 1500 Hz");
        checkClose(parse("2.5 kHz", Kind::frequency), 2500.0f, 0.01f, "2.5 kHz is 2500 Hz");
        checkClose(parse("350", Kind::frequency), 350.0f, 0.01f, "350 is 350 Hz");
        checkClose(parse("90 Hz", Kind::frequency), 90.0f, 0.01f, "90 Hz is 90 Hz");
        checkClose(parse("50%", Kind::amount), 0.5f, 1.0e-5f, "50% is one half");
        checkClose(parse("50", Kind::amount), 0.5f, 1.0e-5f, "50 is one half");
        checkClose(parse("0,25", Kind::amount), 0.25f, 1.0e-5f, "0,25 is a quarter");
        checkClose(parse("1", Kind::amount), 1.0f, 1.0e-5f, "1 is full");
        checkClose(parse("-4,5 dB", Kind::decibels), -4.5f, 1.0e-5f, "-4,5 dB");
        check(! CrushJoints::ValueText::isNumber("abc"), "a word is not a number");
        check(! CrushJoints::ValueText::isNumber(""), "an empty text is not a number");

        // The host uses the same rules.
        CrushJointsAudioProcessor processor;
        auto* cutoff = processor.getAPVTS().getParameter("cutoff");
        checkClose(cutoff->convertFrom0to1(cutoff->getValueForText("1,5k")), 1500.0f, 1.0f,
                   "the host can enter 1,5k");
        check(processor.getAPVTS().getParameter("volume")->getLabel() == "dB", "the volume unit is dB");
    }

    void testEditor()
    {
        CrushJointsAudioProcessor processor;
        setValue(processor, "cutoff", 3456.0f);
        setValue(processor, "lpf_on", 1.0f);

        for (int i = 0; i < 3; ++i)
            processor.setParameterLocked(i, true);

        std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
        editor->setVisible(true);

        auto* cutoffKnob = findByTitle<juce::Slider>(*editor, "Cutoff");
        auto* volumeKnob = findByTitle<juce::Slider>(*editor, "Volume");
        check(cutoffKnob != nullptr && volumeKnob != nullptr, "knobs are found by title");

        if (cutoffKnob == nullptr || volumeKnob == nullptr)
            return;

        bool hasTooltips = false;
        juce::Label* cutoffValue = nullptr;
        juce::Label* volumeValue = nullptr;

        visitComponents(*editor, [&](juce::Component& component)
        {
            hasTooltips = hasTooltips || dynamic_cast<juce::TooltipWindow*>(&component) != nullptr;

            if (auto* label = dynamic_cast<juce::Label*>(&component))
                if (static_cast<bool>(label->getProperties()["valueBox"]))
                {
                    if (label->getText() == cutoffKnob->getTextFromValue(cutoffKnob->getValue()))
                        cutoffValue = label;
                    else if (label->getText() == "0.0 dB")
                        volumeValue = label;   // the last one in the layout is Volume
                }
        });

        check(hasTooltips, "tooltips have a window");
        check(cutoffValue != nullptr && volumeValue != nullptr, "value boxes show value and unit");

        if (cutoffValue == nullptr || volumeValue == nullptr)
            return;

        // Looking at a value must not round it.
        cutoffValue->showEditor();
        cutoffValue->hideEditor(false);
        checkClose(getValue(processor, "cutoff"), 3456.0f, 0.5f, "closing a value box keeps the value");

        cutoffValue->showEditor();
        cutoffValue->getCurrentTextEditor()->setText("1,5k", false);
        cutoffValue->hideEditor(false);
        checkClose(getValue(processor, "cutoff"), 1500.0f, 1.0f, "a typed value is applied");

        cutoffValue->showEditor();
        cutoffValue->getCurrentTextEditor()->setText("loud", false);
        cutoffValue->hideEditor(false);
        checkClose(getValue(processor, "cutoff"), 1500.0f, 1.0f, "a word changes nothing");

        // The number underneath must not shine through the typed one.
        cutoffValue->showEditor();
        const auto typed = cutoffValue->getCurrentTextEditor()->findColour(juce::TextEditor::textColourId);
        check(typed.getPerceivedBrightness() < 0.5f, "typed values are dark on light paper");
        cutoffValue->hideEditor(true);

        // Drag Mech behind Tube: the order changes on release, not before.
        CrushJoints::ChainStrip* strip = nullptr;
        visitComponents(*editor, [&strip](juce::Component& component)
        {
            if (auto* found = dynamic_cast<CrushJoints::ChainStrip*>(&component))
                strip = found;
        });
        check(strip != nullptr, "the chain strip is found");

        if (strip != nullptr)
        {
            const auto mouseAt = [strip](float x)
            {
                return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), { x, 15.0f },
                                        juce::ModifierKeys::leftButtonModifier, 0.5f, 0.0f, 0.0f, 0.0f, 0.0f,
                                        strip, strip, juce::Time(), { 60.0f, 15.0f }, juce::Time(), 1, true);
            };

            strip->mouseDown(mouseAt(60.0f));

            for (float x = 60.0f; x <= 230.0f; x += 10.0f)
                strip->mouseDrag(mouseAt(x));

            const CrushJoints::ChainOrder expected { Stage::filter, Stage::tube, Stage::mech, Stage::compressor };
            check(strip->getOrder() == expected, "chips make room while dragging");
            check(processor.getChainOrder() == CrushJoints::kDefaultChainOrder, "dragging does not change the sound yet");
            strip->mouseUp(mouseAt(230.0f));
            check(processor.getChainOrder() == expected, "releasing the chip applies the order");
            strip->mouseDoubleClick(mouseAt(60.0f));
            check(processor.getChainOrder() == CrushJoints::kDefaultChainOrder, "double-click restores the order");
        }

        // Gain Match owns the level, so Volume cannot be typed either.
        setValue(processor, "gain_match", 1.0f);
        runEditorTimers(100);
        check(! volumeKnob->isEnabled() && ! volumeValue->isEnabled(),
              "Gain Match disables the Volume knob and its value box");
        setValue(processor, "gain_match", 0.0f);

        // An idle editor must not repaint, in both skins and with locks.
        for (const auto style : { CrushJoints::UiStyle::risograph, CrushJoints::UiStyle::duotone })
        {
            processor.setUiStyle(style);
            processor.sendSynchronousChangeMessage();
            runEditorTimers(1200);

            int repaints = 0;
            editor->setCachedComponentImage(new RepaintCounter(*editor, repaints));
            repaints = 0;
            runEditorTimers(500);
            editor->setCachedComponentImage(nullptr);
            check(repaints == 0, "an idle editor does not repaint (" + juce::String(repaints) + ")");
        }

        // Size and position.
        editor->setSize(1118, 572);
        juce::MemoryBlock state;
        processor.getStateInformation(state);
        CrushJointsAudioProcessor restored;
        restored.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
        std::unique_ptr<juce::AudioProcessorEditor> reopened(restored.createEditor());
        check(reopened->getWidth() == 1118 && reopened->getHeight() == 572,
              "the window size is saved with the project");

        editor->setSize(1290, 500);
        const auto left = editor->getLocalPoint(cutoffKnob->getParentComponent(), juce::Point<float>(0.0f, 0.0f)).x;
        const auto right = editor->getLocalPoint(cutoffKnob->getParentComponent(), juce::Point<float>(860.0f, 0.0f)).x;
        checkClose(left, 1290.0f - right, 1.0f, "the content is centred in a window with another shape");
    }

    void testMidiControl()
    {
        CrushJointsAudioProcessor processor;
        processor.prepareToPlay(48000.0, 480);

        auto sendController = [&processor](int controller, int value)
        {
            juce::AudioBuffer<float> audio(2, 480);
            audio.clear();
            juce::MidiBuffer midi;
            midi.addEvent(juce::MidiMessage::controllerEvent(1, controller, value), 0);
            processor.processBlock(audio, midi);
        };

        processor.startMidiLearn("mix");
        check(! processor.hasReceivedMidi(), "MIDI Learn starts without MIDI");
        sendController(123, 0);
        check(processor.hasReceivedMidi(), "arriving MIDI is noticed");
        check(processor.getMidiLearnTarget() >= 0 && processor.getMidiCCForParameter("mix") == -1,
              "All Notes Off is not learned");

        sendController(20, 127);
        check(processor.getMidiCCForParameter("mix") == 20, "a normal controller is learned");

        // No message loop runs here, as in an offline render.
        sendController(20, 0);
        checkClose(getValue(processor, "mix"), 0.0f, 1.0e-6f,
                   "a mapped controller acts within the audio block");

        processor.startMidiLearn("master_on");
        sendController(21, 0);
        checkClose(getValue(processor, "master_on"), 0.0f, 0.0f, "a controller switches Master off");
        sendController(21, 127);
        checkClose(getValue(processor, "master_on"), 1.0f, 0.0f, "and on again");
    }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;

    renderEditorSnapshot();

    testABComparison();
    testLegacyABMigration();
    testParameterVersionHints();
    testProgramsAndState();
    testProcessorDspWiring();
    testMeters();
    testMidiLearn();
    testGainStaging();
    testMixRampContinuity();
    testSignalChainOrder();
    testCustomChainOrder();
    testLegacyPresets();
    testMonoStereoLayouts();
    testParameterLocksAndRandomize();
    testUiStyleAndActivity();
    testCustomPresetFromProcessor();
    testSharedPresetLibrary();
    testFavouritesFromProcessor();
    testPresetBrowser();
    testPresetSelectionAndState();
    testBypassAndReset();
    testBlockSizeIndependence();
    testInputDrive();
    testMidiControl();
    testValueText();
    testEditor();

    if (failures == 0)
    {
        std::cout << "All processor tests passed.\n";
        return 0;
    }

    std::cerr << failures << " test(s) failed.\n";
    return 1;
}
