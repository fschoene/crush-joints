#include "PluginEditor.h"

namespace
{
    constexpr int designWidth = 860;
    constexpr int designHeight = 440;

    void configureKnob(juce::Slider& slider, const juce::String& tooltip)
    {
        slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 64, 18);
        slider.setTooltip(tooltip + " (double-click to reset)");
    }

    void configureToggle(juce::ToggleButton& button, const juce::String& text)
    {
        button.setButtonText(text);
        button.setTooltip(text);
    }

    void configureLabel(juce::Label& label, const juce::String& text)
    {
        label.setText(text, juce::dontSendNotification);
        label.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
        label.setJustificationType(juce::Justification::centred);
        label.setColour(juce::Label::textColourId, CrushJoints::CrushJointsLookAndFeel::text);
        label.setInterceptsMouseClicks(false, false);
    }
}

//==============================================================================
void CrushJointsAudioProcessorEditor::ContentComponent::paint(juce::Graphics& g)
{
    juce::ColourGradient gradient(CrushJoints::CrushJointsLookAndFeel::background.brighter(0.04f),
                                  0.0f, 0.0f,
                                  CrushJoints::CrushJointsLookAndFeel::background.darker(0.25f),
                                  0.0f, static_cast<float>(getHeight()),
                                  false);
    g.setGradientFill(gradient);
    g.fillAll();
}

