#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "Common/UiStyle.h"

namespace CrushJoints
{
    /** Skin-dependent colours and geometry. Layout dimensions stay fixed. */
    struct UiTokens
    {
        juce::Colour paper;
        juce::Colour paper2;
        juce::Colour ink;
        juce::Colour accent;
        juce::Colour clip;
        juce::Colour ok;
        juce::Colour warn;
        juce::Colour dim;
        juce::Colour dimInk;
        juce::Colour accentText;   // the accent, dark enough for text on paper

        float cornerRadius = 2.0f;
        float buttonRadius = 2.0f;
        float pillRadius = 2.0f;
        float borderWidth = 3.0f;
        float ruleHeight = 3.0f;
        float ruleOpacity = 1.0f;
        float gridOpacity = 0.35f;
        float shadowOffset = 4.0f;
        float shadowAlpha = 1.0f;

        bool filledKnob = false;
        bool filledPrimaryButton = false;
        bool pillToggles = false;
        bool grain = false;
        bool boxedValues = true;
        bool titleChip = true;
    };

    inline UiTokens uiTokensForStyle(UiStyle style)
    {
        UiTokens t;

        if (style == UiStyle::duotone)
        {
            t.paper      = juce::Colour(0xfff3ede0);
            t.paper2     = juce::Colour(0xffe9e1ce);
            t.ink        = juce::Colour(0xff2b3a8f);
            t.accent     = juce::Colour(0xfff06a4d);
            t.clip       = juce::Colour(0xffb3123c);
            t.ok         = juce::Colour(0xff1e8a5a);
            t.warn       = juce::Colour(0xffe8a400);
            t.dim        = juce::Colour(0xff5a6299);
            t.dimInk     = juce::Colour(0xff777faf);
            t.accentText = juce::Colour(0xffb03a20);

            t.cornerRadius = 6.0f;
            t.buttonRadius = 15.0f;
            t.pillRadius = 13.0f;
            t.borderWidth = 2.0f;
            t.ruleOpacity = 0.28f;
            t.gridOpacity = 0.32f;
            t.shadowOffset = 6.0f;
            t.shadowAlpha = 0.16f;

            t.filledKnob = true;
            t.filledPrimaryButton = true;
            t.pillToggles = true;
            t.grain = true;
            t.boxedValues = false;
            t.titleChip = false;
        }
        else
        {
            t.paper      = juce::Colour(0xfff3eee2);
            t.paper2     = juce::Colour(0xffeae3d2);
            t.ink        = juce::Colour(0xff17140f);
            t.accent     = juce::Colour(0xffff5a1f);
            t.clip       = juce::Colour(0xffe4002b);
            t.ok         = juce::Colour(0xff1e8a5a);
            t.warn       = juce::Colour(0xffe8a400);
            t.dim        = juce::Colour(0xff6a6153);
            t.dimInk     = juce::Colour(0xff857b6c);
            t.accentText = juce::Colour(0xffb83a08);

            t.cornerRadius = 2.0f;
            t.buttonRadius = 2.0f;
            t.pillRadius = 2.0f;
            t.borderWidth = 3.0f;
            t.ruleOpacity = 1.0f;
            t.gridOpacity = 0.35f;
            t.shadowOffset = 4.0f;
            t.shadowAlpha = 1.0f;

            t.filledKnob = false;
            t.pillToggles = false;
            t.grain = false;
            t.boxedValues = true;
            t.titleChip = true;
        }

        return t;
    }

    inline juce::Font uiLabelFont(float height = 10.0f)
    {
        return juce::Font(juce::FontOptions(height, juce::Font::bold));
    }

    inline juce::Font uiValueFont(float height = 11.0f)
    {
        return juce::Font(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(),
                                           height, juce::Font::bold));
    }

    inline juce::Font uiButtonFont(float height = 10.5f)
    {
        return juce::Font(juce::FontOptions(height, juce::Font::bold));
    }

    inline juce::Font uiWordmarkFont(float height = 20.0f)
    {
        static const bool hasArialBlack =
            juce::Font::findAllTypefaceNames().contains("Arial Black");

        if (hasArialBlack)
            return juce::Font(juce::FontOptions("Arial Black", height, juce::Font::plain));

        return juce::Font(juce::FontOptions(height, juce::Font::bold));
    }

    inline juce::Font uiModuleTitleFont(float height = 11.0f)
    {
        return juce::Font(juce::FontOptions(height, juce::Font::bold));
    }

    inline juce::Font uiFooterFont(float height = 11.5f)
    {
        return juce::Font(juce::FontOptions(height, juce::Font::bold));
    }
}
