#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "GUI/CrushJointsLookAndFeel.h"
#include "GUI/LockButton.h"
#include "GUI/LevelMeter.h"
#include "GUI/KnobSlider.h"
#include "GUI/ChainStrip.h"
#include "GUI/RandomizeButton.h"

using CrushJointsLookAndFeel = CrushJoints::CrushJointsLookAndFeel;
using LockButton = CrushJoints::LockButton;
using RandomizeButton = CrushJoints::RandomizeButton;

//==============================================================================
class CrushJointsAudioProcessorEditor : public juce::AudioProcessorEditor,
                                        private juce::ChangeListener,
                                        private juce::Timer
{
public:
    explicit CrushJointsAudioProcessorEditor(CrushJointsAudioProcessor&);
    ~CrushJointsAudioProcessorEditor() override;

    //==============================================================================
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    class ContentComponent : public juce::Component
    {
    public:
        void paint(juce::Graphics& g) override;
    };

    void changeListenerCallback(juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void updateFromProcessor();
    void updateModuleVisuals();
    void updateMeters();
    void updateGainMatchLabel();
    void showKnobMenu(CrushJoints::KnobSlider& slider, const juce::String& parameterID);
    void applyKnobDragMode();
    void layoutContent();

    void addToContent(juce::Component& component) { contentComponent.addAndMakeVisible(component); }
    void showSavePresetDialog();
    void showDeletePresetDialog();

    CrushJointsAudioProcessor& processorRef;
    juce::AudioProcessorValueTreeState& apvts;

    CrushJointsLookAndFeel lookAndFeel;
    ContentComponent contentComponent;

    // Header / preset bar
    juce::Label titleLabel;
    juce::Label abLabel;
    juce::TextButton abButtonA;
    juce::TextButton abButtonB;
    juce::TextButton copyABButton;
    juce::Label presetLabel;
    juce::ComboBox presetBox;
    juce::TextButton savePresetButton;
    juce::TextButton deletePresetButton;
    CrushJoints::RandomizeButton randomizeButton;

    juce::Label valueReadout;
    CrushJoints::ChainStrip chainStrip;
    CrushJoints::LevelMeter inputMeter;
    CrushJoints::LevelMeter outputMeter;

    // GUI Components
    juce::GroupComponent gainGroup;
    juce::Label inputTrimLabel;
    CrushJoints::KnobSlider inputTrimSlider;
    juce::ToggleButton gainMatchButton;
    juce::Label gainMatchLabel;

    juce::GroupComponent distortionGroup;
    juce::Label tubeLabel;
    juce::Label mechLabel;
    CrushJoints::KnobSlider tubeSlider;
    CrushJoints::KnobSlider mechSlider;
    LockButton tubeLock;
    LockButton mechLock;
    juce::ToggleButton tubeOnButton;

    juce::GroupComponent filterGroup;
    juce::Label cutoffLabel;
    juce::Label resLabel;
    CrushJoints::KnobSlider cutoffSlider;
    CrushJoints::KnobSlider resSlider;
    LockButton cutoffLock;
    LockButton resLock;
    juce::ToggleButton lpfOnButton;

    juce::GroupComponent compressorGroup;
    juce::Label amountLabel;
    CrushJoints::KnobSlider amountSlider;
    LockButton amountLock;
    juce::ToggleButton phatButton;
    juce::ToggleButton compOnButton;

    juce::GroupComponent masterGroup;
    juce::GroupComponent metersGroup;
    juce::Label volumeLabel;
    juce::Label mixLabel;
    CrushJoints::KnobSlider volumeSlider;
    CrushJoints::KnobSlider mixSlider;
    LockButton volumeLock;
    LockButton mixLock;
    juce::ToggleButton masterOnButton;

    // Parameter attachments keep the widgets in sync with the APVTS.
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    std::unique_ptr<SliderAttachment> inputTrimAttachment;
    std::unique_ptr<SliderAttachment> tubeAttachment, mechAttachment;
    std::unique_ptr<SliderAttachment> cutoffAttachment, resAttachment;
    std::unique_ptr<SliderAttachment> amountAttachment;
    std::unique_ptr<SliderAttachment> volumeAttachment, mixAttachment;

    std::unique_ptr<ButtonAttachment> gainMatchAttachment;
    std::unique_ptr<ButtonAttachment> tubeOnAttachment, lpfOnAttachment;
    std::unique_ptr<ButtonAttachment> phatAttachment, compOnAttachment, masterOnAttachment;

    bool updatingPresetBox = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CrushJointsAudioProcessorEditor)
};