//==============================================================================
CrushJointsAudioProcessorEditor::CrushJointsAudioProcessorEditor(CrushJointsAudioProcessor& p)
    : AudioProcessorEditor(&p), processorRef(p), apvts(p.getAPVTS())
{
    setLookAndFeel(&lookAndFeel);

    contentComponent.setOpaque(true);
    addAndMakeVisible(contentComponent);

    // ---- Title ---------------------------------------------------------------
    titleLabel.setText("CRUSHJOINTS", juce::dontSendNotification);
    titleLabel.setFont(juce::Font(juce::FontOptions(20.0f, juce::Font::bold)));
    titleLabel.setJustificationType(juce::Justification::centredLeft);
    titleLabel.setColour(juce::Label::textColourId, CrushJoints::CrushJointsLookAndFeel::accent);
    addToContent(titleLabel);

    // ---- A/B controls --------------------------------------------------------
    abLabel.setText("A/B", juce::dontSendNotification);
    abLabel.setJustificationType(juce::Justification::centredRight);
    addToContent(abLabel);

    for (auto* button : { &abButtonA, &abButtonB })
    {
        button->setClickingTogglesState(false);
        addToContent(*button);
    }

    abButtonA.setButtonText("A");
    abButtonA.setTooltip("Switch to A/B slot A");
    abButtonA.onClick = [this]
    {
        processorRef.setActiveABSlot(0);
        updateFromProcessor();
    };

    abButtonB.setButtonText("B");
    abButtonB.setTooltip("Switch to A/B slot B");
    abButtonB.onClick = [this]
    {
        processorRef.setActiveABSlot(1);
        updateFromProcessor();
    };

    copyABButton.setTooltip("Copy the active slot into the other slot");
    copyABButton.onClick = [this]
    {
        processorRef.copyActiveABToInactive();
        updateFromProcessor();
    };
    addToContent(copyABButton);

    // ---- Preset bar ----------------------------------------------------------
    presetLabel.setText("Patch", juce::dontSendNotification);
    presetLabel.setJustificationType(juce::Justification::centredRight);
    addToContent(presetLabel);

    presetBox.onChange = [this]
    {
        if (updatingPresetBox)
            return;

        const auto index = presetBox.getSelectedId() - 1;

        if (index >= 0)
            processorRef.setCurrentProgram(index);
    };
    addToContent(presetBox);

    savePresetButton.setButtonText("Save...");
    savePresetButton.setTooltip("Save the current settings as a user preset");
    savePresetButton.onClick = [this] { showSavePresetDialog(); };
    addToContent(savePresetButton);

    deletePresetButton.setButtonText("Delete");
    deletePresetButton.setTooltip("Delete the selected user preset");
    deletePresetButton.onClick = [this] { showDeletePresetDialog(); };
    addToContent(deletePresetButton);

    randomizeButton.setButtonText("Randomize");
    randomizeButton.setTooltip("Randomise all unlocked continuous parameters "
                               "(right-click for YOLO mode)");
    randomizeButton.onRandomize = [this] { processorRef.randomizeUnlockedParameters(); };
    randomizeButton.onShowOptions = [this]
    {
        juce::PopupMenu menu;
        menu.addSectionHeader("Randomize");
        menu.addItem(1, "YOLO mode (no guardrails, may be loud)", true,
                     processorRef.isYoloRandomizeEnabled());

        juce::Component::SafePointer<CrushJointsAudioProcessorEditor> safeThis(this);

        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&randomizeButton),
                           [safeThis](int result)
                           {
                               if (result == 1 && safeThis != nullptr)
                                   safeThis->processorRef.setYoloRandomizeEnabled(
                                       ! safeThis->processorRef.isYoloRandomizeEnabled());
                           });
    };
    addToContent(randomizeButton);

    // ---- Value readout -------------------------------------------------------
    valueReadout.setFont(juce::Font(juce::FontOptions(13.0f, juce::Font::bold)));
    valueReadout.setJustificationType(juce::Justification::centred);
    valueReadout.setColour(juce::Label::textColourId, CrushJoints::CrushJointsLookAndFeel::accent);
    valueReadout.setColour(juce::Label::backgroundColourId, CrushJoints::CrushJointsLookAndFeel::panel);
    valueReadout.setColour(juce::Label::outlineColourId, CrushJoints::CrushJointsLookAndFeel::outline);
    valueReadout.setText("Preset: Default", juce::dontSendNotification);
    addToContent(valueReadout);

    metersGroup.setText("LEVELS");
    addToContent(metersGroup);

    inputMeter.setLabel("IN");
    inputMeter.setOrientation(CrushJoints::LevelMeter::Orientation::vertical);
    outputMeter.setLabel("OUT");
    outputMeter.setOrientation(CrushJoints::LevelMeter::Orientation::vertical);
    auto clearClips = [this]
    {
        processorRef.clearClipIndicators();
        inputMeter.setClipped(false);
        outputMeter.setClipped(false);
    };
    inputMeter.setClipResetCallback(clearClips);
    outputMeter.setClipResetCallback(clearClips);
    addToContent(inputMeter);
    addToContent(outputMeter);

    // ---- Chain order ---------------------------------------------------------
    chainStrip.onOrderChanged = [this](const CrushJoints::ChainOrder& order)
    {
        processorRef.setChainOrder(order);
    };
    addToContent(chainStrip);

    // ---- Gain staging --------------------------------------------------------
    gainGroup.setText("GAIN");
    addToContent(gainGroup);

    configureKnob(inputTrimSlider, "Input gain before the effect chain");
    configureLabel(inputTrimLabel, "INPUT");
    addToContent(inputTrimSlider);
    addToContent(inputTrimLabel);

    configureToggle(gainMatchButton, "MATCH");
    gainMatchButton.setTooltip("Match the output level to the input level");
    addToContent(gainMatchButton);

    gainMatchLabel.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
    gainMatchLabel.setJustificationType(juce::Justification::centred);
    gainMatchLabel.setColour(juce::Label::textColourId, CrushJoints::CrushJointsLookAndFeel::dimText);
    gainMatchLabel.setText("MATCH OFF", juce::dontSendNotification);
    addToContent(gainMatchLabel);

    inputTrimAttachment = std::make_unique<SliderAttachment>(apvts, "input_trim", inputTrimSlider);
    gainMatchAttachment = std::make_unique<ButtonAttachment>(apvts, "gain_match", gainMatchButton);

    // ---- Distortion ----------------------------------------------------------
    distortionGroup.setText("DISTORTION");
    addToContent(distortionGroup);

    configureKnob(tubeSlider, "Tube drive");
    configureKnob(mechSlider, "Mech drive");
    configureLabel(tubeLabel, "TUBE");
    configureLabel(mechLabel, "MECH");
    addToContent(tubeSlider);
    addToContent(mechSlider);
    addToContent(tubeLabel);
    addToContent(mechLabel);

    configureToggle(tubeOnButton, "ON");
    addToContent(tubeOnButton);

    tubeAttachment   = std::make_unique<SliderAttachment>(apvts, "tube", tubeSlider);
    mechAttachment   = std::make_unique<SliderAttachment>(apvts, "mech", mechSlider);
    tubeOnAttachment = std::make_unique<ButtonAttachment>(apvts, "tube_on", tubeOnButton);

    // ---- Filter --------------------------------------------------------------
    filterGroup.setText("FILTER");
    addToContent(filterGroup);

    configureKnob(cutoffSlider, "Cutoff frequency");
    configureKnob(resSlider, "Resonance");
    cutoffSlider.setNumDecimalPlacesToDisplay(0);
    configureLabel(cutoffLabel, "CUTOFF");
    configureLabel(resLabel, "RES");
    addToContent(cutoffSlider);
    addToContent(resSlider);
    addToContent(cutoffLabel);
    addToContent(resLabel);

    configureToggle(lpfOnButton, "ON");
    addToContent(lpfOnButton);

    cutoffAttachment = std::make_unique<SliderAttachment>(apvts, "cutoff", cutoffSlider);
    resAttachment    = std::make_unique<SliderAttachment>(apvts, "res", resSlider);
    lpfOnAttachment  = std::make_unique<ButtonAttachment>(apvts, "lpf_on", lpfOnButton);

    // ---- Compressor ----------------------------------------------------------
    compressorGroup.setText("COMPRESSOR");
    addToContent(compressorGroup);

    configureKnob(amountSlider, "Compression amount");
    configureLabel(amountLabel, "AMOUNT");
    addToContent(amountSlider);
    addToContent(amountLabel);

    configureToggle(phatButton, "PHAT");
    configureToggle(compOnButton, "ON");
    addToContent(phatButton);
    addToContent(compOnButton);

    amountAttachment = std::make_unique<SliderAttachment>(apvts, "amount", amountSlider);
    phatAttachment   = std::make_unique<ButtonAttachment>(apvts, "phat", phatButton);
    compOnAttachment = std::make_unique<ButtonAttachment>(apvts, "comp_on", compOnButton);

    // ---- Master --------------------------------------------------------------
    masterGroup.setText("MASTER");
    addToContent(masterGroup);

    configureKnob(volumeSlider, "Output volume");
    configureKnob(mixSlider, "Dry/Wet mix");
    configureLabel(volumeLabel, "VOLUME");
    configureLabel(mixLabel, "MIX");
    addToContent(volumeSlider);
    addToContent(mixSlider);
    addToContent(volumeLabel);
    addToContent(mixLabel);

    configureToggle(masterOnButton, "ON");
    addToContent(masterOnButton);

    volumeAttachment   = std::make_unique<SliderAttachment>(apvts, "volume", volumeSlider);
    mixAttachment      = std::make_unique<SliderAttachment>(apvts, "mix", mixSlider);
    masterOnAttachment = std::make_unique<ButtonAttachment>(apvts, "master_on", masterOnButton);

    // ---- Double-click defaults ----------------------------------------------
    auto setResetValue = [this](juce::Slider& slider, const char* parameterId)
    {
        auto* parameter = apvts.getParameter(parameterId);
        slider.setDoubleClickReturnValue(true,
                                         parameter->convertFrom0to1(parameter->getDefaultValue()));
    };

    volumeSlider.textFromValueFunction = [](double value)
    {
        if (std::abs(value) < 0.005)
            value = 0.0;

        return juce::String(value, 2);
    };
    volumeSlider.updateText();

    inputTrimSlider.textFromValueFunction = [](double value)
    {
        if (std::abs(value) < 0.05)
            value = 0.0;

        return juce::String(value, 1);
    };
    inputTrimSlider.updateText();

    auto hookReadout = [this](juce::Slider& slider, const juce::String& name)
    {
        slider.onValueChange = [this, &slider, name]
        {
            if (slider.isMouseButtonDown() || slider.isMouseOverOrDragging())
                valueReadout.setText(name + ": " + slider.getTextFromValue(slider.getValue()),
                                     juce::dontSendNotification);
        };
    };

    auto hookToggleReadout = [this](juce::ToggleButton& button, const juce::String& name)
    {
        button.onClick = [this, &button, name]
        {
            valueReadout.setText(name + ": " + (button.getToggleState() ? "ON" : "OFF"),
                                 juce::dontSendNotification);
        };

        button.onStateChange = [this] { updateModuleVisuals(); };
    };

    hookToggleReadout(gainMatchButton, "GAIN MATCH");
    hookToggleReadout(tubeOnButton, "DISTORTION");
    hookToggleReadout(lpfOnButton, "FILTER");
    hookToggleReadout(compOnButton, "COMPRESSOR");
    hookToggleReadout(phatButton, "PHAT");
    hookToggleReadout(masterOnButton, "MASTER");

    hookReadout(inputTrimSlider, "INPUT");
    hookReadout(tubeSlider, "TUBE");
    hookReadout(mechSlider, "MECH");
    hookReadout(cutoffSlider, "CUTOFF");
    hookReadout(resSlider, "RES");
    hookReadout(amountSlider, "AMOUNT");
    hookReadout(volumeSlider, "VOLUME");
    hookReadout(mixSlider, "MIX");

    auto hookKnobMenu = [this](CrushJoints::KnobSlider& slider, const juce::String& parameterID)
    {
        slider.onRightClick = [this, &slider, parameterID]
        {
            showKnobMenu(slider, parameterID);
        };
    };

    hookKnobMenu(inputTrimSlider, "input_trim");
    hookKnobMenu(tubeSlider, "tube");
    hookKnobMenu(mechSlider, "mech");
    hookKnobMenu(cutoffSlider, "cutoff");
    hookKnobMenu(resSlider, "res");
    hookKnobMenu(amountSlider, "amount");
    hookKnobMenu(volumeSlider, "volume");
    hookKnobMenu(mixSlider, "mix");

    applyKnobDragMode();

    setResetValue(inputTrimSlider, "input_trim");
    setResetValue(tubeSlider, "tube");
    setResetValue(mechSlider, "mech");
    setResetValue(cutoffSlider, "cutoff");
    setResetValue(resSlider, "res");
    setResetValue(amountSlider, "amount");
    setResetValue(volumeSlider, "volume");
    setResetValue(mixSlider, "mix");

    // ---- Parameter locks -----------------------------------------------------
    const std::pair<LockButton*, int> locks[] = {
        { &tubeLock,   CrushJointsAudioProcessor::lockableTube },
        { &mechLock,   CrushJointsAudioProcessor::lockableMech },
        { &cutoffLock, CrushJointsAudioProcessor::lockableCutoff },
        { &resLock,    CrushJointsAudioProcessor::lockableRes },
        { &amountLock, CrushJointsAudioProcessor::lockableAmount },
        { &volumeLock, CrushJointsAudioProcessor::lockableVolume },
        { &mixLock,    CrushJointsAudioProcessor::lockableMix },
    };

    for (const auto& entry : locks)
    {
        auto* button = entry.first;
        const int index = entry.second;

        button->setToggleState(processorRef.isParameterLocked(index), juce::dontSendNotification);
        button->onClick = [this, button, index]
        {
            processorRef.setParameterLocked(index, button->getToggleState());
        };
        addToContent(*button);
    }

    // ---- Keyboard focus and accessibility -----------------------------------
    setTitle("CrushJoints");
    setDescription("CamelCrusher-inspired distortion and compressor");
    contentComponent.setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);

    auto configureAccessibility = [](juce::Component& component,
                                     const juce::String& title,
                                     const juce::String& description,
                                     const juce::String& help = {})
    {
        component.setWantsKeyboardFocus(true);
        component.setTitle(title);
        component.setDescription(description);

        if (help.isNotEmpty())
            component.setHelpText(help);
    };

    gainGroup.setTitle("Gain");
    gainGroup.setDescription("Global input gain and gain matching");
    distortionGroup.setTitle("Distortion");
    distortionGroup.setDescription("Tube and Mech distortion");
    filterGroup.setTitle("Filter");
    filterGroup.setDescription("Resonant low-pass filter");
    compressorGroup.setTitle("Compressor");
    compressorGroup.setDescription("Compressor and Phat");
    masterGroup.setTitle("Master");
    masterGroup.setDescription("Output mix, volume and clipping");
    metersGroup.setTitle("Levels");
    metersGroup.setDescription("Input and output peak meters");
    valueReadout.setTitle("Value readout");
    valueReadout.setDescription("Current preset or adjusted parameter value");

    configureAccessibility(abButtonA, "A/B slot A", "Select A/B snapshot A");
    configureAccessibility(abButtonB, "A/B slot B", "Select A/B snapshot B");
    configureAccessibility(copyABButton, "Copy A/B slot", "Copy the active A/B snapshot to the other slot");
    configureAccessibility(presetBox, "Preset", "Select a factory or user preset");
    configureAccessibility(savePresetButton, "Save preset", "Save the current settings as a user preset");
    configureAccessibility(deletePresetButton, "Delete preset", "Delete the selected user preset");
    configureAccessibility(randomizeButton, "Randomize",
                           "Randomise all unlocked continuous parameters",
                           "Right-click or Shift+Space for YOLO mode, which removes the safe ranges.");
    configureAccessibility(chainStrip, "Effect chain order",
                           "Order of Mech, Filter, Tube and Compressor; Master is fixed last",
                           "Left and right select a stage, up and down move it. Double-click resets the original order.");

    configureAccessibility(inputTrimSlider, "Input gain", "Global input gain in decibels",
                           "Use the arrow keys to adjust; double-click to reset.");
    configureAccessibility(gainMatchButton, "Gain Match", "Match the output level to the input level",
                           "When on, the Master Volume is disabled.");

    configureAccessibility(tubeSlider, "Tube", "Tube drive amount",
                           "Use the arrow keys to adjust; double-click to reset.");
    configureAccessibility(mechSlider, "Mech", "Mech drive amount",
                           "Use the arrow keys to adjust; double-click to reset.");
    configureAccessibility(cutoffSlider, "Cutoff", "Low-pass filter cutoff in hertz",
                           "Use the arrow keys to adjust; double-click to reset.");
    configureAccessibility(resSlider, "Resonance", "Filter resonance",
                           "Use the arrow keys to adjust; double-click to reset.");
    configureAccessibility(amountSlider, "Amount", "Compressor amount",
                           "Use the arrow keys to adjust; double-click to reset.");
    configureAccessibility(volumeSlider, "Volume", "Output volume in decibels",
                           "Use the arrow keys to adjust; double-click to reset.");
    configureAccessibility(mixSlider, "Mix", "Dry/wet mix",
                           "Use the arrow keys to adjust; double-click to reset.");

    configureAccessibility(tubeOnButton, "Distortion on/off", "Enable or bypass the distortion stage");
    configureAccessibility(lpfOnButton, "Filter on/off", "Enable or bypass the filter");
    configureAccessibility(phatButton, "Phat mode", "Enable or disable Phat mode");
    configureAccessibility(compOnButton, "Compressor on/off", "Enable or bypass the compressor");
    configureAccessibility(masterOnButton, "Master on/off", "Bypass the entire plugin");

    const std::pair<CrushJoints::LockButton*, juce::String> lockNames[] = {
        { &tubeLock, "Tube" }, { &mechLock, "Mech" }, { &cutoffLock, "Cutoff" },
        { &resLock, "Resonance" }, { &amountLock, "Amount" },
        { &volumeLock, "Volume" }, { &mixLock, "Mix" },
    };

    for (const auto& entry : lockNames)
        configureAccessibility(*entry.first, "Lock " + entry.second,
                               "Exclude " + entry.second + " from Randomize");

    int focusOrder = 1;

    for (auto* component : { static_cast<juce::Component*>(&abButtonA),
                             static_cast<juce::Component*>(&abButtonB),
                             static_cast<juce::Component*>(&copyABButton),
                             static_cast<juce::Component*>(&presetBox),
                             static_cast<juce::Component*>(&savePresetButton),
                             static_cast<juce::Component*>(&deletePresetButton),
                             static_cast<juce::Component*>(&randomizeButton),
                             static_cast<juce::Component*>(&chainStrip),
                             static_cast<juce::Component*>(&inputTrimSlider),
                             static_cast<juce::Component*>(&gainMatchButton),
                             static_cast<juce::Component*>(&tubeSlider),
                             static_cast<juce::Component*>(&mechSlider),
                             static_cast<juce::Component*>(&tubeOnButton),
                             static_cast<juce::Component*>(&tubeLock),
                             static_cast<juce::Component*>(&mechLock),
                             static_cast<juce::Component*>(&cutoffSlider),
                             static_cast<juce::Component*>(&resSlider),
                             static_cast<juce::Component*>(&lpfOnButton),
                             static_cast<juce::Component*>(&cutoffLock),
                             static_cast<juce::Component*>(&resLock),
                             static_cast<juce::Component*>(&amountSlider),
                             static_cast<juce::Component*>(&phatButton),
                             static_cast<juce::Component*>(&compOnButton),
                             static_cast<juce::Component*>(&amountLock),
                             static_cast<juce::Component*>(&volumeSlider),
                             static_cast<juce::Component*>(&mixSlider),
                             static_cast<juce::Component*>(&masterOnButton),
                             static_cast<juce::Component*>(&volumeLock),
                             static_cast<juce::Component*>(&mixLock),
                             static_cast<juce::Component*>(&inputMeter),
                             static_cast<juce::Component*>(&outputMeter) })
        component->setExplicitFocusOrder(focusOrder++);

    processorRef.addChangeListener(this);
    updateFromProcessor();
    updateModuleVisuals();
    updateMeters();
    updateGainMatchLabel();
    startTimerHz(30);

    // The window can be scaled from 80% to 150%; the content is laid out once
    // in design coordinates and transformed as a whole.
    setResizable(true, true);
    setResizeLimits(juce::roundToInt(designWidth * 0.8f),
                    juce::roundToInt(designHeight * 0.8f),
                    juce::roundToInt(designWidth * 1.5f),
                    juce::roundToInt(designHeight * 1.5f));

    if (auto* componentConstrainer = getConstrainer())
        componentConstrainer->setFixedAspectRatio(static_cast<double>(designWidth) / designHeight);

    setSize(designWidth, designHeight);
}

