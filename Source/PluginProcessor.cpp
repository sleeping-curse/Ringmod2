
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
    float polyBlep(float t, float dt)
    {
        if (dt <= 0.0f)
            return 0.0f;

        if (t < dt)
        {
            t /= dt;
            return t + t - t * t - 1.0f;
        }

        if (t > 1.0f - dt)
        {
            t = (t - 1.0f) / dt;
            return t * t + t + t + 1.0f;
        }

        return 0.0f;
    }

    // Partial ratios of the inharmonic cluster at 100% spread.
    constexpr float clusterRatios[] =
    {
        1.0f, 1.414f, 1.732f, 2.236f, 2.757f, 3.317f,
        3.873f, 4.583f, 5.196f, 5.831f, 6.481f, 7.211f
    };

    // FM: maximum phase deviation in cycles (8 radians).
    constexpr float maxFmCycles = 1.2732395f;

    float clusterRatio(int index, float spread)
    {
        return 1.0f + spread * (clusterRatios[index] - 1.0f);
    }

    uint32_t scaledIncrement(float increment, float ratio)
    {
        return static_cast<uint32_t>(static_cast<uint64_t>(increment * ratio));
    }

    // Phase distortion, identical on both half cycles so it adds no DC.
    float distortedSine(uint32_t phase, float amount)
    {
        const uint32_t half = phase & 0x80000000u;
        const float x = static_cast<float>(phase & 0x7fffffffu) * inverseTwo31;
        const float knee = 0.5f - 0.46f * amount;

        const float warped = x < knee
            ? 0.5f * x / knee
            : 0.5f + 0.5f * (x - knee) / (1.0f - knee);

        const float limited = juce::jlimit(0.0f, 0.999999f, warped);

        return ringModSine(half + static_cast<uint32_t>(limited * 2147483648.0f));
    }

    float fmSine(uint32_t phase, uint32_t modulatorPhase, float depth)
    {
        const float offset =
            ringModSine(modulatorPhase) * depth * maxFmCycles;

        return ringModSine(phase + static_cast<uint32_t>(
            static_cast<int64_t>(offset * twoTo32)));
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

        float runningSum = 0.0f;
        float value = 0.0f;
        int selectedTau = 0;

        for (int tau = 1; tau <= maxTau; ++tau)
        {
            // Independent partial sums let the CPU run them in parallel.
            float acc[8] = {};

            for (int i = 0; i + 8 <= size / 2; i += 8)
            {
                for (int j = 0; j < 8; ++j)
                {
                    const float delta = samples[i + j] - samples[i + j + tau];
                    acc[j] += delta * delta;
                }
            }

            const float sum = ((acc[0] + acc[1]) + (acc[2] + acc[3]))
                + ((acc[4] + acc[5]) + (acc[6] + acc[7]));

            runningSum += sum;

            const float normalised =
                sum * tau / juce::jmax(runningSum, 1.0e-12f);

            if (selectedTau == 0)
            {
                if (tau >= minTau && normalised < threshold)
                {
                    selectedTau = tau;
                    value = normalised;
                }
            }
            else if (normalised < value)
            {
                selectedTau = tau;
                value = normalised;
            }
            else
            {
                break; // bottom of the first valid dip: nothing left to search
            }
        }

        if (selectedTau == 0)
            return 0.0f;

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
        juce::AudioParameterFloatAttributes()));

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

    juce::NormalisableRange<float> fmRange(1.0f, 5000.0f, 0.1f);
    fmRange.setSkewForCentre(200.0f);

    juce::NormalisableRange<float> detuneRange(0.0f, 1200.0f, 0.1f);
    detuneRange.setSkewForCentre(50.0f);

    for (int slot = 0; slot < 2; ++slot)
    {
        const juce::String id = slot == 0 ? "a" : "b";
        const juce::String name = slot == 0 ? "A " : "B ";

        auto addFloat = [&](const char* suffix, const char* label,
            juce::NormalisableRange<float> range,
            float defaultValue, const char* unit)
            {
                layout.add(std::make_unique<juce::AudioParameterFloat>(
                    juce::ParameterID{ id + suffix, 2 }, name + label,
                    range, defaultValue,
                    juce::AudioParameterFloatAttributes().withLabel(unit)));
            };

        layout.add(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID{ slot == 0 ? "genA" : "genB", 2 },
            slot == 0 ? "Generator A" : "Generator B",
            getGeneratorNames(),
            slot == 0 ? sine : triangle));

        layout.add(std::make_unique<juce::AudioParameterInt>(
            juce::ParameterID{ id + "Partials", 2 }, name + "Partials",
            2, maxPartials, 6));

        addFloat("Spread", "Spread", { 0.0f, 100.0f, 0.1f }, 35.0f, "%");
        addFloat("FmFreq", "FM Frequency", fmRange, 170.0f, "Hz");
        addFloat("FmDepth", "FM Depth", { 0.0f, 100.0f, 0.1f }, 35.0f, "%");
        addFloat("PdAmount", "PD Amount", { 0.0f, 100.0f, 0.1f }, 50.0f, "%");
        addFloat("Detune", "Detune", detuneRange, 25.0f, "ct");
    }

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
    for (int slot = 0; slot < 2; ++slot)
    {
        const juce::String id = slot == 0 ? "a" : "b";
        auto& p = generatorParameters[static_cast<size_t>(slot)];
        auto get = [this](const juce::String& paramId)
            {
                return parameters.getRawParameterValue(paramId);
            };

        p.type = get(slot == 0 ? "genA" : "genB");
        p.partials = get(id + "Partials");
        p.spread = get(id + "Spread");
        p.fmHz = get(id + "FmFreq");
        p.fmDepth = get(id + "FmDepth");
        p.pdAmount = get(id + "PdAmount");
        p.detune = get(id + "Detune");
    }
}

