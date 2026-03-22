#pragma once
#include <JuceHeader.h>

namespace AudioMetrics
{
    float computeRms(const juce::AudioBuffer<float>& buffer);
    float computePeak(const juce::AudioBuffer<float>& buffer);
    float linearToDb(float x);

    float stereoCorrelation(const juce::AudioBuffer<float>& buffer);
    float midSideEnergyRatio(const juce::AudioBuffer<float>& buffer);

    int measureImpulseLatencySamples(const juce::AudioBuffer<float>& input,
                                     const juce::AudioBuffer<float>& output,
                                     float threshold = 0.25f);

    bool isEffectivelySilent(const juce::AudioBuffer<float>& buffer,
                             float peakThreshold = 1.0e-5f);
}
