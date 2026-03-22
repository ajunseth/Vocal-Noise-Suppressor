#include "AudioMetrics.h"
#include <cmath>

namespace
{
    constexpr float kEps = 1.0e-12f;
}

float AudioMetrics::computeRms(const juce::AudioBuffer<float>& buffer)
{
    double sumSq = 0.0;
    const int numCh = buffer.getNumChannels();
    const int numSmps = buffer.getNumSamples();

    if (numCh == 0 || numSmps == 0)
        return 0.0f;

    for (int ch = 0; ch < numCh; ++ch)
    {
        const float* x = buffer.getReadPointer(ch);
        for (int i = 0; i < numSmps; ++i)
            sumSq += (double)x[i] * (double)x[i];
    }

    return std::sqrt((float)(sumSq / (double)(numCh * numSmps)));
}

float AudioMetrics::computePeak(const juce::AudioBuffer<float>& buffer)
{
    float peak = 0.0f;
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        peak = juce::jmax(peak, buffer.getMagnitude(ch, 0, buffer.getNumSamples()));
    return peak;
}

float AudioMetrics::linearToDb(float x)
{
    return 20.0f * std::log10(juce::jmax(x, kEps));
}

float AudioMetrics::stereoCorrelation(const juce::AudioBuffer<float>& buffer)
{
    if (buffer.getNumChannels() < 2 || buffer.getNumSamples() == 0)
        return 0.0f;

    const float* l = buffer.getReadPointer(0);
    const float* r = buffer.getReadPointer(1);
    const int n = buffer.getNumSamples();

    double sumLR = 0.0, sumL2 = 0.0, sumR2 = 0.0;

    for (int i = 0; i < n; ++i)
    {
        sumLR += (double)l[i] * r[i];
        sumL2 += (double)l[i] * l[i];
        sumR2 += (double)r[i] * r[i];
    }

    const double denom = std::sqrt(sumL2 * sumR2);
    if (denom < 1.0e-20)
        return 0.0f;

    return (float)(sumLR / denom);
}

float AudioMetrics::midSideEnergyRatio(const juce::AudioBuffer<float>& buffer)
{
    if (buffer.getNumChannels() < 2 || buffer.getNumSamples() == 0)
        return 0.0f;

    const float* l = buffer.getReadPointer(0);
    const float* r = buffer.getReadPointer(1);
    const int n = buffer.getNumSamples();

    double midEnergy = 0.0;
    double sideEnergy = 0.0;

    for (int i = 0; i < n; ++i)
    {
        const float mid  = 0.5f * (l[i] + r[i]);
        const float side = 0.5f * (l[i] - r[i]);
        midEnergy  += (double)mid * mid;
        sideEnergy += (double)side * side;
    }

    return (float)(midEnergy / juce::jmax(sideEnergy, 1.0e-12));
}

int AudioMetrics::measureImpulseLatencySamples(const juce::AudioBuffer<float>& input,
                                               const juce::AudioBuffer<float>& output,
                                               float threshold)
{
    int inputIndex = -1;
    int outputIndex = -1;

    for (int ch = 0; ch < input.getNumChannels(); ++ch)
    {
        const float* x = input.getReadPointer(ch);
        for (int i = 0; i < input.getNumSamples(); ++i)
        {
            if (std::abs(x[i]) >= threshold)
            {
                inputIndex = i;
                break;
            }
        }
        if (inputIndex >= 0) break;
    }

    for (int ch = 0; ch < output.getNumChannels(); ++ch)
    {
        const float* y = output.getReadPointer(ch);
        for (int i = 0; i < output.getNumSamples(); ++i)
        {
            if (std::abs(y[i]) >= threshold)
            {
                outputIndex = i;
                break;
            }
        }
        if (outputIndex >= 0) break;
    }

    if (inputIndex < 0 || outputIndex < 0)
        return -1;

    return outputIndex - inputIndex;
}

bool AudioMetrics::isEffectivelySilent(const juce::AudioBuffer<float>& buffer, float peakThreshold)
{
    return computePeak(buffer) < peakThreshold;
}