CrushJointsAudioProcessorEditor::~CrushJointsAudioProcessorEditor()
{
    stopTimer();
    processorRef.cancelMidiLearn();
    processorRef.removeChangeListener(this);
    setLookAndFeel(nullptr);
}

//==============================================================================
void CrushJointsAudioProcessorEditor::paint(juce::Graphics& g)
{
    // Letterbox colour around the fixed-aspect content.
    g.fillAll(juce::Colour(0xff050b14));
}

void CrushJointsAudioProcessorEditor::resized()
{
    const auto scale = juce::jmin(static_cast<float>(getWidth()) / designWidth,
                                  static_cast<float>(getHeight()) / designHeight);
    const auto visualWidth = designWidth * scale;
    const auto visualHeight = designHeight * scale;
    const auto offsetX = (static_cast<float>(getWidth()) - visualWidth) * 0.5f;
    const auto offsetY = (static_cast<float>(getHeight()) - visualHeight) * 0.5f;

    contentComponent.setBounds(juce::roundToInt(offsetX), juce::roundToInt(offsetY),
                               designWidth, designHeight);
    contentComponent.setTransform(juce::AffineTransform::scale(scale));

    layoutContent();
}

void CrushJointsAudioProcessorEditor::layoutContent()
{
    auto area = juce::Rectangle<int>(0, 0, designWidth, designHeight).reduced(12);

    auto header = area.removeFromTop(32);
    titleLabel.setBounds(header.removeFromLeft(120));

    abLabel.setBounds(header.removeFromLeft(30));
    abButtonA.setBounds(header.removeFromLeft(28).reduced(1, 0));
    abButtonB.setBounds(header.removeFromLeft(28).reduced(1, 0));
    header.removeFromLeft(6);
    copyABButton.setBounds(header.removeFromLeft(70).reduced(1, 0));
    header.removeFromLeft(10);

    presetLabel.setBounds(header.removeFromLeft(44));
    presetBox.setBounds(header.removeFromLeft(180).reduced(1, 0));
    savePresetButton.setBounds(header.removeFromLeft(64).reduced(1, 0));
    deletePresetButton.setBounds(header.removeFromLeft(64).reduced(1, 0));
    randomizeButton.setBounds(header.removeFromRight(90).reduced(1, 0));

    area.removeFromTop(8);

    auto chainRow = area.removeFromTop(28);
    chainStrip.setBounds(chainRow);
    area.removeFromTop(6);

    auto footer = area.removeFromBottom(24);
    valueReadout.setBounds(footer.reduced(1));
    area.removeFromBottom(8);

    auto layoutKnob = [](juce::Rectangle<int> knobArea,
                         juce::Label& label,
                         LockButton& lock,
                         juce::Slider& slider)
    {
        auto labelRow = knobArea.removeFromTop(18);
        lock.setBounds(labelRow.removeFromRight(20).reduced(1));
        label.setBounds(labelRow);

        const auto knobWidth = juce::jmin(knobArea.getWidth() - 8, 100);
        const auto knobHeight = juce::jmin(knobArea.getHeight() - 8, 160);
        slider.setBounds(knobArea.withSizeKeepingCentre(knobWidth, knobHeight));
    };

    auto layoutModule = [&](juce::Rectangle<int> bounds,
                            juce::GroupComponent& group,
                            juce::Label& label1,
                            LockButton& lock1,
                            juce::Slider& slider1,
                            juce::Label* label2,
                            LockButton* lock2,
                            juce::Slider* slider2,
                            juce::ToggleButton& toggle1,
                            juce::ToggleButton* toggle2,
                            juce::ToggleButton* toggle3)
    {
        group.setBounds(bounds);
        auto content = bounds.reduced(10).withTrimmedTop(20);

        const bool stackTwoToggles = toggle2 != nullptr && toggle3 == nullptr
                                     && content.getWidth() < 180;

        auto toggleArea = content.removeFromBottom(
            toggle3 != nullptr ? 84 : (stackTwoToggles ? 56 : 28));

        if (toggle3 != nullptr)
        {
            // Three switches: one full-width row each, so the labels fit.
            for (auto* toggle : { &toggle1, toggle2, toggle3 })
                toggle->setBounds(toggleArea.removeFromTop(28).withSizeKeepingCentre(
                    juce::jmin(toggleArea.getWidth(), 90), 24));
        }
        else if (stackTwoToggles)
        {
            // Narrow five-column layout: stack two switches instead of
            // truncating the labels.
            toggle1.setBounds(toggleArea.removeFromTop(28).withSizeKeepingCentre(
                juce::jmin(toggleArea.getWidth(), 90), 24));
            toggle2->setBounds(toggleArea.withSizeKeepingCentre(
                juce::jmin(toggleArea.getWidth(), 90), 24));
        }
        else if (toggle2 != nullptr)
        {
            toggle1.setBounds(toggleArea.removeFromLeft(toggleArea.getWidth() / 2).reduced(2, 0));
            toggle2->setBounds(toggleArea.reduced(2, 0));
        }
        else
        {
            toggle1.setBounds(toggleArea.withSizeKeepingCentre(
                juce::jmin(toggleArea.getWidth(), 90), 24));
        }

        if (slider2 != nullptr)
        {
            auto left = content.removeFromLeft(content.getWidth() / 2);
            layoutKnob(left.reduced(2), label1, lock1, slider1);
            layoutKnob(content.reduced(2), *label2, *lock2, *slider2);
        }
        else
        {
            layoutKnob(content.reduced(2), label1, lock1, slider1);
        }
    };

    auto columns = area;
    auto meterColumn = columns.removeFromRight(88);
    metersGroup.setBounds(meterColumn);

    auto meterContent = meterColumn.reduced(10).withTrimmedTop(20);
    auto inputArea = meterContent.removeFromLeft(meterContent.getWidth() / 2);
    inputMeter.setBounds(inputArea.reduced(2, 0));
    outputMeter.setBounds(meterContent.reduced(2, 0));

    const int columnWidth = columns.getWidth() / 5;

    auto layoutGainModule = [&](juce::Rectangle<int> bounds)
    {
        gainGroup.setBounds(bounds);
        auto content = bounds.reduced(10).withTrimmedTop(20);

        auto toggleArea = content.removeFromBottom(28);
        gainMatchButton.setBounds(toggleArea.withSizeKeepingCentre(
            juce::jmin(toggleArea.getWidth(), 90), 24));

        auto statusArea = content.removeFromBottom(18);
        gainMatchLabel.setBounds(statusArea);

        auto labelRow = content.removeFromTop(18);
        inputTrimLabel.setBounds(labelRow);

        const auto knobWidth = juce::jmin(content.getWidth() - 8, 100);
        const auto knobHeight = juce::jmin(content.getHeight() - 8, 160);
        inputTrimSlider.setBounds(content.withSizeKeepingCentre(knobWidth, knobHeight));
    };

    layoutGainModule(columns.removeFromLeft(columnWidth));

    layoutModule(columns.removeFromLeft(columnWidth), distortionGroup,
                 tubeLabel, tubeLock, tubeSlider,
                 &mechLabel, &mechLock, &mechSlider,
                 tubeOnButton, nullptr, nullptr);

    layoutModule(columns.removeFromLeft(columnWidth), filterGroup,
                 cutoffLabel, cutoffLock, cutoffSlider,
                 &resLabel, &resLock, &resSlider,
                 lpfOnButton, nullptr, nullptr);

    layoutModule(columns.removeFromLeft(columnWidth), compressorGroup,
                 amountLabel, amountLock, amountSlider,
                 nullptr, nullptr, nullptr,
                 compOnButton, &phatButton, nullptr);

    layoutModule(columns, masterGroup,
                 volumeLabel, volumeLock, volumeSlider,
                 &mixLabel, &mixLock, &mixSlider,
                 masterOnButton, nullptr, nullptr);
}

