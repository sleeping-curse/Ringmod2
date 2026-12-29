#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <cstdint>

class Ringmod2AudioProcessor : public juce::AudioProcessor
{
public:
    Ringmod2AudioProcessor();
    ~Ringmod2AudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

#ifndef JucePlugin_PreferredChannelConfigurations
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
#endif

    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    const juce::String getName() const override;
    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int index, const juce::String& newName) override;

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState parameters;

    enum Generator
    {
        sine = 0, triangle, cluster, fm, phaseDistortion,
        dualCarrier, square, sawtooth
    };

    static constexpr int maxPartials = 12;

    struct GeneratorSettings
    {
        int type = sine;
        int partials = 6;
        float spread = 0.35f;       // 0..1
        float fmHz = 170.0f;
        float fmDepth = 0.35f;      // 0..1
        float pdAmount = 0.5f;      // 0..1
        float detuneCents = 25.0f;
        float smooth = 0.0f;        // 0..1 (Triangle / Square / Sawtooth)
    };

    static juce::StringArray getGeneratorNames();

    // slot: 0 = A, 1 = B. Lock-free and allocation-free.
    GeneratorSettings getGeneratorSettings(int slot) const;

    float getInputLevelDb() const noexcept
    {
        return inputLevelDb.load(std::memory_order_relaxed);
    }

    // Deterministic waveform for the editor preview (not used by the audio path).
    static float previewSample(const GeneratorSettings& settings,
        double cycles, double carrierHz);

private:
    struct GeneratorState
    {
        uint32_t phase = 0;
        uint32_t secondPhase = 0;
        uint32_t modulatorPhase = 0;
        std::array<uint32_t, maxPartials> partialPhase{};
        std::array<float, maxPartials> partialGain{};

        // Smoothed settings
        float spread = 0.0f;
        float fmHz = 0.0f;
        float fmDepth = 0.0f;
        float pdAmount = 0.0f;
        float detuneRatio = 1.0f;
        float smooth = 0.0f;

        // Click-free generator switching
        int type = sine;
        int previousType = sine;
        float fade = 1.0f;
    };

    struct ChannelState
    {
        std::array<GeneratorState, 2> generators{};
        float shape = 0.0f;
        float increment = 0.0f;
        float mix = 0.0f;
        float gain = 1.0f;
        float previousInput = 0.0f;
        float previousOutput = 0.0f;
        bool primed = false;
    };

    // Pitch tracker (FFT-accelerated YIN, self-contained, zero allocations)
    static constexpr int pitchBufferSize = 2048;
    static constexpr int pitchHalfSize = pitchBufferSize / 2;
    static constexpr int pitchHopSize = 512;

    std::array<float, pitchBufferSize> pitchBuffer{};
    std::array<float, pitchBufferSize> orderedPitchBuffer{};

    // Pre-allocated FFT / energy workspace (per-instance, thread-safe)
    std::array<double, pitchBufferSize + 1> energyPrefix{};
    std::array<double, pitchBufferSize> fftReal{};
    std::array<double, pitchBufferSize> fftImag{};
    std::array<double, pitchHalfSize + 1> specReal{};
    std::array<double, pitchHalfSize + 1> specImag{};

    // Precomputed FFT lookup tables (constant after construction)
    std::array<double, pitchHalfSize> twiddleCos{};
    std::array<double, pitchHalfSize> twiddleSin{};
    std::array<uint16_t, pitchBufferSize> bitRevFull{};
    std::array<uint16_t, pitchHalfSize> bitRevHalf{};

    void initPitchFftTables();
    void runComplexFft(double* real, double* imag, int size,
        const uint16_t* bitRev, bool inverse) const;
    float detectPitchYIN(const float* samples, float sampleRate,
        float& confidence);

    int pitchWritePosition = 0;
    int pitchSamplesCollected = 0;
    int pitchSamplesSinceAnalysis = 0;

    float detectedFrequency = 0.0f;
    float smoothedFrequency = 0.0f;

    // Input signal detection and lock-free level meter.
    float inputEnvelope = 0.0f;
    std::atomic<float> inputLevelDb{ -60.0f };
    bool inputIsActive = false;

    // Carrier Bend state (shared by both stereo channels).
    bool bendAttackArmed = true;
    bool bendPending = false;
    bool bendHasStarted = false;
    bool bendActive = false;
    float bendStartHz = 440.0f;
    float bendTargetHz = 440.0f;
    float bendStepRatio = 1.0f;
    int64_t bendElapsedSamples = 0;
    int64_t bendDurationSamples = 0;
    int64_t guitarFadeElapsedSamples = 0;
    float guitarFadeGain = 1.0f;
    bool guitarFadeHasStarted = false;

    std::array<ChannelState, 2> channelState{};

    struct GeneratorPointers
    {
        std::atomic<float>* type = nullptr;
        std::atomic<float>* partials = nullptr;
        std::atomic<float>* spread = nullptr;
        std::atomic<float>* fmHz = nullptr;
        std::atomic<float>* fmDepth = nullptr;
        std::atomic<float>* pdAmount = nullptr;
        std::atomic<float>* detune = nullptr;
        std::atomic<float>* smooth = nullptr;
    };

    std::array<GeneratorPointers, 2> generatorParameters{};
    float fadeStep = 0.0f;

    static float renderGenerator(int type, GeneratorState& state,
        float phaseIncrement);

    double hostSampleRate = 48000.0;
    float smoothingCoefficient = 0.0f;
    float dcCoefficient = 0.0f;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Ringmod2AudioProcessor)
};
