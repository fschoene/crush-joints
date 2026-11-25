#include "PluginEditor.h"
#include "GUI/PresetSearchPanel.h"

namespace
{
    constexpr int designWidth = 860;
    constexpr int designHeight = 440;

    void configureKnob(juce::Slider& slider, const juce::String& tooltip)
    {
        slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        slider.setTooltip(tooltip + " (double-click to reset)");
        slider.setName(tooltip);
    }

    void configureToggle(juce::ToggleButton& button, const juce::String& text)
    {
        button.setButtonText(text);
        button.setTooltip(text);
    }

    void configureLabel(juce::Label& label, const juce::String& text)
    {
        label.setText(text.toUpperCase(), juce::dontSendNotification);
        label.setFont(CrushJoints::uiLabelFont());
        label.setJustificationType(juce::Justification::centred);
        label.setInterceptsMouseClicks(false, false);
    }
}

//==============================================================================
void CrushJointsAudioProcessorEditor::ContentComponent::paint(juce::Graphics& g)
{
    owner.paintContentBackground(g);
}

//==============================================================================
CrushJointsAudioProcessorEditor::CrushJointsAudioProcessorEditor(CrushJointsAudioProcessor& p)
    : AudioProcessorEditor(&p), processorRef(p), apvts(p.getAPVTS()),
      contentComponent(*this),
      gainFoot(CrushJoints::ModuleFoot::Kind::gain, p),
      distortionFoot(CrushJoints::ModuleFoot::Kind::distortion, p),
      filterFoot(CrushJoints::ModuleFoot::Kind::filter, p),
      compressorFoot(CrushJoints::ModuleFoot::Kind::compressor, p),
      masterFoot(CrushJoints::ModuleFoot::Kind::master, p)
{
    appliedStyle = p.getUiStyle();
    lookAndFeel.setStyle(appliedStyle);
    setLookAndFeel(&lookAndFeel);

    contentComponent.setOpaque(true);
    addAndMakeVisible(contentComponent);

    // A small cached tile for the duotone paper grain.
    grainImage = juce::Image(juce::Image::ARGB, 64, 64, true);
    {
        juce::Graphics grainGraphics(grainImage);
        juce::Random random(0x5eed1234);

        for (int i = 0; i < 160; ++i)
        {
            grainGraphics.setColour(lookAndFeel.getTokens().ink.withAlpha(0.055f));
            grainGraphics.fillRect(random.nextInt(64), random.nextInt(64), 1, 1);
        }
    }

    // ---- Title ---------------------------------------------------------------
    titleLabel.setText("CRUSHJOINTS", juce::dontSendNotification);
    titleLabel.setFont(CrushJoints::uiWordmarkFont(22.0f));
    titleLabel.setJustificationType(juce::Justification::centredLeft);
    titleLabel.setColour(juce::Label::textColourId, lookAndFeel.getTokens().ink);
    addToContent(titleLabel);

    // ---- A/B controls --------------------------------------------------------
    abLabel.setText("A/B", juce::dontSendNotification);
    abLabel.setFont(CrushJoints::uiLabelFont());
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
    presetLabel.setText("PATCH", juce::dontSendNotification);
    presetLabel.setFont(CrushJoints::uiLabelFont());
    presetLabel.setJustificationType(juce::Justification::centredRight);
    addToContent(presetLabel);

    presetBox.onChange = [this]
    {
        if (updatingPresetBox)
            return;

        const auto index = presetBox.getSelectedId() - 1;

        if (index >= 0)
            processorRef.selectProgram(index);
    };
    presetBox.onShowPopup = [this] { showPresetMenu(); };
    presetBox.setTooltip("Choose a preset by bank, search presets or manage favourites");
    addToContent(presetBox);

    savePresetButton.setButtonText("Save...");
    savePresetButton.setTooltip("Save the current settings as a user preset");
    savePresetButton.onClick = [this] { showSavePresetDialog(); };
    addToContent(savePresetButton);

    deletePresetButton.setButtonText("Delete");
    deletePresetButton.setTooltip("Delete the selected user preset");
    deletePresetButton.onClick = [this] { showDeletePresetDialog(); };
    addToContent(deletePresetButton);

    styleButton.setButtonText("STYLE");
    styleButton.setComponentID("style");
    styleButton.setTooltip("Switch to the duotone skin");
    styleButton.onClick = [this]
    {
        const auto next = processorRef.getUiStyle() == CrushJoints::UiStyle::risograph
                              ? CrushJoints::UiStyle::duotone
                              : CrushJoints::UiStyle::risograph;
        processorRef.setUiStyle(next);
        applyUiStyle();
        footerBar.setMessage(next == CrushJoints::UiStyle::duotone
                                 ? "Style: duotone"
                                 : "Style: risograph");
    };
    addToContent(styleButton);

    randomizeButton.setComponentID("randomize");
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

    // ---- Footer readout ------------------------------------------------------
    footerBar.setMessage("Preset: Default");
    footerBar.setStatus("Ready");
    addToContent(footerBar);

    metersGroup.setText("LEVELS");
    addToContent(metersGroup);

    inputMeter.setLabel("IN");
    outputMeter.setLabel("OUT");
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

    auto configureValue = [this](juce::Label& label, juce::Slider& slider)
    {
        label.setFont(CrushJoints::uiValueFont());
        label.setJustificationType(juce::Justification::centred);
        label.getProperties().set("valueBox", true);
        label.setEditable(true, true, false);
        label.setInterceptsMouseClicks(true, false);
        label.setMouseCursor(juce::MouseCursor::IBeamCursor);
        juce::Component::SafePointer<juce::Slider> safeSlider(&slider);
        label.onEditorHide = [&label, safeSlider]
        {
            if (safeSlider == nullptr)
                return;

            const auto text = label.getText().trim();
            const auto first = text.isNotEmpty() ? text[0] : 0;
            const bool looksNumeric = text.containsAnyOf("0123456789")
                                      && (first == '-' || first == '+' || first == '.'
                                          || (first >= '0' && first <= '9'));

            if (! looksNumeric)
            {
                label.setText(safeSlider->getTextFromValue(safeSlider->getValue()),
                              juce::dontSendNotification);
                return;
            }

            const auto value = safeSlider->getValueFromText(text);
            safeSlider->setValue(value, juce::sendNotificationSync);
        };
        label.setText(slider.getTextFromValue(slider.getValue()),
                      juce::dontSendNotification);
        addToContent(label);
    };

    // ---- Gain staging --------------------------------------------------------
    gainGroup.setText("GAIN");
    addToContent(gainGroup);

    configureKnob(inputTrimSlider, "Input gain before the effect chain");
    configureLabel(inputTrimLabel, "INPUT");
    configureValue(inputTrimValue, inputTrimSlider);
    addToContent(inputTrimSlider);
    addToContent(inputTrimLabel);

    configureToggle(gainMatchButton, "MATCH");
    gainMatchButton.setTooltip("Match the output level to the input level");
    addToContent(gainMatchButton);

    gainMatchLabel.setFont(CrushJoints::uiLabelFont());
    gainMatchLabel.setJustificationType(juce::Justification::centred);
    gainMatchLabel.setColour(juce::Label::textColourId, lookAndFeel.getTokens().dimInk);
    gainMatchLabel.setText("MATCH OFF", juce::dontSendNotification);
    addToContent(gainMatchLabel);

    inputTrimAttachment = std::make_unique<SliderAttachment>(apvts, "input_trim", inputTrimSlider);
    gainMatchButton.getProperties().set("labelFirst", true);
    gainMatchAttachment = std::make_unique<ButtonAttachment>(apvts, "gain_match", gainMatchButton);

    // ---- Distortion ----------------------------------------------------------
    distortionGroup.setText("DISTORTION");
    addToContent(distortionGroup);

    configureKnob(tubeSlider, "Tube drive");
    configureKnob(mechSlider, "Mech drive");
    configureLabel(tubeLabel, "TUBE");
    configureLabel(mechLabel, "MECH");
    configureValue(tubeValue, tubeSlider);
    configureValue(mechValue, mechSlider);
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
    configureValue(cutoffValue, cutoffSlider);
    configureValue(resValue, resSlider);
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
    configureValue(amountValue, amountSlider);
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
    configureValue(volumeValue, volumeSlider);
    configureValue(mixValue, mixSlider);
    addToContent(volumeSlider);
    addToContent(mixSlider);
    addToContent(volumeLabel);
    addToContent(mixLabel);

    configureToggle(masterOnButton, "ON");
    addToContent(masterOnButton);

    volumeAttachment   = std::make_unique<SliderAttachment>(apvts, "volume", volumeSlider);
    mixAttachment      = std::make_unique<SliderAttachment>(apvts, "mix", mixSlider);
    masterOnAttachment = std::make_unique<ButtonAttachment>(apvts, "master_on", masterOnButton);

    // ---- Module activity strips ---------------------------------------------
    distortionFoot.setParameters(apvts.getParameter("tube"), apvts.getParameter("mech"));
    filterFoot.setParameters(apvts.getParameter("cutoff"), apvts.getParameter("res"));
    compressorFoot.setParameters(apvts.getParameter("amount"));
    masterFoot.setParameters(apvts.getParameter("mix"));

    for (auto* foot : { &gainFoot, &distortionFoot, &filterFoot, &compressorFoot, &masterFoot })
        addToContent(*foot);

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

        return juce::String(value, 1);
    };
    volumeSlider.updateText();

    inputTrimSlider.textFromValueFunction = [](double value)
    {
        if (std::abs(value) < 0.05)
            value = 0.0;

        return juce::String(value, 1);
    };
    inputTrimSlider.updateText();

    auto hookReadout = [this](juce::Slider& slider, juce::Label& valueLabel,
                              const juce::String& name)
    {
        slider.onValueChange = [this, &slider, &valueLabel, name]
        {
            valueLabel.setText(slider.getTextFromValue(slider.getValue()),
                               juce::dontSendNotification);

            if (slider.isMouseButtonDown() || slider.isMouseOverOrDragging())
                footerBar.setMessage(name + ": " + slider.getTextFromValue(slider.getValue()));
        };

        valueLabel.setText(slider.getTextFromValue(slider.getValue()),
                           juce::dontSendNotification);
    };

    auto hookToggleReadout = [this](juce::ToggleButton& button, const juce::String& name)
    {
        button.onClick = [this, &button, name]
        {
            footerBar.setMessage(name + ": " + (button.getToggleState() ? "ON" : "OFF"));
        };

        button.onStateChange = [this] { updateModuleVisuals(); };
    };

    hookToggleReadout(gainMatchButton, "GAIN MATCH");
    hookToggleReadout(tubeOnButton, "DISTORTION");
    hookToggleReadout(lpfOnButton, "FILTER");
    hookToggleReadout(compOnButton, "COMPRESSOR");
    hookToggleReadout(phatButton, "PHAT");
    hookToggleReadout(masterOnButton, "MASTER");

    hookReadout(inputTrimSlider, inputTrimValue, "INPUT");
    hookReadout(tubeSlider, tubeValue, "TUBE");
    hookReadout(mechSlider, mechValue, "MECH");
    hookReadout(cutoffSlider, cutoffValue, "CUTOFF");
    hookReadout(resSlider, resValue, "RES");
    hookReadout(amountSlider, amountValue, "AMOUNT");
    hookReadout(volumeSlider, volumeValue, "VOLUME");
    hookReadout(mixSlider, mixValue, "MIX");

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
    footerBar.setTitle("Value readout");
    footerBar.setDescription("Current preset, MIDI learn state or adjusted parameter value");

    configureAccessibility(abButtonA, "A/B slot A", "Select A/B snapshot A");
    configureAccessibility(abButtonB, "A/B slot B", "Select A/B snapshot B");
    configureAccessibility(copyABButton, "Copy A/B slot", "Copy the active A/B snapshot to the other slot");
    configureAccessibility(presetBox, "Preset",
                           "Select a preset by bank, search presets or manage favourites");
    configureAccessibility(savePresetButton, "Save preset", "Save the current settings as a user preset");
    configureAccessibility(deletePresetButton, "Delete preset", "Delete the selected user preset");
    configureAccessibility(styleButton, "Style",
                           "Switch between the risograph and duotone skins");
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
                             static_cast<juce::Component*>(&styleButton),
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
    refreshThemeColours();
    updateFromProcessor();
    updateModuleVisuals();
    updateMeters();
    updateGainMatchLabel();
    updateFooterStatus();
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
    g.fillAll(lookAndFeel.getTokens().paper2.darker(0.12f));
}