//==============================================================================
void CrushJointsAudioProcessorEditor::changeListenerCallback(juce::ChangeBroadcaster*)
{
    updateFromProcessor();
    updateModuleVisuals();
    applyKnobDragMode();
}

void CrushJointsAudioProcessorEditor::timerCallback()
{
    updateModuleVisuals();
    updateMeters();
    updateGainMatchLabel();
}

void CrushJointsAudioProcessorEditor::updateGainMatchLabel()
{
    if (gainMatchButton.getToggleState())
        gainMatchLabel.setText("MATCH " + juce::String(processorRef.getGainMatchDb(), 1) + " dB",
                               juce::dontSendNotification);
    else
        gainMatchLabel.setText("MATCH OFF", juce::dontSendNotification);
}

void CrushJointsAudioProcessorEditor::applyKnobDragMode()
{
    const auto style = processorRef.getKnobDragMode() == 0
                           ? juce::Slider::RotaryVerticalDrag
                           : juce::Slider::Rotary;

    for (auto* slider : { &inputTrimSlider, &tubeSlider, &mechSlider, &cutoffSlider,
                          &resSlider, &amountSlider, &volumeSlider, &mixSlider })
        slider->setSliderStyle(style);
}

void CrushJointsAudioProcessorEditor::showKnobMenu(CrushJoints::KnobSlider& slider,
                                                   const juce::String& parameterID)
{
    juce::PopupMenu menu;
    menu.addSectionHeader("Knob mode");
    menu.addItem(1, "Linear", true, processorRef.getKnobDragMode() == 0);
    menu.addItem(2, "Circular", true, processorRef.getKnobDragMode() == 1);
    menu.addSeparator();

    const int controller = processorRef.getMidiCCForParameter(parameterID);
    const bool learning = processorRef.getMidiLearnTarget() >= 0;

    if (learning)
        menu.addItem(6, "Cancel MIDI Learn");
    else
        menu.addItem(3, "MIDI Learn");

    if (controller >= 0)
        menu.addItem(4, "Clear MIDI Mapping (CC " + juce::String(controller) + ")");

    menu.addItem(5, "Clear All MIDI Mappings");

    juce::Component::SafePointer<CrushJointsAudioProcessorEditor> safeThis(this);

    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&slider),
                       [safeThis, parameterID](int result)
                       {
                           if (safeThis == nullptr)
                               return;

                           switch (result)
                           {
                               case 1:
                                   safeThis->processorRef.setKnobDragMode(0);
                                   safeThis->applyKnobDragMode();
                                   break;

                               case 2:
                                   safeThis->processorRef.setKnobDragMode(1);
                                   safeThis->applyKnobDragMode();
                                   break;

                               case 3:
                                   safeThis->processorRef.startMidiLearn(parameterID);
                                   safeThis->valueReadout.setText("MIDI learn: move a CC",
                                                                  juce::dontSendNotification);
                                   break;

                               case 4:
                                   safeThis->processorRef.clearMidiMapping(parameterID);
                                   safeThis->valueReadout.setText("MIDI mapping cleared",
                                                                  juce::dontSendNotification);
                                   break;

                               case 5:
                                   safeThis->processorRef.clearAllMidiMappings();
                                   safeThis->valueReadout.setText("All MIDI mappings cleared",
                                                                  juce::dontSendNotification);
                                   break;

                               case 6:
                                   safeThis->processorRef.cancelMidiLearn();
                                   break;

                               default:
                                   break;
                           }
                       });
}

