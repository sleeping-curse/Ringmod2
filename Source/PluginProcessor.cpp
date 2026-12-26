
#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    constexpr float twoTo32 = 4294967296.0f;
    constexpr float inverseTwo31 = 1.0f / 2147483648.0f;

    // Original sine approximation. Kept unchanged for Shape = 0%.
    float ringModSine(uint32_t phase)
    {
        const float x =
            static_cast<float>(static_cast<int32_t>(phase)) * inverseTwo31;

        const float ax = std::abs(x);
        const float y = 4.0f * x * (1.0f - ax);

        return y + 0.225f * (y * std::abs(y) - y);
    }

    // Triangle aligned in phase with the original sine:
    // phase 0   = zero, rising
    // phase 1/4 = +1
    // phase 1/2 = zero, falling
    // phase 3/4 = -1
    float ringModTriangle(uint32_t phase)
    {
        const float x = static_cast<float>(phase) / twoTo32;

        if (x < 0.25f)
            return 4.0f * x;

        if (x < 0.75f)
            return 2.0f - 4.0f * x;

        return 4.0f * x - 4.0f;
    }

    // Shape: 0.0 = sine, 1.0 = triangle.
    float ringModCarrier(uint32_t phase, float shape)
    {
        const float sine = ringModSine(phase);

        if (shape <= 0.0f)
            return sine;

        const float triangle = ringModTriangle(phase);

        if (shape >= 1.0f)
            return triangle;

        return sine + shape * (triangle - sine);
    }

    float flushState(float value)
    {
        return (std::abs(value) < 1.0e-20f || std::abs(value) > 16.0f)
            ? 0.0f : value;
    }

    float detectPitchYIN(
        const float* samples,
        int size,
        float sampleRate,
        float& confidence)
    {
        constexpr float threshold = 0.15f;
        constexpr float minFrequency = 60.0f;
        constexpr float maxFrequency = 1200.0f;

        const int minTau = static_cast<int>(sampleRate / maxFrequency);

        const int maxTau = juce::jmin(
            size / 2 - 1,
            static_cast<int>(sampleRate / minFrequency));

        confidence = 0.0f;

        if (maxTau <= minTau)
            return 0.0f;

        std::array<float, 1024> difference{};

        for (int tau = 1; tau <= maxTau; ++tau)
        {
            float sum = 0.0f;

            for (int i = 0; i < size / 2; ++i)
            {
                const float delta = samples[i] - samples[i + tau];
                sum += delta * delta;
            }

            difference[static_cast<size_t>(tau)] = sum;
        }

        float runningSum = 0.0f;

        for (int tau = 1; tau <= maxTau; ++tau)
        {
            runningSum += difference[static_cast<size_t>(tau)];

            difference[static_cast<size_t>(tau)] =
                difference[static_cast<size_t>(tau)] * tau
                / juce::jmax(runningSum, 1.0e-12f);
        }

        int selectedTau = 0;

        for (int tau = minTau; tau <= maxTau; ++tau)
        {
            if (difference[static_cast<size_t>(tau)] < threshold)
            {
                while (tau + 1 <= maxTau
                    && difference[static_cast<size_t>(tau + 1)]
                    < difference[static_cast<size_t>(tau)])
                {
                    ++tau;
                }

                selectedTau = tau;
                break;
            }
        }

        if (selectedTau == 0)
            return 0.0f;

        const float value =
            difference[static_cast<size_t>(selectedTau)];

        confidence = juce::jlimit(0.0f, 1.0f, 1.0f - value);

        return sampleRate / static_cast<float>(selectedTau);
    }
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout
Ringmod2AudioProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "shape", 1 },
        "Shape",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    juce::NormalisableRange<float> frequencyRange(20.0f, 5000.0f);
    frequencyRange.setSkewForCentre(316.23f);

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "frequency", 1 },
        "Frequency",
        frequencyRange,
        440.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "mix", 1 },
        "Mix",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f),
        100.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "level", 1 },
        "Level",
        juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ "pitchTracking", 1 },
        "Pitch Tracking",
        true));

    juce::NormalisableRange<float> ratioRange(0.05f, 2.5f, 0.01f);
    ratioRange.setSkewForCentre(1.0f);

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "ratio", 1 },
        "Ratio",
        ratioRange,
        0.5f));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "glide", 1 },
        "Glide",
        juce::NormalisableRange<float>(0.0f, 500.0f, 1.0f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    return layout;
}

