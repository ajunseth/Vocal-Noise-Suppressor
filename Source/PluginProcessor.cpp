#include "PluginProcessor.h"
#include "PluginEditor.h"

extern "C"
{
#include "rnnoise.h"
}

namespace
{
    constexpr double kRnnoiseNativeSampleRate = 48000.0;

    void resampleFrameLinear (const std::vector<float>& input, std::vector<float>& output)
    {
        const int inCount  = (int) input.size();
        const int outCount = (int) output.size();

        if (inCount <= 0 || outCount <= 0)
            return;

        if (inCount == 1 || outCount == 1)
        {
            const float value = input.front();
            std::fill (output.begin(), output.end(), value);
            return;
        }

        const double step = (double) (inCount - 1) / (double) (outCount - 1);

        for (int i = 0; i < outCount; ++i)
        {
            const double pos = step * (double) i;
            const int idx = juce::jlimit (0, inCount - 1, (int) pos);
            const int nextIdx = juce::jmin (idx + 1, inCount - 1);
            const float frac = (float) (pos - (double) idx);
            output[(size_t) i] = input[(size_t) idx]
                               + (input[(size_t) nextIdx] - input[(size_t) idx]) * frac;
        }
    }
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout
NoiseSuppressorProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        "threshold", "Threshold",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f),
        0.85f));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        "aggression", "Aggression",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f),
        0.70f));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        "quality", "Quality",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f),
        0.80f));

    return layout;
}

//==============================================================================
NoiseSuppressorProcessor::NoiseSuppressorProcessor()
    : AudioProcessor (BusesProperties()
        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", createParameterLayout())
{
}

NoiseSuppressorProcessor::~NoiseSuppressorProcessor() {}

void NoiseSuppressorProcessor::prepareRnnoise (int numChannels)
{
    releaseRnnoise();

    rnnoiseFrameSize = rnnoise_get_frame_size();
    rnnoiseHostFrameSize = juce::jmax (1, (int) std::lround ((double) rnnoiseFrameSize
                                                              * currentSampleRate
                                                              / kRnnoiseNativeSampleRate));

    if (rnnoiseFrameSize <= 0 || numChannels <= 0)
        return;

    rnnoiseStates.resize ((size_t) numChannels);

    for (auto& state : rnnoiseStates)
    {
        state.denoise = rnnoise_create (nullptr);
        if (state.denoise == nullptr)
        {
            releaseRnnoise();
            return;
        }

        state.hostInFrame.assign ((size_t) rnnoiseHostFrameSize, 0.0f);
        state.hostDryFrame.assign ((size_t) rnnoiseHostFrameSize, 0.0f);
        state.hostOutFrame.assign ((size_t) rnnoiseHostFrameSize, 0.0f);
        state.modelInFrame.assign ((size_t) rnnoiseFrameSize, 0.0f);
        state.modelOutFrame.assign ((size_t) rnnoiseFrameSize, 0.0f);
        state.inPos = 0;
        state.outPos = rnnoiseHostFrameSize;
    }

    rnnoiseReady = true;
}

void NoiseSuppressorProcessor::releaseRnnoise()
{
    for (auto& state : rnnoiseStates)
    {
        if (state.denoise != nullptr)
        {
            rnnoise_destroy (state.denoise);
            state.denoise = nullptr;
        }
    }

    rnnoiseStates.clear();
    rnnoiseReady = false;
    rnnoiseFrameSize = 0;
    rnnoiseHostFrameSize = 0;
}

void NoiseSuppressorProcessor::processBlockWithRnnoise (juce::AudioBuffer<float>& buffer,
                                                        float threshold,
                                                        float aggression,
                                                        float quality)
{
    const int numSamples = buffer.getNumSamples();
    const int numChannels = juce::jmin (buffer.getNumChannels(), (int) rnnoiseStates.size());
    const float suppressionTarget = juce::jlimit (0.0f, 1.0f, 0.55f * threshold + 0.45f * aggression);
    float wetTarget = juce::jmap (suppressionTarget, 0.0f, 1.0f, 0.55f, 1.0f);
    float dryTarget = 1.0f - wetTarget;
    dryTarget += juce::jmap (quality, 0.0f, 1.0f, 0.0f, 0.35f);
    dryTarget = juce::jlimit (0.0f, 0.70f, dryTarget);
    wetTarget = juce::jlimit (0.30f, 1.0f, 1.0f - dryTarget);
    const float mixNorm = juce::jmax (wetTarget + dryTarget, 1.0e-6f);
    const float wet = wetTarget / mixNorm;
    const float dry = dryTarget / mixNorm;

    constexpr float outputTrim = 0.97f;
    constexpr float rnnoiseScale = 32768.0f;
    constexpr float rnnoiseInvScale = 1.0f / rnnoiseScale;

    for (int sample = 0; sample < numSamples; ++sample)
    {
        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto& state = rnnoiseStates[(size_t) ch];
            const float in = buffer.getSample (ch, sample);
            state.hostInFrame[(size_t) state.inPos++] = in;

            float denoisedOut = 0.0f;
            float delayedDryOut = 0.0f;
            if (state.outPos < rnnoiseHostFrameSize)
            {
                denoisedOut = state.hostOutFrame[(size_t) state.outPos];
                delayedDryOut = state.hostDryFrame[(size_t) state.outPos];
                ++state.outPos;
            }

            if (state.inPos >= rnnoiseHostFrameSize)
            {
                resampleFrameLinear (state.hostInFrame, state.modelInFrame);

                // RNNoise is trained on int16-like sample scaling.
                for (int i = 0; i < rnnoiseFrameSize; ++i)
                    state.modelInFrame[(size_t) i] *= rnnoiseScale;

                rnnoise_process_frame (state.denoise, state.modelOutFrame.data(), state.modelInFrame.data());

                for (int i = 0; i < rnnoiseFrameSize; ++i)
                    state.modelOutFrame[(size_t) i] *= rnnoiseInvScale;

                resampleFrameLinear (state.modelOutFrame, state.hostOutFrame);
                state.hostDryFrame = state.hostInFrame;
                state.inPos = 0;
                state.outPos = 0;
            }

            buffer.setSample (ch, sample, outputTrim * (dry * delayedDryOut + wet * denoisedOut));
        }
    }

    for (int ch = numChannels; ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);
}