void CrushJointsAudioProcessorEditor::updateMeters()
{
    const auto input = processorRef.getInputLevels();
    const auto output = processorRef.getOutputLevels();

    inputMeter.setLevel(input.peak);
    inputMeter.setClipped(input.clipped);
    outputMeter.setLevel(output.peak);
    outputMeter.setClipped(output.clipped);
}

void CrushJointsAudioProcessorEditor::updateModuleVisuals()
{
    const bool masterOn = masterOnButton.getToggleState();

    auto apply = [masterOn](std::initializer_list<juce::Component*> components, bool moduleOn)
    {
        const float alpha = (masterOn && moduleOn) ? 1.0f : 0.38f;

        for (auto* component : components)
            component->setAlpha(alpha);
    };

    apply({ &gainGroup, &inputTrimLabel, &inputTrimSlider }, true);

    apply({ &distortionGroup, &tubeLabel, &mechLabel, &tubeSlider,
            &mechSlider, &tubeLock, &mechLock },
          tubeOnButton.getToggleState());

    apply({ &filterGroup, &cutoffLabel, &resLabel, &cutoffSlider,
            &resSlider, &cutoffLock, &resLock },
          lpfOnButton.getToggleState());

    apply({ &compressorGroup, &amountLabel, &amountSlider, &amountLock, &phatButton },
          compOnButton.getToggleState());

    apply({ &masterGroup, &volumeLabel, &mixLabel, &volumeSlider,
            &mixSlider, &volumeLock, &mixLock },
          true);

    // The module switches stay bright so they remain easy to find and click.
    gainMatchButton.setAlpha(1.0f);
    gainMatchLabel.setAlpha(masterOn ? 1.0f : 0.38f);

    const bool volumeEnabled = masterOn && ! gainMatchButton.getToggleState();
    volumeSlider.setEnabled(volumeEnabled);
    volumeLock.setEnabled(volumeEnabled);
    volumeSlider.setAlpha(volumeEnabled ? 1.0f : 0.38f);
    volumeLock.setAlpha(volumeEnabled ? 1.0f : 0.38f);
    volumeLabel.setAlpha(volumeEnabled ? 1.0f : 0.38f);

    tubeOnButton.setAlpha(1.0f);
    lpfOnButton.setAlpha(1.0f);
    compOnButton.setAlpha(1.0f);
    phatButton.setAlpha(masterOn && compOnButton.getToggleState() ? 1.0f : 0.38f);
    masterOnButton.setAlpha(1.0f);
}