//==============================================================================
Ringmod2AudioProcessor::Ringmod2AudioProcessor()
#ifndef JucePlugin_PreferredChannelConfigurations
    : AudioProcessor(BusesProperties()
#if ! JucePlugin_IsMidiEffect
#if ! JucePlugin_IsSynth
        .withInput("Input", juce::AudioChannelSet::stereo(), true)
#endif
        .withOutput("Output", juce::AudioChannelSet::stereo(), true)
#endif
    ),
    parameters(*this, nullptr, "PARAMETERS", createParameterLayout())
#else
    : parameters(*this, nullptr, "PARAMETERS", createParameterLayout())
#endif
{
}

const juce::String Ringmod2AudioProcessor::getName() const
{
    return JucePlugin_Name;
}

bool Ringmod2AudioProcessor::acceptsMidi() const
{
#if JucePlugin_WantsMidiInput
    return true;
#else
    return false;
#endif
}

bool Ringmod2AudioProcessor::producesMidi() const
{
#if JucePlugin_ProducesMidiOutput
    return true;
#else
    return false;
#endif
}

bool Ringmod2AudioProcessor::isMidiEffect() const
{
#if JucePlugin_IsMidiEffect
    return true;
#else
    return false;
#endif
}

double Ringmod2AudioProcessor::getTailLengthSeconds() const
{
    return 0.0;
}

int Ringmod2AudioProcessor::getNumPrograms()
{
    return 1;
}

int Ringmod2AudioProcessor::getCurrentProgram()
{
    return 0;
}

void Ringmod2AudioProcessor::setCurrentProgram(int index)
{
    juce::ignoreUnused(index);
}

const juce::String Ringmod2AudioProcessor::getProgramName(int index)
{
    juce::ignoreUnused(index);
    return {};
}

void Ringmod2AudioProcessor::changeProgramName(
    int index,
    const juce::String& newName)
{
    juce::ignoreUnused(index, newName);
}

//==============================================================================
void Ringmod2AudioProcessor::prepareToPlay(
    double sampleRate,
    int samplesPerBlock)
{
    juce::ignoreUnused(samplesPerBlock);

    hostSampleRate = sampleRate;

    smoothingCoefficient = 1.0f - std::exp(
        -1.0f / (0.010f * static_cast<float>(hostSampleRate)));

    dcCoefficient = std::exp(
        -2.0f * juce::MathConstants<float>::pi * 10.0f
        / static_cast<float>(hostSampleRate));

    for (auto& state : channelState)
        state = {};
}

void Ringmod2AudioProcessor::releaseResources()
{
}

#ifndef JucePlugin_PreferredChannelConfigurations
bool Ringmod2AudioProcessor::isBusesLayoutSupported(
    const BusesLayout& layouts) const
{
#if JucePlugin_IsMidiEffect
    juce::ignoreUnused(layouts);
    return true;
#else
    const auto output = layouts.getMainOutputChannelSet();

    if (output != juce::AudioChannelSet::mono()
        && output != juce::AudioChannelSet::stereo())
        return false;

#if ! JucePlugin_IsSynth
    if (output != layouts.getMainInputChannelSet())
        return false;
#endif

    return true;
#endif
}
#endif

//==============================================================================