void CrushJointsAudioProcessorEditor::paintContentBackground(juce::Graphics& g)
{
    const auto& t = lookAndFeel.getTokens();

    g.fillAll(t.paper);

    for (const auto& bounds : moduleBounds)
        if (! bounds.isEmpty())
        {
            g.setColour(t.ink.withAlpha(t.shadowAlpha));
            g.fillRoundedRectangle(bounds.toFloat().translated(t.shadowOffset, t.shadowOffset),
                                   t.cornerRadius);
        }

    g.setColour(t.ink.withAlpha(t.ruleOpacity));
    g.fillRect(headerRule);
    g.fillRect(chainRule);

    g.setColour(t.ink.withAlpha(0.30f));
    g.fillRect(headerDivider);

    g.setColour(t.ink.withAlpha(t.gridOpacity));

    for (const auto& divider : moduleDividers)
        g.fillRect(divider);

    if (t.grain && grainImage.isValid())
    {
        g.setTiledImageFill(grainImage, 0, 0, 1.0f);
        g.fillAll();
    }

    g.setColour(t.ink);
    g.drawRect(getLocalBounds().toFloat().reduced(1.5f), 3.0f);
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

    // ---- Header --------------------------------------------------------------
    auto header = area.removeFromTop(34);
    titleLabel.setBounds(header.removeFromLeft(170));
    header.removeFromLeft(8);

    abLabel.setBounds(header.removeFromLeft(30));
    abButtonA.setBounds(header.removeFromLeft(28).withSizeKeepingCentre(28, 30));
    abButtonB.setBounds(header.removeFromLeft(28).withSizeKeepingCentre(28, 30));
    header.removeFromLeft(6);
    copyABButton.setBounds(header.removeFromLeft(48).withSizeKeepingCentre(48, 30));
    header.removeFromLeft(8);

    headerDivider = juce::Rectangle<int>(header.getX(), header.getY() + 6, 1, 22);
    header.removeFromLeft(8);

    presetLabel.setBounds(header.removeFromLeft(40));
    header.removeFromLeft(4);
    presetBox.setBounds(header.removeFromLeft(146).withSizeKeepingCentre(146, 30));
    header.removeFromLeft(4);
    savePresetButton.setBounds(header.removeFromLeft(54).withSizeKeepingCentre(54, 30));
    header.removeFromLeft(4);
    deletePresetButton.setBounds(header.removeFromLeft(54).withSizeKeepingCentre(54, 30));

    randomizeButton.setBounds(header.removeFromRight(86).withSizeKeepingCentre(86, 30));
    header.removeFromRight(4);
    styleButton.setBounds(header.removeFromRight(74).withSizeKeepingCentre(74, 30));

    // ---- Rules and chain -----------------------------------------------------
    area.removeFromTop(4);
    headerRule = area.removeFromTop(3);
    area.removeFromTop(4);
    chainStrip.setBounds(area.removeFromTop(30));
    area.removeFromTop(4);
    chainRule = area.removeFromTop(3);
    area.removeFromTop(6);

    auto footer = area.removeFromBottom(26);
    area.removeFromBottom(6);
    footerBar.setBounds(footer);

    // ---- Modules -------------------------------------------------------------
    constexpr int gap = 8;
    auto metersColumn = area.removeFromRight(86);
    area.removeFromRight(gap);

    const int available = area.getWidth() - gap * 4;
    const int gainWidth = juce::roundToInt(static_cast<float>(available) * 1.12f / 5.12f);
    const int otherWidth = (available - gainWidth) / 4;

    auto gainBounds = area.removeFromLeft(gainWidth);
    area.removeFromLeft(gap);
    auto distortionBounds = area.removeFromLeft(otherWidth);
    area.removeFromLeft(gap);
    auto filterBounds = area.removeFromLeft(otherWidth);
    area.removeFromLeft(gap);
    auto compressorBounds = area.removeFromLeft(otherWidth);
    area.removeFromLeft(gap);
    auto masterBounds = area;

    moduleBounds[0] = gainBounds;
    moduleBounds[1] = distortionBounds;
    moduleBounds[2] = filterBounds;
    moduleBounds[3] = compressorBounds;
    moduleBounds[4] = masterBounds;
    moduleBounds[5] = metersColumn;

    moduleDividers[0] = { gainBounds.getRight() + 3, area.getY(), 1, area.getHeight() };
    moduleDividers[1] = { distortionBounds.getRight() + 3, area.getY(), 1, area.getHeight() };
    moduleDividers[2] = { filterBounds.getRight() + 3, area.getY(), 1, area.getHeight() };
    moduleDividers[3] = { compressorBounds.getRight() + 3, area.getY(), 1, area.getHeight() };
    moduleDividers[4] = { masterBounds.getRight() + 3, area.getY(), 1, area.getHeight() };

    struct KnobUi
    {
        juce::Label* label;
        LockButton* lock;
        juce::Slider* slider;
        juce::Label* value;
        bool big;
    };

    auto layoutKnob = [](juce::Rectangle<int> cellArea, KnobUi knob)
    {
        const int knobSize = knob.big ? 92 : 56;
        const int labelWidth = 42;
        const int lockWidth = knob.lock != nullptr ? 13 : 0;
        const int lockGap = knob.lock != nullptr ? 2 : 0;
        const int cellHeight = knobSize + 2 + 14 + 4 + 20;

        const int knobOffset = knob.big ? 0 : (92 - 56) / 2;
        auto cell = cellArea.withHeight(juce::jmin(cellArea.getHeight(), cellHeight));
        cell.setY(cellArea.getY() + knobOffset);

        auto knobArea = cell.removeFromTop(knobSize);
        knob.slider->setBounds(knobArea.withSizeKeepingCentre(knobSize, knobSize));

        cell.removeFromTop(2);
        auto labelRow = cell.removeFromTop(14);
        auto row = labelRow.withSizeKeepingCentre(labelWidth + lockGap + lockWidth, 14);
        knob.label->setBounds(row.removeFromLeft(labelWidth));

        if (knob.lock != nullptr)
        {
            row.removeFromLeft(lockGap);
            knob.lock->setBounds(row.removeFromLeft(lockWidth).withSizeKeepingCentre(13, 13));
        }

        cell.removeFromTop(4);
        auto valueRow = cell.removeFromTop(20);
        knob.value->setBounds(valueRow.withSizeKeepingCentre(
            juce::jmin(64, valueRow.getWidth()), 20));
    };

    auto layoutGainModule = [&](juce::Rectangle<int> bounds)
    {
        gainGroup.setBounds(bounds);
        auto interior = bounds.reduced(10);
        interior.removeFromTop(16);

        auto footArea = interior.removeFromBottom(40);
        gainFoot.setBounds(footArea);

        // Align Match with the compressor's On row, which sits one switch
        // row higher than Phat.
        interior.removeFromBottom(28);

        auto statusRow = interior.removeFromBottom(16);
        gainMatchLabel.setBounds(statusRow);

        auto toggleRow = interior.removeFromBottom(24);
        gainMatchButton.setBounds(toggleRow.withSizeKeepingCentre(
            toggleRow.getWidth(), 24));

        layoutKnob(interior, { &inputTrimLabel, nullptr, &inputTrimSlider, &inputTrimValue, true });
    };

    auto layoutModule = [&](juce::Rectangle<int> bounds,
                            juce::GroupComponent& group,
                            KnobUi knob1,
                            KnobUi* knob2,
                            juce::ToggleButton& toggle1,
                            juce::ToggleButton* toggle2,
                            bool twoToggleRows,
                            CrushJoints::ModuleFoot& foot)
    {
        group.setBounds(bounds);
        auto interior = bounds.reduced(10);
        interior.removeFromTop(16);

        auto footArea = interior.removeFromBottom(40);
        foot.setBounds(footArea);

        // Keep the bottom switch row at the same height as the Gain MATCH
        // row, whose status line occupies this strip.
        interior.removeFromBottom(16);

        if (! twoToggleRows)
            interior.removeFromBottom(28);

        if (twoToggleRows)
        {
            auto secondRow = interior.removeFromBottom(24);
            toggle2->setBounds(secondRow.withSizeKeepingCentre(
                juce::jmin(secondRow.getWidth(), 100), 24));

            interior.removeFromBottom(4);

            auto firstRow = interior.removeFromBottom(24);
            toggle1.setBounds(firstRow.withSizeKeepingCentre(
                juce::jmin(firstRow.getWidth(), 100), 24));
        }
        else
        {
            auto toggleRow = interior.removeFromBottom(24);
            toggle1.setBounds(toggleRow.withSizeKeepingCentre(
                juce::jmin(toggleRow.getWidth(), 100), 24));
        }

        if (knob2 != nullptr)
        {
            auto left = interior.removeFromLeft(interior.getWidth() / 2);
            layoutKnob(left.reduced(2, 0), knob1);
            layoutKnob(interior.reduced(2, 0), *knob2);
        }
        else
        {
            layoutKnob(interior, knob1);
        }
    };

    KnobUi tubeUi { &tubeLabel, &tubeLock, &tubeSlider, &tubeValue, false };
    KnobUi mechUi { &mechLabel, &mechLock, &mechSlider, &mechValue, false };
    KnobUi cutoffUi { &cutoffLabel, &cutoffLock, &cutoffSlider, &cutoffValue, false };
    KnobUi resUi { &resLabel, &resLock, &resSlider, &resValue, false };
    KnobUi amountUi { &amountLabel, &amountLock, &amountSlider, &amountValue, true };
    KnobUi volumeUi { &volumeLabel, &volumeLock, &volumeSlider, &volumeValue, false };
    KnobUi mixUi { &mixLabel, &mixLock, &mixSlider, &mixValue, false };

    layoutGainModule(gainBounds);

    layoutModule(distortionBounds, distortionGroup,
                 tubeUi, &mechUi, tubeOnButton, nullptr, false, distortionFoot);

    layoutModule(filterBounds, filterGroup,
                 cutoffUi, &resUi, lpfOnButton, nullptr, false, filterFoot);

    layoutModule(compressorBounds, compressorGroup,
                 amountUi, nullptr, compOnButton, &phatButton, true, compressorFoot);

    layoutModule(masterBounds, masterGroup,
                 volumeUi, &mixUi, masterOnButton, nullptr, false, masterFoot);

    // ---- Levels --------------------------------------------------------------
    metersGroup.setBounds(metersColumn);
    auto meterContent = metersColumn.reduced(10);
    meterContent.removeFromTop(16);

    auto inputArea = meterContent.removeFromLeft((meterContent.getWidth() - gap) / 2);
    meterContent.removeFromLeft(gap);
    inputMeter.setBounds(inputArea);
    outputMeter.setBounds(meterContent);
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
    updateFooterStatus();

    for (auto* foot : { &gainFoot, &distortionFoot, &filterFoot, &compressorFoot, &masterFoot })
        foot->tick();

    if (midiLearnSlider != nullptr)
        midiLearnSlider->repaint();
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
    menu.addItem(7, "Type value...");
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
    juce::Component::SafePointer<CrushJoints::KnobSlider> safeSlider(&slider);

    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&slider),
                       [safeThis, safeSlider, parameterID](int result)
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
                                   safeThis->updateMidiLearnHighlight();
                                   safeThis->footerBar.setMessage("MIDI learn: move a CC");
                                   break;

                               case 4:
                                   safeThis->processorRef.clearMidiMapping(parameterID);
                                   safeThis->footerBar.setMessage("MIDI mapping cleared");
                                   break;

                               case 5:
                                   safeThis->processorRef.clearAllMidiMappings();
                                   safeThis->footerBar.setMessage("All MIDI mappings cleared");
                                   break;

                               case 6:
                                   safeThis->processorRef.cancelMidiLearn();
                                   safeThis->updateMidiLearnHighlight();
                                   break;

                               case 7:
                                   if (safeSlider != nullptr)
                                       safeThis->showValueEntry(*safeSlider);
                                   break;

                               default:
                                   break;
                           }
                       });
}