//==============================================================================
void NoiseSuppressorProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const int numChannels = juce::jmax (1, getTotalNumInputChannels());

    inputBuffer.setSize (numChannels, fftSize * 2);
    inputBuffer.clear();

    outputBuffer.setSize (numChannels, fftSize * 4);
    outputBuffer.clear();

    channelStates.resize ((size_t) numChannels);
    for (auto& state : channelStates)
        state.initialise();

    inputBufferWritePos  = 0;
    samplesUntilNextHop  = hopSize;
    outputBufferReadPos  = 0;
    outputBufferWritePos = 0;

    currentSampleRate = sampleRate;
    outputCompSmoothed = 1.0f;

    prepareRnnoise (numChannels);

    // Practical reconstruction factor for Hann analysis + Hann synthesis with 75% overlap.
    overlapScale = 2.0f / 3.0f;

    setLatencySamples (rnnoiseReady ? rnnoiseHostFrameSize : fftSize);
    juce::ignoreUnused (samplesPerBlock);
}

void NoiseSuppressorProcessor::releaseResources()
{
    releaseRnnoise();
}

//==============================================================================
void NoiseSuppressorProcessor::processBlock (juce::AudioBuffer<float>& buffer,
                                             juce::MidiBuffer& /*midiMessages*/)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples  = buffer.getNumSamples();
    const int numChannels = juce::jmin (buffer.getNumChannels(), inputBuffer.getNumChannels());
    const float threshold = *apvts.getRawParameterValue ("threshold");
    const float aggression = *apvts.getRawParameterValue ("aggression");
    const float quality = *apvts.getRawParameterValue ("quality");

    if (rnnoiseReady)
    {
        processBlockWithRnnoise (buffer, threshold, aggression, quality);
        return;
    }

    // Measure input RMS before processing.
    float inputSumSq = 0.0f;
    for (int ch = 0; ch < numChannels; ++ch)
        for (int s = 0; s < numSamples; ++s)
            inputSumSq += buffer.getSample (ch, s) * buffer.getSample (ch, s);
    const float inputRms = std::sqrt (inputSumSq / (float) (numSamples * numChannels) + 1.0e-10f);
    double outputSumSq = 0.0;

    for (int sample = 0; sample < numSamples; ++sample)
    {
        for (int ch = 0; ch < numChannels; ++ch)
            inputBuffer.setSample (ch, inputBufferWritePos, buffer.getSample (ch, sample));

        inputBufferWritePos = (inputBufferWritePos + 1) % inputBuffer.getNumSamples();
        --samplesUntilNextHop;

        if (samplesUntilNextHop <= 0)
        {
            samplesUntilNextHop += hopSize;

            for (int ch = 0; ch < numChannels; ++ch)
                processFrame (ch, threshold);

            // Advance the write head ONCE per hop, not once per channel.
            outputBufferWritePos = (outputBufferWritePos + hopSize) % outputBuffer.getNumSamples();
        }

        for (int ch = 0; ch < numChannels; ++ch)
        {
            const float out = outputBuffer.getSample (ch, outputBufferReadPos);
            outputBuffer.setSample (ch, outputBufferReadPos, 0.0f);
            buffer.setSample (ch, sample, out);
            outputSumSq += (double) out * (double) out;
        }

        outputBufferReadPos = (outputBufferReadPos + 1) % outputBuffer.getNumSamples();
    }

    for (int ch = numChannels; ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);

    const float outputRms = std::sqrt ((float) (outputSumSq / (double) juce::jmax (1, numSamples * numChannels) + 1.0e-10f));

    // Keep loudness in check, but smooth compensation to avoid audible pumping.
    const float targetCompGain = juce::jlimit (0.18f, 1.0f, inputRms / (outputRms + 1.0e-9f));
    const float compCoeff = (targetCompGain < outputCompSmoothed) ? 0.80f : 0.96f;
    outputCompSmoothed = compCoeff * outputCompSmoothed + (1.0f - compCoeff) * targetCompGain;
    buffer.applyGain (outputCompSmoothed);
}