void Ringmod2AudioProcessor::processBlock(
    juce::AudioBuffer<float>& buffer,
    juce::MidiBuffer& midiMessages)
{
    juce::ignoreUnused(midiMessages);
    juce::ScopedNoDenormals noDenormals;

    const int numChannels = juce::jmin(buffer.getNumChannels(), 2);
    const int numSamples = buffer.getNumSamples();

    const float glideMs =
        parameters.getRawParameterValue("glide")->load();

    // Feed pitch tracker with mono input before ring modulation.
    for (int i = 0; i < numSamples; ++i)
    {
        float monoInput = 0.0f;

        for (int channel = 0; channel < numChannels; ++channel)
            monoInput += buffer.getReadPointer(channel)[i];

        monoInput /= static_cast<float>(
            juce::jmax(1, numChannels));

        pitchBuffer[static_cast<size_t>(pitchWritePosition)] = monoInput;

        pitchWritePosition =
            (pitchWritePosition + 1) % pitchBufferSize;

        pitchSamplesCollected = juce::jmin(
            pitchSamplesCollected + 1,
            pitchBufferSize);

        ++pitchSamplesSinceAnalysis;

        if (pitchSamplesCollected == pitchBufferSize
            && pitchSamplesSinceAnalysis >= pitchHopSize)
        {
            pitchSamplesSinceAnalysis = 0;

            std::array<float, pitchBufferSize> orderedBuffer{};

            for (int n = 0; n < pitchBufferSize; ++n)
            {
                const int index =
                    (pitchWritePosition + n) % pitchBufferSize;

                orderedBuffer[static_cast<size_t>(n)] =
                    pitchBuffer[static_cast<size_t>(index)];
            }

            float confidence = 0.0f;

            detectedFrequency = detectPitchYIN(
                orderedBuffer.data(),
                pitchBufferSize,
                static_cast<float>(hostSampleRate),
                confidence);

            if (confidence < 0.80f)
                detectedFrequency = 0.0f;

            if (detectedFrequency > 0.0f)
            {
                if (smoothedFrequency <= 0.0f || glideMs <= 0.0f)
                {
                    smoothedFrequency = detectedFrequency;
                }
                else
                {
                    const float glideSeconds = glideMs * 0.001f;

                    const float alpha = 1.0f - std::exp(
                        -static_cast<float>(pitchHopSize)
                        / (static_cast<float>(hostSampleRate)
                            * glideSeconds));

                    smoothedFrequency += alpha
                        * (detectedFrequency - smoothedFrequency);
                }
            }
        }
    }

    const float manualFrequency =
        parameters.getRawParameterValue("frequency")->load();

    const bool pitchTracking =
        parameters.getRawParameterValue("pitchTracking")->load() > 0.5f;

    const float ratio =
        parameters.getRawParameterValue("ratio")->load();

    const float shape =
        parameters.getRawParameterValue("shape")->load() * 0.01f;

    const float targetMix =
        parameters.getRawParameterValue("mix")->load() * 0.01f;

    const float levelDb =
        parameters.getRawParameterValue("level")->load();

    const float targetGain =
        juce::Decibels::decibelsToGain(levelDb);

    float frequency = manualFrequency;

    if (pitchTracking && smoothedFrequency > 0.0f)
    {
        frequency = smoothedFrequency * ratio;
        frequency = juce::jlimit(20.0f, 5000.0f, frequency);
    }

    const float targetIncrement =
        frequency * twoTo32 / static_cast<float>(hostSampleRate);

    const float k = smoothingCoefficient;

    for (int channel = 0; channel < numChannels; ++channel)
    {
        auto* data = buffer.getWritePointer(channel);
        auto& state = channelState[channel];

        if (!state.primed)
        {
            state.increment = targetIncrement;
            state.mix = targetMix;
            state.gain = targetGain;
            state.primed = true;
        }

        uint32_t phase = state.phase;
        float increment = state.increment;
        float mix = state.mix;
        float gain = state.gain;

        float previousInput = state.previousInput;
        float previousOutput = state.previousOutput;

        for (int i = 0; i < numSamples; ++i)
        {
            increment += k * (targetIncrement - increment);
            mix += k * (targetMix - mix);
            gain += k * (targetGain - gain);

            const float carrier = ringModCarrier(phase, shape);

            phase += static_cast<uint32_t>(increment);

            const float input = data[i];

            const float filtered =
                input - previousInput + dcCoefficient * previousOutput;

            previousInput = input;
            previousOutput = filtered;

            data[i] =
                (input + mix * (filtered * carrier - input)) * gain;
        }

        state.phase = phase;
        state.increment = increment;
        state.mix = mix;
        state.gain = gain;
        state.previousInput = previousInput;
        state.previousOutput = flushState(previousOutput);
    }

    // Keep oscillator phase coherent between left and right channels.
    if (numChannels == 2)
        channelState[1].phase = channelState[0].phase;
}


//==============================================================================
bool Ringmod2AudioProcessor::hasEditor() const
{
    return true;
}

juce::AudioProcessorEditor* Ringmod2AudioProcessor::createEditor()
{
    return new Ringmod2AudioProcessorEditor(*this);
}

void Ringmod2AudioProcessor::getStateInformation(
    juce::MemoryBlock& destData)
{
    auto state = parameters.copyState();

    std::unique_ptr<juce::XmlElement> xml(state.createXml());

    copyXmlToBinary(*xml, destData);
}

void Ringmod2AudioProcessor::setStateInformation(
    const void* data,
    int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml(
        getXmlFromBinary(data, sizeInBytes));

    if (xml != nullptr && xml->hasTagName(parameters.state.getType()))
        parameters.replaceState(juce::ValueTree::fromXml(*xml));
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new Ringmod2AudioProcessor();
}