void CrushJointsAudioProcessorEditor::showValueEntry(CrushJoints::KnobSlider& slider)
{
    auto* window = new juce::AlertWindow("Set value",
                                         slider.getName(),
                                         juce::MessageBoxIconType::NoIcon);
    window->addTextEditor("value", slider.getTextFromValue(slider.getValue()), "Value:");
    window->addButton("OK", 1, juce::KeyPress(juce::KeyPress::returnKey));
    window->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));

    juce::Component::SafePointer<CrushJointsAudioProcessorEditor> safeThis(this);
    juce::Component::SafePointer<CrushJoints::KnobSlider> safeSlider(&slider);

    window->enterModalState(true,
                            juce::ModalCallbackFunction::create(
                                [safeThis, safeSlider, window](int result)
                                {
                                    if (result != 1 || safeThis == nullptr || safeSlider == nullptr)
                                        return;

                                    const auto value = safeSlider->getValueFromText(
                                        window->getTextEditorContents("value"));
                                    safeSlider->setValue(value, juce::sendNotificationSync);
                                }),
                            true);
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
    const bool distortionOn = masterOn && tubeOnButton.getToggleState();
    const bool filterOn = masterOn && lpfOnButton.getToggleState();
    const bool compressorOn = masterOn && compOnButton.getToggleState();

    auto apply = [](std::initializer_list<juce::Component*> components, bool moduleOn)
    {
        const float alpha = moduleOn ? 1.0f : 0.30f;

        for (auto* component : components)
            component->setAlpha(alpha);
    };

    auto setBypassed = [](juce::GroupComponent& group, bool bypassed)
    {
        if (static_cast<bool>(group.getProperties()["bypassed"]) != bypassed)
        {
            group.getProperties().set("bypassed", bypassed);
            group.repaint();
        }
    };

    setBypassed(gainGroup, ! masterOn);
    setBypassed(distortionGroup, ! distortionOn);
    setBypassed(filterGroup, ! filterOn);
    setBypassed(compressorGroup, ! compressorOn);
    setBypassed(masterGroup, ! masterOn);

    apply({ &inputTrimLabel, &inputTrimSlider, &inputTrimValue, &gainFoot }, masterOn);

    apply({ &tubeLabel, &mechLabel, &tubeSlider, &mechSlider,
            &tubeValue, &mechValue, &tubeLock, &mechLock, &distortionFoot },
          distortionOn);

    apply({ &cutoffLabel, &resLabel, &cutoffSlider, &resSlider,
            &cutoffValue, &resValue, &cutoffLock, &resLock, &filterFoot },
          filterOn);

    apply({ &amountLabel, &amountSlider, &amountValue, &amountLock, &compressorFoot },
          compressorOn);

    apply({ &volumeLabel, &mixLabel, &volumeSlider, &mixSlider,
            &volumeValue, &mixValue, &volumeLock, &mixLock, &masterFoot },
          masterOn);

    gainMatchButton.setAlpha(1.0f);
    gainMatchLabel.setAlpha(masterOn ? 1.0f : 0.30f);

    const bool volumeEnabled = masterOn && ! gainMatchButton.getToggleState();
    volumeSlider.setEnabled(volumeEnabled);
    volumeLock.setEnabled(volumeEnabled);
    volumeSlider.setAlpha(volumeEnabled ? 1.0f : 0.30f);
    volumeLock.setAlpha(volumeEnabled ? 1.0f : 0.30f);
    volumeLabel.setAlpha(volumeEnabled ? 1.0f : 0.30f);
    volumeValue.setAlpha(volumeEnabled ? 1.0f : 0.30f);

    tubeOnButton.setAlpha(1.0f);
    lpfOnButton.setAlpha(1.0f);
    compOnButton.setAlpha(1.0f);
    phatButton.setAlpha(compressorOn ? 1.0f : 0.30f);
    masterOnButton.setAlpha(1.0f);

    auto applyLock = [](LockButton& lock, std::initializer_list<juce::Component*> components)
    {
        if (! lock.getToggleState())
            return;

        for (auto* component : components)
            component->setAlpha(juce::jmin(component->getAlpha(), 0.35f));
    };

    applyLock(tubeLock, { &tubeLabel, &tubeSlider, &tubeValue });
    applyLock(mechLock, { &mechLabel, &mechSlider, &mechValue });
    applyLock(cutoffLock, { &cutoffLabel, &cutoffSlider, &cutoffValue });
    applyLock(resLock, { &resLabel, &resSlider, &resValue });
    applyLock(amountLock, { &amountLabel, &amountSlider, &amountValue });
    applyLock(volumeLock, { &volumeLabel, &volumeSlider, &volumeValue });
    applyLock(mixLock, { &mixLabel, &mixSlider, &mixValue });
}

