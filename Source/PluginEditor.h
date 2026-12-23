#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "GUI/CrushJointsLookAndFeel.h"
#include "GUI/LockButton.h"
#include "GUI/LevelMeter.h"
#include "GUI/KnobSlider.h"
#include "GUI/ChainStrip.h"
#include "GUI/RandomizeButton.h"
#include "GUI/ModuleFoot.h"
#include "GUI/AnimatedToggleButton.h"
#include "GUI/FooterBar.h"
#include "GUI/PresetSelector.h"
#include "GUI/PresetBrowser.h"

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
    /** Paper, shadows and rules behind the controls. Cached as an image, so a
        moving meter does not redraw them. */
    class BackgroundComponent : public juce::Component
    {
    public:
        explicit BackgroundComponent(CrushJointsAudioProcessorEditor& ownerToUse)
            : owner(ownerToUse)
        {
            setOpaque(true);
            setBufferedToImage(true);
            setInterceptsMouseClicks(false, false);
            setAccessible(false);
        }

        void paint(juce::Graphics& g) override;

    private:
        CrushJointsAudioProcessorEditor& owner;
    };

    void changeListenerCallback(juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void updateFromProcessor();
    void updateModuleVisuals();
    void updateMeters();
    void updateGainMatchLabel();
    void updateMidiLearnHighlight();
    juce::String getMidiLearnMessage() const;

    static constexpr int kMidiLearnHintTicks = 90;   // 3 s at 30 Hz
    int midiLearnTicks = 0;
    void updateEditedMarker();
    void showControlMenu(juce::Component& control, const juce::String& parameterID);
    void showValueEntry(juce::Slider& slider);
    static void setValueFromText(juce::Slider& slider, const juce::String& text);
    void saveUserPreset(const juce::String& name);
    void applyKnobDragMode();
    void layoutContent();
    void applyUiStyle();
    void refreshThemeColours();
    void updateFooterStatus();
    void paintContentBackground(juce::Graphics& g);

    void addToContent(juce::Component& component) { contentComponent.addAndMakeVisible(component); }
    void showSavePresetDialog();
    void showDeletePresetDialog();
    void showPresetBrowser();
    void closePresetBrowser();
    void refreshPresetBrowser();
    std::vector<CrushJoints::PresetBrowserEntry> collectPresetEntries() const;
    void showExportPresetsDialog();
    void showImportPresetsDialog();

    CrushJointsAudioProcessor& processorRef;
    juce::AudioProcessorValueTreeState& apvts;

    CrushJointsLookAndFeel lookAndFeel;
    juce::Component contentComponent;
    BackgroundComponent backgroundComponent;

    // Header / preset bar
    juce::Label titleLabel;
    juce::Label abLabel;
    juce::TextButton abButtonA;
    juce::TextButton abButtonB;
    juce::TextButton copyABButton;
    juce::Label presetLabel;
    CrushJoints::PresetSelector presetBox;
    juce::TextButton savePresetButton;
    juce::TextButton deletePresetButton;
    juce::TextButton styleButton;
    CrushJoints::RandomizeButton randomizeButton;

    CrushJoints::FooterBar footerBar;
    CrushJoints::ChainStrip chainStrip;
    CrushJoints::LevelMeter inputMeter;
    CrushJoints::LevelMeter outputMeter;

    // GUI Components
    juce::GroupComponent gainGroup;
    juce::Label inputTrimLabel;
    juce::Label inputTrimValue;
    CrushJoints::KnobSlider inputTrimSlider;
    CrushJoints::AnimatedToggleButton gainMatchButton;
    juce::Label gainMatchLabel;

    juce::GroupComponent distortionGroup;
    juce::Label tubeLabel;
    juce::Label mechLabel;
    juce::Label tubeValue;
    juce::Label mechValue;
    CrushJoints::KnobSlider tubeSlider;
    CrushJoints::KnobSlider mechSlider;
    LockButton tubeLock;
    LockButton mechLock;
    CrushJoints::AnimatedToggleButton tubeOnButton;

    juce::GroupComponent filterGroup;
    juce::Label cutoffLabel;
    juce::Label resLabel;
    juce::Label cutoffValue;
    juce::Label resValue;
    CrushJoints::KnobSlider cutoffSlider;
    CrushJoints::KnobSlider resSlider;
    LockButton cutoffLock;
    LockButton resLock;
    CrushJoints::AnimatedToggleButton lpfOnButton;

    juce::GroupComponent compressorGroup;
    juce::Label amountLabel;
    juce::Label amountValue;
    CrushJoints::KnobSlider amountSlider;
    LockButton amountLock;
    CrushJoints::AnimatedToggleButton phatButton;
    CrushJoints::AnimatedToggleButton compOnButton;

    juce::GroupComponent masterGroup;
    juce::GroupComponent metersGroup;
    juce::Label volumeLabel;
    juce::Label mixLabel;
    juce::Label volumeValue;
    juce::Label mixValue;
    CrushJoints::KnobSlider volumeSlider;
    CrushJoints::KnobSlider mixSlider;
    LockButton volumeLock;
    LockButton mixLock;
    CrushJoints::AnimatedToggleButton masterOnButton;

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

    CrushJoints::ModuleFoot gainFoot;
    CrushJoints::ModuleFoot distortionFoot;
    CrushJoints::ModuleFoot filterFoot;
    CrushJoints::ModuleFoot compressorFoot;
    CrushJoints::ModuleFoot masterFoot;

    CrushJoints::UiStyle appliedStyle = CrushJoints::UiStyle::risograph;
    juce::Component* midiLearnControl = nullptr;
    std::vector<std::pair<juce::Component*, juce::String>> midiControls;
    bool restoreFocusAfterBrowser = false;
    juce::Image grainImage;
    juce::Rectangle<int> headerRule;
    juce::Rectangle<int> chainRule;
    juce::Rectangle<int> headerDivider;
    std::array<juce::Rectangle<int>, 6> moduleBounds {};
    std::array<juce::Rectangle<int>, 5> moduleDividers {};

    bool updatingPresetBox = false;
    juce::TooltipWindow tooltipWindow { this, 700 };
    std::unique_ptr<juce::FileChooser> presetFileChooser;

    // Declared last so it is destroyed before the components it covers.
    std::unique_ptr<CrushJoints::PresetBrowserPopup> presetBrowserPopup;
    std::unique_ptr<CrushJoints::PresetBrowserPopup> retiredPresetBrowserPopup;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CrushJointsAudioProcessorEditor)
};
