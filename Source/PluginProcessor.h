#pragma once
#include <JuceHeader.h>

struct DenoiseState;

class NoiseSuppressorProcessor : public juce::AudioProcessor
{
public:
    NoiseSuppressorProcessor();
    ~NoiseSuppressorProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    //==============================================================================
    const juce::String getName() const override { return "Noise Suppressor Theory"; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    //==============================================================================
    int getNumPrograms() override    { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    //==============================================================================
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}

    juce::AudioProcessorValueTreeState apvts;

private:
    //==============================================================================
    static constexpr int fftOrder = 11;
    static constexpr int fftSize  = 1 << fftOrder;
    static constexpr int hopSize  = fftSize / 4;  // 75% overlap

    struct ChannelState
    {
        std::vector<float> fftData;
        std::vector<float> noiseFloor;
        std::vector<float> smoothedGain;
        std::vector<float> prevSnrPost;
        std::vector<float> prevDDGain;
        int framesProcessed = 0;

        void initialise()
        {
            fftData.assign (fftSize * 2, 0.0f);
            noiseFloor.assign (fftSize / 2 + 1, 1.0e-6f);
            smoothedGain.assign (fftSize / 2 + 1, 1.0f);
            prevSnrPost.assign (fftSize / 2 + 1, 1.0f);
            prevDDGain.assign  (fftSize / 2 + 1, 1.0f);
            framesProcessed = 0;
        }

        void reset()
        {
            std::fill (fftData.begin(), fftData.end(), 0.0f);
            std::fill (noiseFloor.begin(), noiseFloor.end(), 1.0e-6f);
            std::fill (smoothedGain.begin(), smoothedGain.end(), 1.0f);
            std::fill (prevSnrPost.begin(), prevSnrPost.end(), 1.0f);
            std::fill (prevDDGain.begin(),  prevDDGain.end(),  1.0f);
            framesProcessed = 0;
        }
    };

    juce::dsp::FFT fft { fftOrder };

    juce::dsp::WindowingFunction<float> window
    {
        (size_t) fftSize,
        juce::dsp::WindowingFunction<float>::hann
    };

    juce::AudioBuffer<float> inputBuffer;
    juce::AudioBuffer<float> outputBuffer;
    std::vector<ChannelState> channelStates;

    struct RnnoiseChannelState
    {
        DenoiseState* denoise = nullptr;
        std::vector<float> hostInFrame;
        std::vector<float> hostDryFrame;
        std::vector<float> hostOutFrame;
        std::vector<float> modelInFrame;
        std::vector<float> modelOutFrame;
        int inPos = 0;
        int outPos = 0;
    };

    std::vector<RnnoiseChannelState> rnnoiseStates;
    bool rnnoiseReady = false;
    int rnnoiseFrameSize = 0;
    int rnnoiseHostFrameSize = 0;

    int inputBufferWritePos  = 0;
    int samplesUntilNextHop  = 0;
    int outputBufferReadPos  = 0;
    int outputBufferWritePos = 0;

    float overlapScale = 1.0f;
    double currentSampleRate = 44100.0;
    float outputCompSmoothed = 1.0f;

    void prepareRnnoise (int numChannels);
    void releaseRnnoise();
    void processBlockWithRnnoise (juce::AudioBuffer<float>& buffer,
                                  float threshold,
                                  float aggression,
                                  float quality);

    void processFrame (int channel, float threshold);
    void updateNoiseFloor (ChannelState& state, float threshold);
    void applySpectralGain (ChannelState& state, float threshold);

    static float getMagnitudeForBin (const std::vector<float>& fftData, int bin);
    static void getComplexForBin (const std::vector<float>& fftData, int bin, float& real, float& imag);
    static void setComplexForBin (std::vector<float>& fftData, int bin, float real, float imag);

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NoiseSuppressorProcessor)
};