void CrushJointsAudioProcessorEditor::applyUiStyle()
{
    const auto style = processorRef.getUiStyle();

    if (style == appliedStyle && lookAndFeel.getStyle() == style)
        return;

    appliedStyle = style;
    lookAndFeel.setStyle(style);
    sendLookAndFeelChange();
    refreshThemeColours();
    updateModuleVisuals();
    updateFooterStatus();
    contentComponent.repaint();
    repaint();
}

void CrushJointsAudioProcessorEditor::refreshThemeColours()
{
    const auto& t = lookAndFeel.getTokens();

    titleLabel.setColour(juce::Label::textColourId, t.ink);

    for (auto* label : { &abLabel, &presetLabel, &inputTrimLabel,
                         &tubeLabel, &mechLabel, &cutoffLabel, &resLabel,
                         &amountLabel, &volumeLabel, &mixLabel })
        label->setColour(juce::Label::textColourId, t.ink);

    gainMatchLabel.setColour(juce::Label::textColourId, t.dimInk);

    const bool duotone = appliedStyle == CrushJoints::UiStyle::duotone;
    styleButton.setTooltip(duotone ? "Switch to the risograph skin"
                                   : "Switch to the duotone skin");
    styleButton.setDescription(duotone ? "Switch to the risograph skin"
                                       : "Switch to the duotone skin");
}

