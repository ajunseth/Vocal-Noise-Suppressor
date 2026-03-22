#pragma once
#include <JuceHeader.h>

struct TestCase
{
    juce::String name;
    juce::File inputFile;
    bool expectSilence = false;
    bool expectStereoStability = false;
    bool expectImpulse = false;
    bool noisyMaterial = false;
};

struct TestRunConfig
{
    double sampleRate = 44100.0;
    int blockSize = 512;
    float threshold = 0.35f;
};

struct TestResult
{
    juce::String testName;
    juce::String outputFile;

    double sampleRate = 0.0;
    int blockSize = 0;
    float threshold = 0.0f;

    double wallClockMs = 0.0;
    int latencySamplesMeasured = -1;

    float inputRms = 0.0f;
    float outputRms = 0.0f;
    float rmsDeltaDb = 0.0f;

    float inputPeak = 0.0f;
    float outputPeak = 0.0f;

    float stereoCorrelationIn = 0.0f;
    float stereoCorrelationOut = 0.0f;

    float midSideRatioIn = 0.0f;
    float midSideRatioOut = 0.0f;

    bool silenceSafe = true;
    bool passed = true;

    juce::StringArray notes;
};
