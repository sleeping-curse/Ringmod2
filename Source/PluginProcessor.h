#pragma once

#include <JuceHeader.h>
#include <array>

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
    };

    static juce::StringArray getGeneratorNames();

    // slot: 0 = A, 1 = B. Lock-free and allocation-free.
    GeneratorSettings getGeneratorSettings(int slot) const;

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

    // Pitch tracker (YIN)
    static constexpr int pitchBufferSize = 2048;
    static constexpr int pitchHopSize = 512;

    std::array<float, pitchBufferSize> pitchBuffer{};
    std::array<float, pitchBufferSize / 2> yinDifference{};

    int pitchWritePosition = 0;
    int pitchSamplesCollected = 0;
    int pitchSamplesSinceAnalysis = 0;

    float detectedFrequency = 0.0f;
    float smoothedFrequency = 0.0f;

    // Input signal detection
    float inputEnvelope = 0.0f;
    bool inputIsActive = false;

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