void CrushJointsAudioProcessorEditor::updateFromProcessor()
{
    updatingPresetBox = true;
    presetBox.clear(juce::dontSendNotification);

    const int numPresets = processorRef.getNumPrograms();

    const auto addCategory = [this, numPresets](CrushJoints::PresetCategory category,
                                                const juce::String& heading)
    {
        int count = 0;

        for (int i = 0; i < numPresets; ++i)
            if (processorRef.getPresetCategory(i) == category)
                ++count;

        if (count == 0)
            return;

        presetBox.addSectionHeading(heading);

        for (int i = 0; i < numPresets; ++i)
            if (processorRef.getPresetCategory(i) == category)
                presetBox.addItem(processorRef.getProgramName(i), i + 1);
    };

    // Default sits outside the groups, at the top of the selector.
    for (int i = 0; i < numPresets; ++i)
    {
        if (processorRef.getPresetCategory(i) == CrushJoints::PresetCategory::defaultPreset)
        {
            presetBox.addItem(processorRef.getProgramName(i), i + 1);
            break;
        }
    }

    addCategory(CrushJoints::PresetCategory::legacy, "Legacy / Original");
    addCategory(CrushJoints::PresetCategory::crushClone, "CrushClone");

    int userPresetCount = 0;

    for (int i = 0; i < numPresets; ++i)
        if (processorRef.isUserPreset(i))
            ++userPresetCount;

    if (userPresetCount == 0)
        presetBox.addSectionHeading("User - none saved yet");
    else
        addCategory(CrushJoints::PresetCategory::user, "User");

    chainStrip.setOrder(processorRef.getChainOrder());

    const int currentProgram = processorRef.getCurrentProgram();
    presetBox.setSelectedId(juce::jlimit(1, juce::jmax(1, numPresets), currentProgram + 1),
                            juce::dontSendNotification);
    updatingPresetBox = false;

    const int activeSlot = processorRef.getActiveABSlot();
    abButtonA.setToggleState(activeSlot == 0, juce::dontSendNotification);
    abButtonB.setToggleState(activeSlot == 1, juce::dontSendNotification);
    copyABButton.setButtonText(activeSlot == 0 ? "A -> B" : "B -> A");

    deletePresetButton.setEnabled(processorRef.isUserPreset(currentProgram));
    if (processorRef.getMidiLearnTarget() >= 0)
    {
        // Keep the armed hint visible across the change broadcasts caused by
        // startMidiLearn and unrelated parameter updates.
        valueReadout.setText("MIDI learn: move a CC", juce::dontSendNotification);
    }
    else
    {
        const int learnedCC = processorRef.takeLastLearnedCC();

        if (learnedCC >= 0)
            valueReadout.setText("MIDI learn: CC " + juce::String(learnedCC) + " assigned",
                                 juce::dontSendNotification);
        else
            valueReadout.setText("Preset: " + processorRef.getProgramName(currentProgram),
                                 juce::dontSendNotification);
    }

    const bool yoloRandomize = processorRef.isYoloRandomizeEnabled();

    randomizeButton.setTooltip(
        yoloRandomize
            ? "Randomise all unlocked parameters in YOLO mode (right-click to change)"
            : "Randomise all unlocked continuous parameters in safe ranges "
              "(right-click for YOLO mode)");
    randomizeButton.setDescription(
        yoloRandomize
            ? "YOLO mode is on: randomise without safe ranges"
            : "Randomise all unlocked continuous parameters in safe ranges");
    randomizeButton.setToggleState(yoloRandomize, juce::dontSendNotification);

    updateModuleVisuals();

    const std::pair<LockButton*, int> locks[] = {
        { &tubeLock,   CrushJointsAudioProcessor::lockableTube },
        { &mechLock,   CrushJointsAudioProcessor::lockableMech },
        { &cutoffLock, CrushJointsAudioProcessor::lockableCutoff },
        { &resLock,    CrushJointsAudioProcessor::lockableRes },
        { &amountLock, CrushJointsAudioProcessor::lockableAmount },
        { &volumeLock, CrushJointsAudioProcessor::lockableVolume },
        { &mixLock,    CrushJointsAudioProcessor::lockableMix },
    };

    for (const auto& entry : locks)
        entry.first->setToggleState(processorRef.isParameterLocked(entry.second),
                                    juce::dontSendNotification);
}

