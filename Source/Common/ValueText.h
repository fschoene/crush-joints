#pragma once

#include <juce_core/juce_core.h>

namespace CrushJoints
{
    /** Reads what people type into value fields, here and in the host. */
    namespace ValueText
    {
        enum class Kind
        {
            amount,     // 0..1, also as a percentage
            decibels,
            frequency   // Hz, also in kHz
        };

        /** False when the text does not start with a number. */
        inline bool isNumber(const juce::String& text)
        {
            const auto trimmed = text.trim();
            return trimmed.containsAnyOf("0123456789")
                   && juce::String("+-.,0123456789").containsChar(trimmed[0]);
        }

        inline float parse(const juce::String& text, Kind kind)
        {
            // "1,5" is 1.5 in many countries.
            const auto lower = text.trim().toLowerCase().replaceCharacter(',', '.');
            const float number = lower.getFloatValue();

            switch (kind)
            {
                case Kind::amount:
                    // "50%", and "50" without the sign, mean half.
                    return lower.containsChar('%') || number > 1.0f ? number * 0.01f : number;

                case Kind::frequency:
                    // The knob covers 80 Hz to 16 kHz, so a plain "1.5" can
                    // only mean kHz.
                    if (lower.containsChar('k') || (number <= 16.0f && ! lower.contains("hz")))
                        return number * 1000.0f;

                    return number;

                case Kind::decibels:
                    break;
            }

            return number;
        }
    }
}
