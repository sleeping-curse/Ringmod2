#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace
{
    constexpr float twoTo32 = 4294967296.0f;
    constexpr float inverseTwo31 = 1.0f / 2147483648.0f;

    // Maximum bounded half-width (in cycles) for SMOOTH on Square and Sawtooth.
    // At SMOOTH = 100%:
    // - Square keeps 68% flat plateaus at exact +1 / -1 with 16% C1-smooth edges.
    // - Sawtooth keeps 84% exact linear ramp with 16% C1-smooth cyclic reset.
    constexpr float maxSmoothWidth = 0.08f;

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

    // Rounds only the triangle's two tips. The straight flanks remain unchanged.
    // The parabolic cap joins the original linear sides with matching slope.
    float smoothedTriangle(uint32_t phase, float smooth)
    {
        const float triangle = ringModTriangle(phase);
        if (smooth <= 0.0f)
            return triangle;

        constexpr float maxTipHalfWidth = 0.08f;
        const float amount = juce::jlimit(0.0f, 1.0f, smooth);
        const float width = maxTipHalfWidth * std::sqrt(amount);
        const float x = static_cast<float>(phase) / twoTo32;
        const bool positiveTip = x < 0.5f;
        const float distance = std::abs(x - (positiveTip ? 0.25f : 0.75f));

        if (distance >= width)
            return triangle;

        const float roundedTip = 1.0f - 2.0f * width
            - 2.0f * distance * distance / width;

        return positiveTip ? roundedTip : -roundedTip;
    }

    // Standard 2-sample PolyBLEP residual (also forms a C1-continuous,
    // overshoot-free transition shaping kernel when evaluated at width w >= dt).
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

    // Computes effective PolyBLEP transition half-width for Square / Sawtooth.
    // - At smooth <= 0.0f: returns dt identically (exact Ringmod2 1.3 behavior).
    // - For smooth > 0.0f: grows monotonically without dead zone toward
    //   max(dt, maxSmoothWidth), never shrinking below dt so anti-aliasing is
    //   always preserved at high frequencies.
    float smoothedTransitionWidth(float dt, float smooth)
    {
        if (smooth <= 0.0f)
            return dt;

        const float clampedSmooth = juce::jlimit(0.0f, 1.0f, smooth);
        const float shaped = clampedSmooth * std::sqrt(clampedSmooth); // smooth^1.5
        const float target = juce::jmax(dt, maxSmoothWidth);

        return juce::jlimit(0.000001f, 0.499f, dt + shaped * (target - dt));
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

    template <size_t N>
    void buildBitReversalTable(std::array<uint16_t, N>& table)
    {
        int bits = 0;
        for (size_t n = N; n > 1; n >>= 1)
            ++bits;

        for (size_t i = 0; i < N; ++i)
        {
            size_t reversed = 0;
            size_t x = i;

            for (int b = 0; b < bits; ++b)
            {
                reversed = (reversed << 1) | (x & 1u);
                x >>= 1;
            }

            table[i] = static_cast<uint16_t>(reversed);
        }
    }
}

//==============================================================================
void Ringmod2AudioProcessor::initPitchFftTables()
{
    buildBitReversalTable(bitRevFull);
    buildBitReversalTable(bitRevHalf);

    // Store exp(+2 * pi * i * k / pitchBufferSize) for k = 0..pitchHalfSize-1.
    // Forward FFT uses -sin; inverse FFT uses +sin.
    constexpr double twoPiOverN =
        2.0 * juce::MathConstants<double>::pi / static_cast<double>(pitchBufferSize);

    for (int k = 0; k < pitchHalfSize; ++k)
    {
        const double angle = twoPiOverN * static_cast<double>(k);
        twiddleCos[static_cast<size_t>(k)] = std::cos(angle);
        twiddleSin[static_cast<size_t>(k)] = std::sin(angle);
    }
}

void Ringmod2AudioProcessor::runComplexFft(
    double* real,
    double* imag,
    int size,
    const uint16_t* bitRev,
    bool inverse) const
{
    for (int i = 0; i < size; ++i)
    {
        const int j = static_cast<int>(bitRev[static_cast<size_t>(i)]);
        if (i < j)
        {
            std::swap(real[i], real[j]);
            std::swap(imag[i], imag[j]);
        }
    }

    const double sinSign = inverse ? 1.0 : -1.0;

    for (int len = 2; len <= size; len <<= 1)
    {
        const int halfLen = len >> 1;
        const int stride = pitchBufferSize / len;

        for (int i = 0; i < size; i += len)
        {
            for (int k = 0; k < halfLen; ++k)
            {
                const auto twIdx = static_cast<size_t>(k * stride);
                const double wr = twiddleCos[twIdx];
                const double wi = sinSign * twiddleSin[twIdx];

                const int idx1 = i + k;
                const int idx2 = idx1 + halfLen;

                const double uReal = real[idx1];
                const double uImag = imag[idx1];
                const double vReal = real[idx2];
                const double vImag = imag[idx2];

                const double tReal = vReal * wr - vImag * wi;
                const double tImag = vReal * wi + vImag * wr;

                real[idx1] = uReal + tReal;
                imag[idx1] = uImag + tImag;
                real[idx2] = uReal - tReal;
                imag[idx2] = uImag - tImag;
            }
        }
    }

    if (inverse)
    {
        const double invSize = 1.0 / static_cast<double>(size);
        for (int i = 0; i < size; ++i)
        {
            real[i] *= invSize;
            imag[i] *= invSize;
        }
    }
}

float Ringmod2AudioProcessor::detectPitchYIN(
    const float* samples,
    float sampleRate,
    float& confidence)
{
    constexpr int size = pitchBufferSize;
    constexpr int half = pitchHalfSize;
    constexpr float threshold = 0.15f;
    constexpr float minFrequency = 60.0f;
    constexpr float maxFrequency = 1200.0f;

    const int minTau = static_cast<int>(sampleRate / maxFrequency);

    const int maxTau = juce::jmin(
        half - 1,
        static_cast<int>(sampleRate / minFrequency));

    confidence = 0.0f;

    if (maxTau <= minTau)
        return 0.0f;

    // Single pass: build prefix sum of squared samples and pack two real
    // vectors into one complex buffer z[n] = a[n] + i * b[n]:
    //   a[n] = samples[n] for n < half, else 0   (zero-padded for exact linear corr)
    //   b[n] = samples[n] for n < size
    double energyAcc = 0.0;
    energyPrefix[0] = 0.0;

    for (int n = 0; n < half; ++n)
    {
        const double x = static_cast<double>(samples[n]);
        fftReal[static_cast<size_t>(n)] = x;
        fftImag[static_cast<size_t>(n)] = x;
        energyAcc += x * x;
        energyPrefix[static_cast<size_t>(n + 1)] = energyAcc;
    }

    for (int n = half; n < size; ++n)
    {
        const double x = static_cast<double>(samples[n]);
        fftReal[static_cast<size_t>(n)] = 0.0;
        fftImag[static_cast<size_t>(n)] = x;
        energyAcc += x * x;
        energyPrefix[static_cast<size_t>(n + 1)] = energyAcc;
    }

    // Silence guard: skip FFT on digital silence (~ -106 dBFS RMS over window).
    // Also avoids the 0/0 spurious 1200 Hz detection on exact digital zeros.
    if (energyAcc < 1.0e-12)
        return 0.0f;

    // Forward complex FFT (size 2048) computes both A[k] and B[k] at once.
    runComplexFft(fftReal.data(), fftImag.data(), size, bitRevFull.data(), false);

    // Unpack A[k] and B[k] using Hermitian symmetry and form C[k] = B[k] * conj(A[k]).
    specReal[0] = fftImag[0] * fftReal[0];
    specImag[0] = 0.0;

    const auto halfIdx = static_cast<size_t>(half);
    specReal[halfIdx] = fftImag[halfIdx] * fftReal[halfIdx];
    specImag[halfIdx] = 0.0;

    for (int k = 1; k < half; ++k)
    {
        const auto ku = static_cast<size_t>(k);
        const auto mk = static_cast<size_t>(size - k);

        const double zr = fftReal[ku];
        const double zi = fftImag[ku];
        const double zmr = fftReal[mk];
        const double zmi = fftImag[mk];

        const double ar = 0.5 * (zr + zmr);
        const double ai = 0.5 * (zi - zmi);
        const double br = 0.5 * (zi + zmi);
        const double bi = 0.5 * (zmr - zr);

        specReal[ku] = br * ar + bi * ai;
        specImag[ku] = bi * ar - br * ai;
    }

    // Half-size real inverse FFT (size 1024 complex) reusing fftReal/fftImag.
    // Packs the Hermitian spectrum C[0..half] so output is interleaved:
    //   R(2*m) = fftReal[m],  R(2*m + 1) = fftImag[m].
    for (int k = 0; k < half; ++k)
    {
        const auto ku = static_cast<size_t>(k);
        const auto mk = static_cast<size_t>(half - k);

        const double c1r = specReal[ku];
        const double c1i = specImag[ku];
        const double c2r = specReal[mk];
        const double c2i = -specImag[mk];

        const double sr = c1r + c2r;
        const double si = c1i + c2i;
        const double dr = c1r - c2r;
        const double di = c1i - c2i;

        // j * exp(+2 * pi * j * k / size) = (-sin) + j * (cos)
        const double twr = -twiddleSin[ku];
        const double twi = twiddleCos[ku];

        fftReal[ku] = 0.5 * (sr + dr * twr - di * twi);
        fftImag[ku] = 0.5 * (si + dr * twi + di * twr);
    }

    runComplexFft(fftReal.data(), fftImag.data(), half, bitRevHalf.data(), true);

    // Exact YIN difference function: d(tau) = E0 + E(tau) - 2 * R(tau),
    // followed by the identical CMND and first-dip selection from v1.3.
    const double e0 = energyPrefix[halfIdx];
    double runningSum = 0.0;
    float value = 0.0f;
    int selectedTau = 0;

    for (int tau = 1; tau <= maxTau; ++tau)
    {
        const double eTau = energyPrefix[static_cast<size_t>(tau + half)]
                          - energyPrefix[static_cast<size_t>(tau)];

        const auto idx = static_cast<size_t>(tau >> 1);
        const double corr = ((tau & 1) == 0) ? fftReal[idx] : fftImag[idx];

        double sum = e0 + eTau - 2.0 * corr;
        if (sum < 0.0)
            sum = 0.0;

        runningSum += sum;

        const float normalised = static_cast<float>(
            sum * static_cast<double>(tau) / juce::jmax(runningSum, 1.0e-12));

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

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "carrierBend", 1 },
        "Carrier Bend",
        juce::StringArray{ "Off", "Carrier Bend Up", "Carrier Bend Down" },
        0));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "carrierBendAmount", 1 },
        "Carrier Bend Amount",
        juce::NormalisableRange<float>(0.0f, 36.0f, 0.1f),
        12.0f,
        juce::AudioParameterFloatAttributes().withLabel("st")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "carrierBendThreshold", 1 },
        "Attack Threshold",
        juce::NormalisableRange<float>(-60.0f, 0.0f, 0.1f),
        -30.0f,
        juce::AudioParameterFloatAttributes().withLabel("dBFS")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "carrierBendTime", 1 },
        "Bend Time",
        juce::NormalisableRange<float>(0.0f, 2000.0f, 1.0f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "guitarFadeOut", 1 },
        "Guitar Fade Out",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "guitarFadeOutTime", 1 },
        "Fade Out Time",
        juce::NormalisableRange<float>(0.0f, 500.0f, 1.0f),
        100.0f,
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
        addFloat("Smooth", "Smooth", { 0.0f, 100.0f, 0.1f }, 0.0f, "%");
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
    initPitchFftTables();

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
        p.smooth = get(id + "Smooth");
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
    s.smooth = p.smooth->load() * 0.01f;
    return s;
}

