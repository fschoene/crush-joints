#include "Distortion.h"
#include "CamelCrusherCoeffs.h"

namespace CrushJoints
{
    namespace
    {
        float lerp(float a, float b, float t) noexcept
        {
            return a + (b - a) * t;
        }

        constexpr double kSmoothingSeconds = 0.010;
    }

    Distortion::Distortion()
    {
    }

    Distortion::~Distortion()
    {
    }

    void Distortion::prepareToPlay(double sampleRate)
    {
        smoothedTube.reset(sampleRate, kSmoothingSeconds);
        smoothedMech.reset(sampleRate, kSmoothingSeconds);
        reset();
    }

    void Distortion::reset()
    {
        // The waveshapers are stateless; only the drive ramps restart.
        tubeNeedsSnap = true;
        mechNeedsSnap = true;
    }

    //==============================================================================
    // Table lookup. Interpolating between neighbouring entries keeps automated
    // parameter changes smooth while matching the reference exactly at integer
    // knob positions.
    Distortion::TubeCoeffs Distortion::getTubeCoeffs(float amount)
    {
        const float position = juce::jlimit(0.0f, 100.0f, amount * 100.0f);
        const int index0 = juce::jlimit(0, 100, static_cast<int>(position));
        const int index1 = juce::jmin(index0 + 1, 100);
        const float t = position - static_cast<float>(index0);

        const float* c0 = disttube_coeffs[index0];
        const float* c1 = disttube_coeffs[index1];

        return { lerp(c0[0], c1[0], t),
                 lerp(c0[1], c1[1], t),
                 lerp(c0[2], c1[2], t),
                 lerp(c0[3], c1[3], t) };
    }

    Distortion::MechCoeffs Distortion::getMechCoeffs(float amount)
    {
        const float position = juce::jlimit(0.0f, 100.0f, amount * 100.0f);
        const int index0 = juce::jlimit(0, 100, static_cast<int>(position));
        const int index1 = juce::jmin(index0 + 1, 100);
        const float t = position - static_cast<float>(index0);

        const float* c0 = distmech_coeffs[index0];
        const float* c1 = distmech_coeffs[index1];

        return { lerp(c0[0], c1[0], t),
                 lerp(c0[1], c1[1], t),
                 lerp(c0[2], c1[2], t) };
    }

    //==============================================================================
    float Distortion::shapeTube(float x, const TubeCoeffs& coeffs)
    {
        const float s = coeffs.gain * x;

        if (s < -0.6f)
            return coeffs.a * s * s + coeffs.b * s + coeffs.c;

        if (s > 0.6f)
            return -coeffs.a * s * s + coeffs.b * s - coeffs.c;

        return s;
    }

    float Distortion::shapeMech(float y, const MechCoeffs& coeffs)
    {
        const float s = coeffs.gain * y;

        if (s < -0.75f)
            return coeffs.b * s + coeffs.c;

        if (s > 0.75f)
            return coeffs.b * s - coeffs.c;

        return s;
    }

    float Distortion::transfer(float x, float tube, float mech)
    {
        return shapeTube(shapeMech(x, getMechCoeffs(mech)), getTubeCoeffs(tube));
    }

    //==============================================================================
    void Distortion::processMech(juce::AudioBuffer<float>& buffer)
    {
        if (! tubeOn)
        {
            mechNeedsSnap = true;
            return;
        }

        if (mechNeedsSnap)
        {
            smoothedMech.setCurrentAndTargetValue(mechAmount);
            mechNeedsSnap = false;
        }

        smoothedMech.setTargetValue(mechAmount);

        const int numChannels = juce::jmin(buffer.getNumChannels(), 2);
        const int numSamples = buffer.getNumSamples();
        int start = 0;

        for (; start < numSamples && smoothedMech.isSmoothing(); ++start)
        {
            const auto coeffs = getMechCoeffs(smoothedMech.getNextValue());

            for (int ch = 0; ch < numChannels; ++ch)
            {
                auto* data = buffer.getWritePointer(ch);
                data[start] = shapeMech(data[start], coeffs);
            }
        }

        const auto coeffs = getMechCoeffs(mechAmount);

        for (int ch = 0; ch < numChannels; ++ch)
        {
            float* data = buffer.getWritePointer(ch);

            for (int i = start; i < numSamples; ++i)
                data[i] = shapeMech(data[i], coeffs);
        }
    }

    void Distortion::processTube(juce::AudioBuffer<float>& buffer)
    {
        if (! tubeOn)
        {
            tubeNeedsSnap = true;
            return;
        }

        if (tubeNeedsSnap)
        {
            smoothedTube.setCurrentAndTargetValue(tubeAmount);
            tubeNeedsSnap = false;
        }

        smoothedTube.setTargetValue(tubeAmount);

        const int numChannels = juce::jmin(buffer.getNumChannels(), 2);
        const int numSamples = buffer.getNumSamples();
        int start = 0;

        for (; start < numSamples && smoothedTube.isSmoothing(); ++start)
        {
            const auto coeffs = getTubeCoeffs(smoothedTube.getNextValue());

            for (int ch = 0; ch < numChannels; ++ch)
            {
                auto* data = buffer.getWritePointer(ch);
                data[start] = shapeTube(data[start], coeffs);
            }
        }

        const auto coeffs = getTubeCoeffs(tubeAmount);

        for (int ch = 0; ch < numChannels; ++ch)
        {
            float* data = buffer.getWritePointer(ch);

            for (int i = start; i < numSamples; ++i)
                data[i] = shapeTube(data[i], coeffs);
        }
    }

    // Measured on the original: Mech runs first, Tube second.
    void Distortion::processBlock(juce::AudioBuffer<float>& buffer)
    {
        processMech(buffer);
        processTube(buffer);
    }

    void Distortion::setTubeAmount(float amount)
    {
        tubeAmount = juce::jlimit(0.0f, 1.0f, amount);
    }

    void Distortion::setMechAmount(float amount)
    {
        mechAmount = juce::jlimit(0.0f, 1.0f, amount);
    }

    void Distortion::setTubeOn(bool on)
    {
        tubeOn = on;
    }
}