//==============================================================================
void NoiseSuppressorProcessor::processFrame (int channel, float threshold)
{
    auto& state = channelStates[(size_t) channel];
    auto& fftData = state.fftData;
    const int inputLen  = inputBuffer.getNumSamples();
    const int outputLen = outputBuffer.getNumSamples();

    // Copy the most recent fftSize samples into the real section of the FFT buffer.
    for (int i = 0; i < fftSize; ++i)
    {
        const int readPos = (inputBufferWritePos - fftSize + i + inputLen) % inputLen;
        fftData[(size_t) i] = inputBuffer.getSample (channel, readPos);
    }

    std::fill (fftData.begin() + fftSize, fftData.end(), 0.0f);

    window.multiplyWithWindowingTable (fftData.data(), (size_t) fftSize);
    fft.performRealOnlyForwardTransform (fftData.data());

    updateNoiseFloor (state, threshold);
    applySpectralGain (state, threshold);

    fft.performRealOnlyInverseTransform (fftData.data());
    window.multiplyWithWindowingTable (fftData.data(), (size_t) fftSize);

    for (int i = 0; i < fftSize; ++i)
    {
        const int writePos = (outputBufferWritePos + i) % outputLen;
        outputBuffer.addSample (channel, writePos, fftData[(size_t) i] * overlapScale);
    }
}

//==============================================================================
float NoiseSuppressorProcessor::getMagnitudeForBin (const std::vector<float>& fftData, int bin)
{
    if (bin == 0)
        return std::abs (fftData[0]);

    if (bin == fftSize / 2)
        return std::abs (fftData[1]);

    const float real = fftData[(size_t) (2 * bin)];
    const float imag = fftData[(size_t) (2 * bin + 1)];
    return std::sqrt (real * real + imag * imag);
}

void NoiseSuppressorProcessor::getComplexForBin (const std::vector<float>& fftData,
                                                 int bin,
                                                 float& real,
                                                 float& imag)
{
    if (bin == 0)
    {
        real = fftData[0];
        imag = 0.0f;
        return;
    }

    if (bin == fftSize / 2)
    {
        real = fftData[1];
        imag = 0.0f;
        return;
    }

    real = fftData[(size_t) (2 * bin)];
    imag = fftData[(size_t) (2 * bin + 1)];
}

void NoiseSuppressorProcessor::setComplexForBin (std::vector<float>& fftData,
                                                 int bin,
                                                 float real,
                                                 float imag)
{
    if (bin == 0)
    {
        fftData[0] = real;
        return;
    }

    if (bin == fftSize / 2)
    {
        fftData[1] = real;
        return;
    }

    fftData[(size_t) (2 * bin)]     = real;
    fftData[(size_t) (2 * bin + 1)] = imag;
}