void CrushJointsAudioProcessorEditor::updateMidiLearnHighlight()
{
    const auto target = processorRef.getMidiLearnTargetParameterID();
    juce::Slider* armed = nullptr;

    auto setHighlight = [&target, &armed](juce::Slider& slider, const char* parameterID)
    {
        const bool learning = target == parameterID;

        if (static_cast<bool>(slider.getProperties()["midiLearn"]) != learning)
        {
            slider.getProperties().set("midiLearn", learning);
            slider.repaint();
        }

        if (learning)
            armed = &slider;
    };

    setHighlight(inputTrimSlider, "input_trim");
    setHighlight(tubeSlider, "tube");
    setHighlight(mechSlider, "mech");
    setHighlight(cutoffSlider, "cutoff");
    setHighlight(resSlider, "res");
    setHighlight(amountSlider, "amount");
    setHighlight(volumeSlider, "volume");
    setHighlight(mixSlider, "mix");

    midiLearnSlider = armed;
}

void CrushJointsAudioProcessorEditor::updateFooterStatus()
{
    juce::String status = "Ready";

    if (processorRef.getMidiLearnTarget() >= 0)
        status = "Learn";
    else if (processorRef.isYoloRandomizeEnabled())
        status = "YOLO";
    else
    {
        const auto input = processorRef.getInputLevels();
        const auto output = processorRef.getOutputLevels();

        if (input.clipped || output.clipped)
            status = "Clip";
    }

    footerBar.setStatus(status);
}

