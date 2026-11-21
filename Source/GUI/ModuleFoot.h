#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

namespace CrushJoints
{
    /** Thin module footer: ruler in skin A, functional illustration in skin F. */
    class ModuleFoot : public juce::Component
    {
    public:
        enum class Kind
        {
            ticks,
            gain,
            distortion,
            filter,
            compressor,
            master
        };

        ModuleFoot(Kind footKind, CrushJointsAudioProcessor& processorToUse);

        void setParameters(juce::RangedAudioParameter* first,
                           juce::RangedAudioParameter* second = nullptr);

        void tick();
        void paint(juce::Graphics&) override;

    private:
        bool isDuotone() const;
        void paintTicks(juce::Graphics&, juce::Rectangle<float> bounds) const;
        void paintGain(juce::Graphics&, juce::Rectangle<float> bounds) const;
        void paintDistortion(juce::Graphics&, juce::Rectangle<float> bounds) const;
        void paintFilter(juce::Graphics&, juce::Rectangle<float> bounds) const;
        void paintCompressor(juce::Graphics&, juce::Rectangle<float> bounds) const;
        void paintMaster(juce::Graphics&, juce::Rectangle<float> bounds) const;

        Kind kind;
        CrushJointsAudioProcessor& processor;
        juce::RangedAudioParameter* parameter1 = nullptr;
        juce::RangedAudioParameter* parameter2 = nullptr;
        float phase = 0.0f;
    };
}
