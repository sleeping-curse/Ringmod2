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

private:
    struct ChannelState
    {
        uint32_t phase = 0;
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

    double hostSampleRate = 48000.0;
    float smoothingCoefficient = 0.0f;
    float dcCoefficient = 0.0f;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Ringmod2AudioProcessor)
};