void CrushJointsAudioProcessorEditor::updateFromProcessor()
{
    applyUiStyle();
    updateMidiLearnHighlight();

    updatingPresetBox = true;
    presetBox.clear(juce::dontSendNotification);

    const int numPresets = processorRef.getNumUiPrograms();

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

    addCategory(CrushJoints::PresetCategory::legacy,
                CrushJoints::getPresetCategoryName(CrushJoints::PresetCategory::legacy));
    addCategory(CrushJoints::PresetCategory::crushClone,
                CrushJoints::getPresetCategoryName(CrushJoints::PresetCategory::crushClone));

    int userPresetCount = 0;

    for (int i = 0; i < numPresets; ++i)
        if (processorRef.isUserPreset(i))
            ++userPresetCount;

    if (userPresetCount == 0)
        presetBox.addSectionHeading("User - none saved yet");
    else
        addCategory(CrushJoints::PresetCategory::user,
                    CrushJoints::getPresetCategoryName(CrushJoints::PresetCategory::user));

    chainStrip.setOrder(processorRef.getChainOrder());

    const int currentProgram = processorRef.getCurrentUiProgram();
    presetBox.setSelectedId(juce::jlimit(1, juce::jmax(1, numPresets), currentProgram + 1),
                            juce::dontSendNotification);
    updatingPresetBox = false;

    const int activeSlot = processorRef.getActiveABSlot();
    abButtonA.setToggleState(activeSlot == 0, juce::dontSendNotification);
    abButtonB.setToggleState(activeSlot == 1, juce::dontSendNotification);
    const auto arrow = juce::String::charToString(0x2192);
    copyABButton.setButtonText(activeSlot == 0 ? "A " + arrow + " B"
                                               : "B " + arrow + " A");

    deletePresetButton.setEnabled(processorRef.isUserPreset(currentProgram));
    if (processorRef.getMidiLearnTarget() >= 0)
    {
        // Keep the armed hint visible across the change broadcasts caused by
        // startMidiLearn and unrelated parameter updates.
        footerBar.setMessage("MIDI learn: move a CC");
    }
    else
    {
        const int learnedCC = processorRef.takeLastLearnedCC();

        if (learnedCC >= 0)
            footerBar.setMessage("MIDI learn: CC " + juce::String(learnedCC) + " assigned");
        else
            footerBar.setMessage("Preset: " + processorRef.getProgramName(currentProgram));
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
    updateFooterStatus();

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
    const int currentProgram = processorRef.getCurrentUiProgram();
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
                                        "empty, that the preset folder is writable, and that the "
                                        "preset library was not written by a newer CrushJoints.");
                                }
                            }),
                            true);
}