//==============================================================================
void NoiseSuppressorProcessor::updateNoiseFloor (ChannelState& state, float threshold)
{
    constexpr float eps = 1.0e-6f;

    // During the first 20 frames (~230ms) always use the fast noise-like alpha
    // so the noise floor is established from ambient noise at the start of
    // playback, without risking learning speech content as noise.
    const bool warmingUp = state.framesProcessed < 20;
    if (warmingUp) ++state.framesProcessed;

    for (int bin = 0; bin <= fftSize / 2; ++bin)
    {
        const float mag      = getMagnitudeForBin (state.fftData, bin);
        const float oldNoise = juce::jmax (state.noiseFloor[(size_t) bin], eps);
        const float snr      = mag / oldNoise;

        const float signalLikeAlpha = 0.0015f;
        const float snrGate         = juce::jmap (threshold, 0.0f, 1.0f, 1.30f, 2.20f);
        const bool treatAsNoise     = warmingUp || snr < snrGate || (mag < oldNoise * 1.08f);

        float updatedNoise = oldNoise;
        if (treatAsNoise)
        {
            const float noiseLikeAlpha = (mag < oldNoise) ? 0.15f : 0.04f;
            updatedNoise = (1.0f - noiseLikeAlpha) * oldNoise + noiseLikeAlpha * mag;
        }
        else
        {
            const float constrainedMag = juce::jmin (mag, oldNoise * 1.03f);
            updatedNoise = (1.0f - signalLikeAlpha) * oldNoise + signalLikeAlpha * constrainedMag;
            updatedNoise *= 0.9996f;
        }

        state.noiseFloor[(size_t) bin] = juce::jmax (updatedNoise, eps);
    }
}

//==============================================================================
void NoiseSuppressorProcessor::applySpectralGain (ChannelState& state, float threshold)
{
    constexpr float eps     = 1.0e-6f;
    constexpr float alphaDd = 0.992f;

    const float noiseOverestimate = juce::jmap (threshold, 0.0f, 1.0f, 0.90f, 1.60f);
    const float minGain           = juce::jmap (threshold, 0.0f, 1.0f, 0.80f, 0.05f);
    const float attackCoeff       = juce::jmap (threshold, 0.0f, 1.0f, 0.40f, 0.96f);
    constexpr float releaseCoeff  = 0.98f;

    // Per-bin Ephraim-Malah decision-directed Wiener gain.
    std::vector<float> rawGain ((size_t) (fftSize / 2 + 1), 1.0f);

    for (int bin = 0; bin <= fftSize / 2; ++bin)
    {
        const float mag   = getMagnitudeForBin (state.fftData, bin);
        const float noise = juce::jmax (state.noiseFloor[(size_t) bin] * noiseOverestimate, eps);

        const float snrPost   = (mag * mag) / (noise * noise);
        const float gPrev     = state.prevDDGain[(size_t) bin];
        const float xiML      = juce::jmax (0.0f, snrPost - 1.0f);
        const float xiDD      = alphaDd * (gPrev * gPrev * state.prevSnrPost[(size_t) bin])
                              + (1.0f - alphaDd) * xiML;

        const float prevSmooth = state.prevSnrPost[(size_t) bin];
        const float snrAlpha   = (snrPost > prevSmooth) ? 0.65f : 0.80f;
        state.prevSnrPost[(size_t) bin] = snrAlpha * prevSmooth + (1.0f - snrAlpha) * snrPost;

        const float wienerGain = juce::jlimit (minGain, 1.0f, xiDD / (1.0f + xiDD));
        state.prevDDGain[(size_t) bin] = wienerGain;
        rawGain[(size_t) bin] = wienerGain;
    }

    // Three passes of ±7-bin frequency smoothing to suppress musical noise.
    std::vector<float> smoothed ((size_t) (fftSize / 2 + 1), 1.0f);
    for (int pass = 0; pass < 3; ++pass)
    {
        for (int bin = 0; bin <= fftSize / 2; ++bin)
        {
            float weighted = 0.0f, total = 0.0f;
            for (int k = juce::jmax (0, bin - 7); k <= juce::jmin (fftSize / 2, bin + 7); ++k)
            {
                const int d = std::abs (k - bin);
                const float w = (d==0 ? 0.25f : d==1 ? 0.16f : d==2 ? 0.11f : d==3 ? 0.07f
                                                                       : d==4 ? 0.04f : d==5 ? 0.02f
                                                                       : d==6 ? 0.01f : 0.005f);
                weighted += rawGain[(size_t) k] * w;
                total    += w;
            }
            smoothed[(size_t) bin] = weighted / total;
        }
        rawGain = smoothed;
    }

    // Per-bin temporal smoothing and apply to FFT bins.
    for (int bin = 0; bin <= fftSize / 2; ++bin)
    {
        const float target = smoothed[(size_t) bin];
        float& prev        = state.smoothedGain[(size_t) bin];
        const float coeff  = (target < prev) ? attackCoeff : releaseCoeff;
        prev = juce::jmax (minGain, coeff * prev + (1.0f - coeff) * target);

        float real = 0.0f, imag = 0.0f;
        getComplexForBin (state.fftData, bin, real, imag);
        setComplexForBin (state.fftData, bin, real * prev, imag * prev);
    }
}
//==============================================================================
juce::AudioProcessorEditor* NoiseSuppressorProcessor::createEditor()
{
    return new NoiseSuppressorEditor (*this);
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new NoiseSuppressorProcessor();
}
