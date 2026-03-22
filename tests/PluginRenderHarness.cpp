#include "PluginRenderHarness.h"
#include "AudioMetrics.h"
#include "PluginProcessor.h"
#include <chrono>
#include <stdexcept>

juce::AudioBuffer<float> PluginRenderHarness::loadAudioFile(const juce::File& file, double& sampleRateOut)
{
    juce::AudioFormatManager formatManager;
    formatManager.registerBasicFormats();

    std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(file));
    if (reader == nullptr)
        throw std::runtime_error(("Failed to open input file: " + file.getFullPathName()).toStdString());

    sampleRateOut = reader->sampleRate;

    juce::AudioBuffer<float> buffer((int)reader->numChannels, (int)reader->lengthInSamples);
    reader->read(&buffer, 0, (int)reader->lengthInSamples, 0, true, true);
    return buffer;
}

void PluginRenderHarness::writeAudioFile(const juce::File& file,
                                         const juce::AudioBuffer<float>& buffer,
                                         double sampleRate)
{
    juce::WavAudioFormat wavFormat;
    std::unique_ptr<juce::FileOutputStream> stream(file.createOutputStream());

    if (stream == nullptr)
        throw std::runtime_error(("Failed to create output file: " + file.getFullPathName()).toStdString());

    std::unique_ptr<juce::AudioFormatWriter> writer(
        wavFormat.createWriterFor(stream.get(), sampleRate,
                                  (unsigned int)buffer.getNumChannels(),
                                  24, {}, 0));

    if (writer == nullptr)
        throw std::runtime_error(("Failed to create WAV writer: " + file.getFullPathName()).toStdString());

    stream.release();
    writer->writeFromAudioSampleBuffer(buffer, 0, buffer.getNumSamples());
}

juce::AudioBuffer<float> PluginRenderHarness::processThroughPlugin(NoiseSuppressorProcessor& processor,
                                                                   const juce::AudioBuffer<float>& input,
                                                                   double sampleRate,
                                                                   int blockSize,
                                                                   float threshold,
                                                                   double& wallClockMs)
{
    processor.prepareToPlay(sampleRate, blockSize);

    if (auto* p = processor.apvts.getParameter("threshold"))
        p->setValueNotifyingHost(threshold);

    juce::AudioBuffer<float> output(input.getNumChannels(), input.getNumSamples());
    output.clear();

    juce::MidiBuffer midi;

    auto start = std::chrono::high_resolution_clock::now();

    int pos = 0;
    while (pos < input.getNumSamples())
    {
        const int numThisBlock = juce::jmin(blockSize, input.getNumSamples() - pos);

        juce::AudioBuffer<float> block(input.getNumChannels(), numThisBlock);

        for (int ch = 0; ch < input.getNumChannels(); ++ch)
            block.copyFrom(ch, 0, input, ch, pos, numThisBlock);

        processor.processBlock(block, midi);

        for (int ch = 0; ch < output.getNumChannels(); ++ch)
            output.copyFrom(ch, pos, block, ch, 0, numThisBlock);

        pos += numThisBlock;
    }

    auto end = std::chrono::high_resolution_clock::now();
    wallClockMs = std::chrono::duration<double, std::milli>(end - start).count();

    processor.releaseResources();
    return output;
}

TestResult PluginRenderHarness::runSingleTest(NoiseSuppressorProcessor& processor,
                                              const TestCase& testCase,
                                              const TestRunConfig& config,
                                              const juce::File& outputDir)
{
    double inputFileRate = 0.0;
    juce::AudioBuffer<float> input = loadAudioFile(testCase.inputFile, inputFileRate);

    // Keep test files pre-rendered at the desired sample rate, or add resampling here.
    juce::ignoreUnused(inputFileRate);

    double wallClockMs = 0.0;
    juce::AudioBuffer<float> output = processThroughPlugin(processor, input, config.sampleRate,
                                                           config.blockSize, config.threshold, wallClockMs);

    const juce::String outName =
        testCase.name
        + "_sr" + juce::String((int)config.sampleRate)
        + "_bs" + juce::String(config.blockSize)
        + "_th" + juce::String(config.threshold, 2)
        + ".wav";

    const juce::File outFile = outputDir.getChildFile(outName);
    writeAudioFile(outFile, output, config.sampleRate);

    TestResult result;
    result.testName = testCase.name;
    result.outputFile = outFile.getFullPathName();
    result.sampleRate = config.sampleRate;
    result.blockSize = config.blockSize;
    result.threshold = config.threshold;
    result.wallClockMs = wallClockMs;

    result.inputRms = AudioMetrics::computeRms(input);
    result.outputRms = AudioMetrics::computeRms(output);
    result.rmsDeltaDb = AudioMetrics::linearToDb(result.outputRms + 1.0e-12f)
                      - AudioMetrics::linearToDb(result.inputRms + 1.0e-12f);

    result.inputPeak = AudioMetrics::computePeak(input);
    result.outputPeak = AudioMetrics::computePeak(output);

    if (input.getNumChannels() >= 2)
    {
        result.stereoCorrelationIn = AudioMetrics::stereoCorrelation(input);
        result.stereoCorrelationOut = AudioMetrics::stereoCorrelation(output);

        result.midSideRatioIn = AudioMetrics::midSideEnergyRatio(input);
        result.midSideRatioOut = AudioMetrics::midSideEnergyRatio(output);
    }

    if (testCase.expectSilence)
    {
        result.silenceSafe = AudioMetrics::isEffectivelySilent(output);
        if (!result.silenceSafe)
        {
            result.passed = false;
            result.notes.add("Silence test failed: output is not silent.");
        }
    }

    if (testCase.expectImpulse)
    {
        result.latencySamplesMeasured = AudioMetrics::measureImpulseLatencySamples(input, output);
        if (result.latencySamplesMeasured < 0)
        {
            result.passed = false;
            result.notes.add("Impulse latency could not be measured.");
        }
    }

    if (testCase.expectStereoStability && input.getNumChannels() >= 2)
    {
        const float corrDelta = std::abs(result.stereoCorrelationOut - result.stereoCorrelationIn);
        if (corrDelta > 0.20f)
            result.notes.add("Large stereo correlation shift detected.");
    }

    if (result.outputPeak > 1.1f)
        result.notes.add("Output peak exceeds 1.1; possible clipping risk.");

    return result;
}