void CrushJointsAudioProcessorEditor::showDeletePresetDialog()
{
    const int currentProgram = processorRef.getCurrentUiProgram();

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

//==============================================================================
// Preset menu: Default, favourites and one submenu per bank, then search,
// favourite toggling and import/export.
namespace
{
    enum PresetMenuCommand
    {
        // Preset items use their program index + 1; commands sit far above.
        presetCommandBase = 1000000,
        presetCommandSearch,
        presetCommandToggleFavourite,
        presetCommandImport,
        presetCommandExport
    };
}

void CrushJointsAudioProcessorEditor::showPresetMenu()
{
    using CrushJoints::PresetCategory;

    const int numPresets = processorRef.getNumUiPrograms();
    const int currentProgram = processorRef.getCurrentUiProgram();

    const auto addPresetItem = [this, currentProgram](juce::PopupMenu& menu, int index)
    {
        menu.addItem(index + 1, processorRef.getProgramName(index), true, index == currentProgram);
    };

    juce::PopupMenu menu;

    for (int i = 0; i < numPresets; ++i)
    {
        if (processorRef.getPresetCategory(i) == PresetCategory::defaultPreset)
        {
            addPresetItem(menu, i);
            break;
        }
    }

    const auto favourites = processorRef.getFavouritePresets();

    if (favourites.empty())
    {
        menu.addItem(juce::PopupMenu::Item("Favourites - none yet").setEnabled(false));
    }
    else
    {
        juce::PopupMenu favouritesMenu;
        bool containsCurrent = false;

        for (const int index : favourites)
        {
            addPresetItem(favouritesMenu, index);
            containsCurrent = containsCurrent || index == currentProgram;
        }

        menu.addSubMenu("Favourites", favouritesMenu, true, nullptr, containsCurrent);
    }

    menu.addSeparator();

    for (const auto category : { PresetCategory::legacy,
                                 PresetCategory::crushClone,
                                 PresetCategory::user })
    {
        juce::PopupMenu bankMenu;
        bool containsCurrent = false;

        for (int i = 0; i < numPresets; ++i)
        {
            if (processorRef.getPresetCategory(i) != category)
                continue;

            addPresetItem(bankMenu, i);
            containsCurrent = containsCurrent || i == currentProgram;
        }

        const auto bankName = CrushJoints::getPresetCategoryName(category);

        if (bankMenu.getNumItems() == 0)
            menu.addItem(juce::PopupMenu::Item(bankName + " - none saved yet").setEnabled(false));
        else
            menu.addSubMenu(bankName, bankMenu, true, nullptr, containsCurrent);
    }

    menu.addSeparator();
    menu.addItem(presetCommandSearch, "Search presets...");

    const auto currentName = processorRef.getProgramName(currentProgram);
    const bool currentIsFavourite = processorRef.isFavouritePreset(currentProgram);
    menu.addItem(presetCommandToggleFavourite,
                 currentIsFavourite ? "Remove \"" + currentName + "\" from favourites"
                                    : "Add \"" + currentName + "\" to favourites");

    menu.addSeparator();
    menu.addItem(presetCommandImport, "Import presets...");
    menu.addItem(presetCommandExport, "Export user presets...",
                 processorRef.getNumUiPrograms() > processorRef.getNumFactoryPresets());

    juce::Component::SafePointer<CrushJointsAudioProcessorEditor> safeThis(this);

    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&presetBox)
                                                 .withMinimumWidth(presetBox.getWidth()),
                       [safeThis, currentProgram, currentIsFavourite](int result)
                       {
                           if (safeThis == nullptr)
                               return;

                           auto& editor = *safeThis;

                           // A mouse click opened the menu through the combo
                           // box, which waits for hidePopup() before it opens
                           // another one.
                           editor.presetBox.hidePopup();

                           if (result == 0)
                               return;

                           switch (result)
                           {
                               case presetCommandSearch:
                                   editor.showPresetSearch();
                                   return;

                               case presetCommandToggleFavourite:
                                   if (! editor.processorRef.setFavouritePreset(currentProgram,
                                                                                ! currentIsFavourite))
                                       juce::AlertWindow::showMessageBoxAsync(
                                           juce::MessageBoxIconType::WarningIcon,
                                           "Favourites",
                                           "Could not save the favourite. Check that the preset "
                                           "folder is writable.");
                                   return;

                               case presetCommandImport:
                                   editor.showImportPresetsDialog();
                                   return;

                               case presetCommandExport:
                                   editor.showExportPresetsDialog();
                                   return;

                               default:
                                   break;
                           }

                           if (result > 0 && result < presetCommandBase)
                               editor.processorRef.selectProgram(result - 1);
                       });
}