//==============================================================================
juce::StringArray Ringmod2AudioProcessor::getGeneratorNames()
{
    return { "Sine", "Triangle", "Inharmonic Cluster", "FM",
             "Phase Distortion", "Dual Carrier", "Square", "Sawtooth" };
}

Ringmod2AudioProcessor::GeneratorSettings
Ringmod2AudioProcessor::getGeneratorSettings(int slot) const
{
    const auto& p = generatorParameters[static_cast<size_t>(slot)];

    GeneratorSettings s;
    s.type = juce::roundToInt(p.type->load());
    s.partials = juce::roundToInt(p.partials->load());
    s.spread = p.spread->load() * 0.01f;
    s.fmHz = p.fmHz->load();
    s.fmDepth = p.fmDepth->load() * 0.01f;
    s.pdAmount = p.pdAmount->load() * 0.01f;
    s.detuneCents = p.detune->load();
    return s;
}

float Ringmod2AudioProcessor::renderGenerator(
    int type, GeneratorState& state, float phaseIncrement)
{
    switch (type)
    {
    case triangle:
        return ringModTriangle(state.phase);

    case square:
    {
        const float t = static_cast<float>(state.phase) / twoTo32;
        const float dt = juce::jlimit(0.000001f, 0.499f, phaseIncrement);

        float value = (t < 0.5f) ? 1.0f : -1.0f;
        value += polyBlep(t, dt);
        value -= polyBlep(std::fmod(t + 0.5f, 1.0f), dt);
        return value;
    }

    case sawtooth:
    {
        const float t = static_cast<float>(state.phase) / twoTo32;
        const float dt = juce::jlimit(0.000001f, 0.499f, phaseIncrement);

        return 2.0f * t - 1.0f - polyBlep(t, dt);
    }

    case fm:
        return fmSine(state.phase, state.modulatorPhase,
            state.fmDepth);

    case phaseDistortion:
        return distortedSine(state.phase, state.pdAmount);

    case dualCarrier:
        return 0.5f * (ringModSine(state.phase)
            + ringModSine(state.secondPhase));

    case cluster:
    {
        float sum = 0.0f;
        float power = 0.0f;

        for (size_t n = 0; n < state.partialPhase.size(); ++n)
        {
            const float g = state.partialGain[n];
            sum += g * ringModSine(state.partialPhase[n]);
            power += g * g;
        }

        return sum / std::sqrt(juce::jmax(1.0f, power));
    }

    default:
        return ringModSine(state.phase);
    }
}