void CrushJointsAudioProcessorEditor::showSavePresetDialog()
{
    const int currentProgram = processorRef.getCurrentProgram();
    auto defaultName = processorRef.getProgramName(currentProgram);

    if (! processorRef.isUserPreset(currentProgram))
        defaultName += " Copy";

    auto* window = new juce::AlertWindow("Save Preset",
                                         "Save the current settings as a user preset:",
                                         juce::MessageBoxIconType::NoIcon);
    window->addTextEditor("name", defaultName, "Name:");
    window->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
    window->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));

    juce::Component::SafePointer<CrushJointsAudioProcessorEditor> safeThis(this);

    window->enterModalState(true,
                            juce::ModalCallbackFunction::create([safeThis, window](int result)
                            {
                                if (result != 1 || safeThis == nullptr)
                                    return;

                                const auto name = window->getTextEditorContents("name");

                                if (safeThis->processorRef.saveUserPreset(name) < 0)
                                {
                                    juce::AlertWindow::showMessageBoxAsync(
                                        juce::MessageBoxIconType::WarningIcon,
                                        "Save Preset",
                                        "Could not save the preset. Check that the name is not "
                                        "empty and that the preset folder is writable.");
                                }
                            }),
                            true);
}

void CrushJointsAudioProcessorEditor::showDeletePresetDialog()
{
    const int currentProgram = processorRef.getCurrentProgram();

    if (! processorRef.isUserPreset(currentProgram))
        return;

    const auto name = processorRef.getProgramName(currentProgram);

    juce::Component::SafePointer<CrushJointsAudioProcessorEditor> safeThis(this);

    juce::AlertWindow::showOkCancelBox(
        juce::MessageBoxIconType::QuestionIcon,
        "Delete Preset",
        "Delete user preset \"" + name + "\"?",
        "Delete",
        "Cancel",
        this,
        juce::ModalCallbackFunction::create([safeThis, currentProgram](int result)
        {
            if (result != 0 && safeThis != nullptr)
                safeThis->processorRef.deleteUserPreset(currentProgram);
        }));
}