void CrushJointsAudioProcessorEditor::showPresetSearch()
{
    std::vector<CrushJoints::PresetSearchEntry> entries;
    const int numPresets = processorRef.getNumUiPrograms();
    entries.reserve(static_cast<size_t>(numPresets));

    for (int i = 0; i < numPresets; ++i)
    {
        CrushJoints::PresetSearchEntry entry;
        entry.index = i;
        entry.name = processorRef.getProgramName(i);
        entry.bank = CrushJoints::getPresetCategoryName(processorRef.getPresetCategory(i));
        entry.favourite = processorRef.isFavouritePreset(i);
        entries.push_back(std::move(entry));
    }

    auto panel = std::make_unique<CrushJoints::PresetSearchPanel>(std::move(entries),
                                                                  processorRef.getCurrentUiProgram());

    juce::Component::SafePointer<CrushJointsAudioProcessorEditor> safeThis(this);

    panel->onChoose = [safeThis](int index)
    {
        if (safeThis != nullptr)
            safeThis->processorRef.selectProgram(index);
    };

    panel->onSetFavourite = [safeThis](int index, bool favourite)
    {
        return safeThis != nullptr && safeThis->processorRef.setFavouritePreset(index, favourite);
    };

    juce::CallOutBox::launchAsynchronously(std::move(panel), presetBox.getBounds(), &contentComponent);
}

void CrushJointsAudioProcessorEditor::showExportPresetsDialog()
{
    const auto start = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
                           .getChildFile("CrushJoints Presets.xml");

    presetFileChooser = std::make_unique<juce::FileChooser>("Export user presets", start, "*.xml");

    juce::Component::SafePointer<CrushJointsAudioProcessorEditor> safeThis(this);

    presetFileChooser->launchAsync(juce::FileBrowserComponent::saveMode
                                       | juce::FileBrowserComponent::canSelectFiles
                                       | juce::FileBrowserComponent::warnAboutOverwriting,
                                   [safeThis](const juce::FileChooser& chooser)
                                   {
                                       auto file = chooser.getResult();

                                       if (safeThis == nullptr || file == juce::File())
                                           return;

                                       if (! file.hasFileExtension("xml"))
                                           file = file.withFileExtension("xml");

                                       if (! safeThis->processorRef.exportUserPresets(file))
                                           juce::AlertWindow::showMessageBoxAsync(
                                               juce::MessageBoxIconType::WarningIcon,
                                               "Export Presets",
                                               "Could not write " + file.getFullPathName() + ".");
                                   });
}

void CrushJointsAudioProcessorEditor::showImportPresetsDialog()
{
    presetFileChooser = std::make_unique<juce::FileChooser>(
        "Import presets",
        juce::File::getSpecialLocation(juce::File::userDocumentsDirectory),
        "*.xml");

    juce::Component::SafePointer<CrushJointsAudioProcessorEditor> safeThis(this);

    presetFileChooser->launchAsync(juce::FileBrowserComponent::openMode
                                       | juce::FileBrowserComponent::canSelectFiles,
                                   [safeThis](const juce::FileChooser& chooser)
                                   {
                                       const auto file = chooser.getResult();

                                       if (safeThis == nullptr || file == juce::File())
                                           return;

                                       const auto result = safeThis->processorRef.importUserPresets(file);

                                       if (! result.ok)
                                       {
                                           juce::AlertWindow::showMessageBoxAsync(
                                               juce::MessageBoxIconType::WarningIcon,
                                               "Import Presets",
                                               "Could not import " + file.getFileName()
                                                   + ". It must be a CrushJoints preset file, and "
                                                     "the preset folder must be writable.");
                                           return;
                                       }

                                       juce::String message;
                                       message << result.added << (result.added == 1 ? " preset" : " presets")
                                               << " imported into the User bank.";

                                       if (result.renamed > 0)
                                           message << "\n" << result.renamed
                                                   << " got a numbered name because the name was taken.";

                                       if (result.unchanged > 0)
                                           message << "\n" << result.unchanged
                                                   << " already existed with the same settings.";

                                       juce::AlertWindow::showMessageBoxAsync(
                                           juce::MessageBoxIconType::InfoIcon,
                                           "Import Presets", message);
                                   });
}