float Ringmod2AudioProcessor::renderGenerator(
    int type, GeneratorState& state, float phaseIncrement)
{
    switch (type)
    {
    case triangle:
    {
        return smoothedTriangle(state.phase, state.smooth);
    }

    case square:
    {
        const float t = static_cast<float>(state.phase) / twoTo32;
        const float dt = juce::jlimit(0.000001f, 0.499f, phaseIncrement);
        const float w = (state.smooth <= 0.0f)
            ? dt
            : smoothedTransitionWidth(dt, state.smooth);

        float tShifted = t + 0.5f;
        if (tShifted >= 1.0f)
            tShifted -= 1.0f;

        float value = (t < 0.5f) ? 1.0f : -1.0f;
        value += polyBlep(t, w);
        value -= polyBlep(tShifted, w);
        return value;
    }

    case sawtooth:
    {
        const float t = static_cast<float>(state.phase) / twoTo32;
        const float dt = juce::jlimit(0.000001f, 0.499f, phaseIncrement);
        const float w = (state.smooth <= 0.0f)
            ? dt
            : smoothedTransitionWidth(dt, state.smooth);

        return 2.0f * t - 1.0f - polyBlep(t, w);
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
    {
        return smoothedTriangle(phase, s.smooth);
    }

    case square:
    {
        const float t = static_cast<float>(phase) / twoTo32;
        float value = (t < 0.5f) ? 1.0f : -1.0f;

        if (s.smooth > 0.0f)
        {
            const float clamped = juce::jlimit(0.0f, 1.0f, s.smooth);
            const float w = clamped * std::sqrt(clamped) * maxSmoothWidth;
            float tShifted = t + 0.5f;
            if (tShifted >= 1.0f)
                tShifted -= 1.0f;

            value += polyBlep(t, w);
            value -= polyBlep(tShifted, w);
        }

        return value;
    }

    case sawtooth:
    {
        const float t = static_cast<float>(phase) / twoTo32;
        float value = 2.0f * t - 1.0f;

        if (s.smooth > 0.0f)
        {
            const float clamped = juce::jlimit(0.0f, 1.0f, s.smooth);
            const float w = clamped * std::sqrt(clamped) * maxSmoothWidth;
            value -= polyBlep(t, w);
        }

        return value;
    }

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

    inputEnvelope = 0.0f;
    bendAttackArmed = true;
    bendPending = false;
    bendHasStarted = false;
    bendActive = false;
    bendStartHz = 440.0f;
    bendTargetHz = 440.0f;
    bendStepRatio = 1.0f;
    bendElapsedSamples = 0;
    bendDurationSamples = 0;
    guitarFadeElapsedSamples = 0;
    guitarFadeGain = 1.0f;
    guitarFadeHasStarted = false;
    inputLevelDb.store(-60.0f, std::memory_order_relaxed);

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

    if (numChannels <= 0 || numSamples <= 0)
        return;

    const float glideMs =
        parameters.getRawParameterValue("glide")->load();
    const float bendTimeMs =
        parameters.getRawParameterValue("carrierBendTime")->load();

    const bool pitchTracking =
        parameters.getRawParameterValue("pitchTracking")->load() > 0.5f;

    const int bendMode = juce::roundToInt(
        parameters.getRawParameterValue("carrierBend")->load());
    const float bendAmount =
        parameters.getRawParameterValue("carrierBendAmount")->load();
    const float attackThresholdDb =
        parameters.getRawParameterValue("carrierBendThreshold")->load();
    const float attackThresholdGain =
        juce::Decibels::decibelsToGain(attackThresholdDb);
    const float ratio =
        parameters.getRawParameterValue("ratio")->load();
    const float guitarFadeOut =
        parameters.getRawParameterValue("guitarFadeOut")->load();
    const float guitarFadeOutTimeMs =
        parameters.getRawParameterValue("guitarFadeOutTime")->load();
    const int64_t guitarFadeDurationSamples = static_cast<int64_t>(
        std::round(guitarFadeOutTimeMs * 0.001 * hostSampleRate));
    const float targetDryGain = 1.0f - guitarFadeOut * 0.01f;

    const float envelopeRelease = std::exp(
        -1.0f / (0.050f * static_cast<float>(hostSampleRate)));
    int bendStartOffset = -1;

    if (bendMode == 0 || !pitchTracking)
    {
        bendPending = false;
        bendHasStarted = false;
        bendActive = false;
        bendElapsedSamples = 0;
        bendAttackArmed = true;
        guitarFadeElapsedSamples = 0;
        guitarFadeGain = 1.0f;
        guitarFadeHasStarted = false;
    }

    const float* readCh0 = buffer.getReadPointer(0);
    const float* readCh1 = (numChannels == 2) ? buffer.getReadPointer(1) : nullptr;

    // Feed pitch tracker with mono input before ring modulation.
    for (int i = 0; i < numSamples; ++i)
    {
        const float monoInput = (readCh1 != nullptr)
            ? 0.5f * (readCh0[i] + readCh1[i])
            : readCh0[i];

        // Peak envelope avoids re-arming at every waveform zero crossing.
        inputEnvelope = juce::jmax(
            std::abs(monoInput), inputEnvelope * envelopeRelease);

        // Attack detection uses the dry input, before ring modulation.
        // A new attack cancels the previous bend and waits for a fresh YIN result.
        if (bendMode != 0 && pitchTracking)
        {
            if (inputEnvelope < attackThresholdGain)
            {
                bendAttackArmed = true;
            }
            else if (bendAttackArmed)
            {
                bendAttackArmed = false;
                bendPending = true;
                bendHasStarted = false;
                bendActive = false;
                bendElapsedSamples = 0;
            }
        }

        pitchBuffer[static_cast<size_t>(pitchWritePosition)] = monoInput;

        pitchWritePosition =
            (pitchWritePosition + 1) & (pitchBufferSize - 1);

        pitchSamplesCollected = juce::jmin(
            pitchSamplesCollected + 1,
            pitchBufferSize);

        ++pitchSamplesSinceAnalysis;

        if (pitchSamplesCollected == pitchBufferSize
            && pitchSamplesSinceAnalysis >= pitchHopSize)
        {
            pitchSamplesSinceAnalysis = 0;

            if (!pitchTracking)
                continue;

            // Contiguous copy without modulo arithmetic.
            const int firstLen = pitchBufferSize - pitchWritePosition;
            std::copy_n(
                pitchBuffer.data() + pitchWritePosition,
                firstLen,
                orderedPitchBuffer.data());

            if (pitchWritePosition > 0)
            {
                std::copy_n(
                    pitchBuffer.data(),
                    pitchWritePosition,
                    orderedPitchBuffer.data() + firstLen);
            }

            float confidence = 0.0f;

            detectedFrequency = detectPitchYIN(
                orderedPitchBuffer.data(),
                static_cast<float>(hostSampleRate),
                confidence);

            if (confidence < 0.80f)
                detectedFrequency = 0.0f;

            if (detectedFrequency > 0.0f)
            {
                if (smoothedFrequency <= 0.0f || glideMs <= 0.0f
                    || (bendMode != 0 && bendPending))
                {
                    // A pending bend starts from the fresh note immediately.
                    // Otherwise Glide keeps its normal pitch-smoothing role.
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

                if (bendPending && bendMode != 0)
                {
                    // Restart Guitar Fade Out only when YIN confirms the new bend.
                    guitarFadeElapsedSamples = 0;
                    guitarFadeGain = 1.0f;
                    guitarFadeHasStarted = false;

                    bendStartHz = juce::jlimit(
                        20.0f, 5000.0f, detectedFrequency * ratio);

                    const float bendRatio = std::pow(
                        2.0f, bendAmount / 12.0f);

                    bendTargetHz = juce::jlimit(
                        20.0f, 5000.0f,
                        bendMode == 1
                            ? bendStartHz * bendRatio
                            : bendStartHz / bendRatio);

                    bendDurationSamples = static_cast<int64_t>(
                        std::round(bendTimeMs * 0.001
                            * hostSampleRate));

                    bendElapsedSamples = 0;
                    bendStepRatio = bendDurationSamples > 0
                        ? std::pow(
                            bendTargetHz / bendStartHz,
                            1.0f / static_cast<float>(bendDurationSamples))
                        : 1.0f;

                    bendHasStarted = true;
                    bendActive = bendDurationSamples > 0;
                    bendPending = false;
                    bendStartOffset = i;
                }
            }
        }
    }

    const float inputLevel = juce::Decibels::gainToDecibels(
        inputEnvelope, -60.0f);
    inputLevelDb.store(
        juce::jlimit(-60.0f, 0.0f, inputLevel),
        std::memory_order_relaxed);

    const float manualFrequency =
        parameters.getRawParameterValue("frequency")->load();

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
        auto& state = channelState[static_cast<size_t>(channel)];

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
                gen.smooth = s.smooth;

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
        float dryGain = guitarFadeGain;

        float previousInput = state.previousInput;
        float previousOutput = state.previousOutput;

        // Both channels derive the same carrier trajectory from shared state.
        float bendFrequency = bendStartHz;
        int64_t localBendElapsed = bendElapsedSamples;

        if (bendActive && bendStartOffset < 0 && bendDurationSamples > 0)
        {
            bendFrequency = bendStartHz * std::pow(
                bendStepRatio, static_cast<float>(bendElapsedSamples));
        }
        else if (bendStartOffset >= 0)
        {
            localBendElapsed = 0;
        }

        for (int i = 0; i < numSamples; ++i)
        {
            if (bendMode != 0 && bendHasStarted)
            {
                const bool beforeNewBend = bendStartOffset >= 0
                    && i < bendStartOffset;

                if (beforeNewBend)
                {
                    increment += k * (targetIncrement - increment);
                }
                else if (!bendActive)
                {
                    increment = bendTargetHz
                        * twoTo32 / static_cast<float>(hostSampleRate);
                }
                else
                {
                    if (bendStartOffset >= 0 && i == bendStartOffset)
                    {
                        bendFrequency = bendStartHz;
                        localBendElapsed = 0;
                    }

                    if (localBendElapsed >= bendDurationSamples)
                        bendFrequency = bendTargetHz;

                    increment = bendFrequency
                        * twoTo32 / static_cast<float>(hostSampleRate);

                    if (localBendElapsed < bendDurationSamples)
                    {
                        bendFrequency *= bendStepRatio;
                        ++localBendElapsed;
                    }
                }
            }
            else
            {
                increment += k * (targetIncrement - increment);
            }

            mix += k * (targetMix - mix);
            gain += k * (targetGain - gain);

            if (bendStartOffset >= 0 && i >= bendStartOffset)
            {
                const int64_t fadeSamples =
                    static_cast<int64_t>(i - bendStartOffset + 1);
                const float progress = guitarFadeDurationSamples <= 0
                    ? 1.0f
                    : juce::jlimit(0.0f, 1.0f,
                        static_cast<float>(fadeSamples)
                            / static_cast<float>(guitarFadeDurationSamples));
                dryGain = 1.0f + (targetDryGain - 1.0f) * progress;
            }
            else if (bendStartOffset < 0 && guitarFadeHasStarted
                && bendHasStarted)
            {
                const int64_t fadeSamples = guitarFadeElapsedSamples + i + 1;
                const float progress = guitarFadeDurationSamples <= 0
                    ? 1.0f
                    : juce::jlimit(0.0f, 1.0f,
                        static_cast<float>(fadeSamples)
                            / static_cast<float>(guitarFadeDurationSamples));
                dryGain = 1.0f + (targetDryGain - 1.0f) * progress;
            }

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
                gen.smooth += k * (s.smooth - gen.smooth);

                // Snap exactly to 0 so SMOOTH = 0 incurs no extra processing.
                if (s.smooth <= 0.0f && gen.smooth < 1.0e-5f)
                    gen.smooth = 0.0f;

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

            const float dry = input * dryGain;
            const float wet = filtered * carrier;
            data[i] = (dry * (1.0f - mix) + wet * mix) * gain;
        }

        state.shape = shape;
        state.increment = increment;
        state.mix = mix;
        state.gain = gain;
        state.previousInput = previousInput;
        state.previousOutput = flushState(previousOutput);
    }

    if (bendActive)
    {
        const int64_t samplesElapsedThisBlock = bendStartOffset >= 0
            ? static_cast<int64_t>(juce::jmax(0, numSamples - bendStartOffset))
            : static_cast<int64_t>(numSamples);

        bendElapsedSamples += samplesElapsedThisBlock;

        if (bendElapsedSamples >= bendDurationSamples)
        {
            bendElapsedSamples = bendDurationSamples;
            bendActive = false;
        }
    }

    if (bendStartOffset >= 0)
        guitarFadeHasStarted = true;

    if (bendMode != 0 && pitchTracking
        && guitarFadeHasStarted && bendHasStarted)
    {
        const int64_t fadeSamplesThisBlock = bendStartOffset >= 0
            ? static_cast<int64_t>(juce::jmax(0, numSamples - bendStartOffset))
            : static_cast<int64_t>(numSamples);

        guitarFadeElapsedSamples += fadeSamplesThisBlock;

        const float progress = guitarFadeDurationSamples <= 0
            ? 1.0f
            : juce::jlimit(0.0f, 1.0f,
                static_cast<float>(guitarFadeElapsedSamples)
                    / static_cast<float>(guitarFadeDurationSamples));
        guitarFadeGain = 1.0f + (targetDryGain - 1.0f) * progress;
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
