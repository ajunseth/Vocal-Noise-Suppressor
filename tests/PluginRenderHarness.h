#pragma once
#include <JuceHeader.h>
#include "TestConfig.h"

class NoiseSuppressorProcessor;

class PluginRenderHarness
{
public:
    PluginRenderHarness() = default;

    TestResult runSingleTest(NoiseSuppressorProcessor& processor,
                             const TestCase& testCase,
                             const TestRunConfig& config,
                             const juce::File& outputDir);

private:
    juce::AudioBuffer<float> loadAudioFile(const juce::File& file, double& sampleRateOut);
    void writeAudioFile(const juce::File& file,
                        const juce::AudioBuffer<float>& buffer,
                        double sampleRate);

    juce::AudioBuffer<float> processThroughPlugin(NoiseSuppressorProcessor& processor,
                                                  const juce::AudioBuffer<float>& input,
                                                  double sampleRate,
                                                  int blockSize,
                                                  float threshold,
                                                  double& wallClockMs);
};