float Ringmod2AudioProcessor::previewSample(
    const GeneratorSettings& s, double cycles, double carrierHz)
{
    auto toPhase = [](double value)
        {
            return static_cast<uint32_t>(
                (value - std::floor(value)) * 4294967295.0);
        };

    const uint32_t phase = toPhase(cycles);

    switch (s.type)
    {
    case triangle:
        return ringModTriangle(phase);

    case square:
        return (phase < 0x80000000u) ? 1.0f : -1.0f;

    case sawtooth:
        return 2.0f * (static_cast<float>(phase) / twoTo32) - 1.0f;

    case phaseDistortion:
        return distortedSine(phase, s.pdAmount);

    case fm:
        return fmSine(phase,
            toPhase(cycles * s.fmHz / juce::jmax(1.0, carrierHz)),
            s.fmDepth);

    case dualCarrier:
        return 0.5f * (ringModSine(phase) + ringModSine(toPhase(
            cycles * std::pow(2.0, s.detuneCents / 1200.0))));

    case cluster:
    {
        float sum = 0.0f;

        for (int n = 0; n < s.partials; ++n)
            sum += ringModSine(toPhase(cycles * clusterRatio(n, s.spread)));

        return sum / std::sqrt(static_cast<float>(juce::jmax(1, s.partials)));
    }

    default:
        return ringModSine(phase);
    }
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

    fadeStep = 1.0f / (0.010f * static_cast<float>(hostSampleRate));

    for (auto& state : channelState)
    {
        state = {};
    }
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

    const bool analysisNeeded =
        parameters.getRawParameterValue("pitchTracking")->load() > 0.5f;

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

            if (!analysisNeeded)
                continue;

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

    const float targetShape =
        parameters.getRawParameterValue("shape")->load() * 0.01f;

    const std::array<GeneratorSettings, 2> settings
    {
        getGeneratorSettings(0), getGeneratorSettings(1)
    };

    const std::array<float, 2> targetDetune
    {
        std::pow(2.0f, settings[0].detuneCents / 1200.0f),
        std::pow(2.0f, settings[1].detuneCents / 1200.0f)
    };

    const float nyquistLimit = 0.45f * twoTo32;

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
            state.shape = targetShape;

            for (size_t slot = 0; slot < 2; ++slot)
            {
                auto& gen = state.generators[slot];
                const auto& s = settings[slot];

                gen.type = gen.previousType = s.type;
                gen.fade = 1.0f;
                gen.spread = s.spread;
                gen.fmHz = s.fmHz;
                gen.fmDepth = s.fmDepth;
                gen.pdAmount = s.pdAmount;
                gen.detuneRatio = targetDetune[slot];

                for (int n = 0; n < maxPartials; ++n)
                    gen.partialGain[static_cast<size_t>(n)] =
                    n < s.partials ? 1.0f : 0.0f;
            }

            state.primed = true;
        }

        // Tracked pitch is applied immediately; manual frequency is smoothed.
        if (pitchTracking && smoothedFrequency > 0.0f)
            state.increment = targetIncrement;

        float shape = state.shape;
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

            shape += k * (targetShape - shape);

            // Snap the end positions so an unused generator can be skipped.
            if (std::abs(targetShape - shape) < 1.0e-5f)
                shape = targetShape;

            std::array<float, 2> signal{};

            for (size_t slot = 0; slot < 2; ++slot)
            {
                auto& gen = state.generators[slot];
                const auto& s = settings[slot];

                gen.spread += k * (s.spread - gen.spread);
                gen.fmHz += k * (s.fmHz - gen.fmHz);
                gen.fmDepth += k * (s.fmDepth - gen.fmDepth);
                gen.pdAmount += k * (s.pdAmount - gen.pdAmount);
                gen.detuneRatio += k * (targetDetune[slot] - gen.detuneRatio);

                // A new switch waits for the running crossfade to finish.
                if (s.type != gen.type && gen.fade >= 1.0f)
                {
                    gen.previousType = gen.type;
                    gen.type = s.type;
                    gen.fade = 0.0f;
                }

                const auto uses = [&gen](int type)
                    {
                        return gen.type == type
                            || (gen.fade < 1.0f && gen.previousType == type);
                    };

                const bool usesCluster = uses(cluster);

                for (int n = 0; usesCluster && n < maxPartials; ++n)
                {
                    const auto index = static_cast<size_t>(n);
                    const bool audible = n < s.partials
                        && increment * clusterRatio(n, gen.spread) < nyquistLimit;

                    gen.partialGain[index] +=
                        k * ((audible ? 1.0f : 0.0f) - gen.partialGain[index]);
                }

                const bool audibleSlot =
                    slot == 0 ? shape < 1.0f : shape > 0.0f;

                if (audibleSlot)
                {
                    const float phaseIncrement = increment / twoTo32;
                    float value = renderGenerator(gen.type, gen, phaseIncrement);

                    if (gen.fade < 1.0f)
                    {
                        const float previous = renderGenerator(
                            gen.previousType, gen, phaseIncrement);

                        value = previous + gen.fade * (value - previous);
                    }

                    signal[slot] = value;
                }

                gen.fade = juce::jmin(1.0f, gen.fade + fadeStep);

                // All oscillators advance, whichever generator is selected.
                gen.phase += static_cast<uint32_t>(increment);
                gen.secondPhase += scaledIncrement(increment, gen.detuneRatio);
                gen.modulatorPhase += static_cast<uint32_t>(
                    gen.fmHz * twoTo32 / static_cast<float>(hostSampleRate));

                for (int n = 0; usesCluster && n < maxPartials; ++n)
                    gen.partialPhase[static_cast<size_t>(n)] +=
                    scaledIncrement(increment, clusterRatio(n, gen.spread));
            }

            const float carrier =
                signal[0] + shape * (signal[1] - signal[0]);

            const float input = data[i];

            const float filtered =
                input - previousInput + dcCoefficient * previousOutput;

            previousInput = input;
            previousOutput = filtered;

            data[i] =
                (input + mix * (filtered * carrier - input)) * gain;
        }

        state.shape = shape;
        state.increment = increment;
        state.mix = mix;
        state.gain = gain;
        state.previousInput = previousInput;
        state.previousOutput = flushState(previousOutput);
    }

    // Keep oscillator phase coherent between left and right channels.
    if (numChannels == 2)
        channelState[1].generators = channelState[0].generators;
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
