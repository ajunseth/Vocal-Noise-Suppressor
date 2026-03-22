#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "PluginRenderHarness.h"
#include "TestConfig.h"

static juce::Array<TestCase> createTestCases(const juce::File& audioDir)
{
    juce::Array<TestCase> cases;

    cases.add({ "silence", audioDir.getChildFile("silence.wav"), true,  false, false, false });
    cases.add({ "clean_speech", audioDir.getChildFile("clean_speech.wav"), false, false, false, false });
    cases.add({ "drum_loop", audioDir.getChildFile("drum_loop.wav"), false, false, false, false });
    cases.add({ "full_mix", audioDir.getChildFile("full_mix.wav"), false, false, false, false });
    cases.add({ "speech_fan_0dB", audioDir.getChildFile("speech_fan_0dB.wav"), false, false, false, true });
    cases.add({ "speech_fan_10dB", audioDir.getChildFile("speech_fan_10dB.wav"), false, false, false, true });
    cases.add({ "centered_vocal_diff_noise_LR", audioDir.getChildFile("centered_vocal_diff_noise_LR.wav"), false, true, false, true });
    cases.add({ "stereo_room_ambience", audioDir.getChildFile("stereo_room_ambience.wav"), false, true, false, false });
    cases.add({ "impulse", audioDir.getChildFile("impulse.wav"), false, false, true, false });

    return cases;
}

static juce::Array<TestRunConfig> createRunConfigs()
{
    juce::Array<TestRunConfig> configs;

    for (double sr : { 44100.0, 48000.0 })
        for (int bs : { 64, 128, 256, 512 })
            for (float th : { 0.35f, 0.85f })
                configs.add({ sr, bs, th });

    return configs;
}

static void printResult(const TestResult& r)
{
    juce::String line;
    line << "[TEST] " << r.testName
         << " | sr=" << r.sampleRate
         << " bs=" << r.blockSize
         << " th=" << juce::String(r.threshold, 2)
         << " | cpuMs=" << juce::String(r.wallClockMs, 2)
         << " | rmsIn=" << juce::String(r.inputRms, 6)
         << " rmsOut=" << juce::String(r.outputRms, 6)
         << " rmsDeltaDb=" << juce::String(r.rmsDeltaDb, 2);

    if (r.latencySamplesMeasured >= 0)
        line << " | latency=" << r.latencySamplesMeasured << " samples";

    if (r.stereoCorrelationIn != 0.0f || r.stereoCorrelationOut != 0.0f)
        line << " | corrIn=" << juce::String(r.stereoCorrelationIn, 3)
             << " corrOut=" << juce::String(r.stereoCorrelationOut, 3);

    line << " | " << (r.passed ? "PASS" : "FAIL");
    std::cout << line << std::endl;

    for (const auto& note : r.notes)
        std::cout << "    note: " << note << std::endl;
}

static void writeCsvReport(const juce::File& file, const juce::Array<TestResult>& results)
{
    juce::String csv;
    csv << "testName,sampleRate,blockSize,threshold,wallClockMs,latencySamples,inputRms,outputRms,rmsDeltaDb,inputPeak,outputPeak,corrIn,corrOut,msRatioIn,msRatioOut,passed\n";

    for (const auto& r : results)
    {
        csv << r.testName << ","
            << r.sampleRate << ","
            << r.blockSize << ","
            << r.threshold << ","
            << r.wallClockMs << ","
            << r.latencySamplesMeasured << ","
            << r.inputRms << ","
            << r.outputRms << ","
            << r.rmsDeltaDb << ","
            << r.inputPeak << ","
            << r.outputPeak << ","
            << r.stereoCorrelationIn << ","
            << r.stereoCorrelationOut << ","
            << r.midSideRatioIn << ","
            << r.midSideRatioOut << ","
            << (r.passed ? "1" : "0") << "\n";
    }

    file.replaceWithText(csv);
}

int main(int argc, char* argv[])
{
    juce::ignoreUnused(argc, argv);
    juce::ScopedJuceInitialiser_GUI libraryInitialiser;

    const juce::File repoRoot = juce::File::getCurrentWorkingDirectory();
    const juce::File audioDir = repoRoot.getChildFile("TestAudio");
    const juce::File outputDir = repoRoot.getChildFile("RenderedOutputs");

    if (!outputDir.exists())
        outputDir.createDirectory();

    PluginRenderHarness harness;
    auto testCases = createTestCases(audioDir);
    auto configs   = createRunConfigs();

    juce::Array<TestResult> allResults;

    for (const auto& tc : testCases)
    {
        if (!tc.inputFile.existsAsFile())
        {
            std::cout << "[SKIP] Missing file: " << tc.inputFile.getFullPathName() << std::endl;
            continue;
        }

        for (const auto& cfg : configs)
        {
            NoiseSuppressorProcessor processor;
            auto result = harness.runSingleTest(processor, tc, cfg, outputDir);
            printResult(result);
            allResults.add(result);
        }
    }

    writeCsvReport(outputDir.getChildFile("test_report.csv"), allResults);

    int failCount = 0;
    for (const auto& r : allResults)
        if (!r.passed)
            ++failCount;

    std::cout << "\n========================================\n";
    std::cout << "Total tests: " << allResults.size() << "\n";
    std::cout << "Failures:    " << failCount << "\n";
    std::cout << "Outputs:     " << outputDir.getFullPathName() << "\n";
    std::cout << "========================================\n";

    return failCount == 0 ? 0 : 1;
}
