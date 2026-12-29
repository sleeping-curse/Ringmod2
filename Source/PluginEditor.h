#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"

class PitchTrackingToggleButton : public juce::ToggleButton
{
public:
    void paintButton(juce::Graphics& g,
        bool highlighted, bool down) override;
};

class CarrierBendSwitch : public juce::Slider
{
public:
    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& event) override;
    void mouseDrag(const juce::MouseEvent& event) override;

private:
    void selectPositionFromX(int x);
};

class InputLevelMeter : public juce::Component
{
public:
    void setLevels(float inputDb, float thresholdDb);
    void paint(juce::Graphics& g) override;

private:
    float inputDb = -60.0f;
    float thresholdDb = -30.0f;
};

class Ringmod2AudioProcessorEditor : public juce::AudioProcessorEditor,
    private juce::Timer
{
public:
    explicit Ringmod2AudioProcessorEditor(Ringmod2AudioProcessor&);

    ~Ringmod2AudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    Ringmod2AudioProcessor& audioProcessor;

    // Main controls
    juce::Slider frequencySlider;
    juce::ComboBox frequencyNoteSelector;
    bool selectingFrequencyNote = false;
    juce::Slider mixSlider;
    juce::Slider levelSlider;
    juce::Slider ratioSlider;
    juce::Slider glideSlider;
    juce::Slider bendTimeSlider;
    juce::Slider guitarFadeOutSlider;
    juce::Slider guitarFadeOutTimeSlider;
    juce::Slider shapeSlider;
    CarrierBendSwitch carrierBendModeSelector;
    juce::Slider carrierBendAmountSlider;
    juce::Slider carrierBendThresholdSlider;
    InputLevelMeter inputLevelMeter;

    juce::ComboBox ratioPresets;
    juce::Label ratioIntervalLabel;
    juce::Label ratioWarningLabel;

    // Pitch tracking
    PitchTrackingToggleButton pitchTrackingButton;

    // Labels
    juce::Label frequencyLabel;
    juce::Label frequencyNoteLabel;
    juce::Label mixLabel;
    juce::Label levelLabel;
    juce::Label ratioLabel;
    juce::Label glideLabel;
    juce::Label bendTimeLabel;
    juce::Label guitarFadeOutLabel;
    juce::Label guitarFadeOutTimeLabel;
    juce::Label carrierBendSectionTitle;
    juce::Label shapeLabel;
    juce::Label carrierBendModeLabel;
    juce::Label carrierBendAmountLabel;
    juce::Label carrierBendThresholdLabel;

    // Generators A and B (Partials, Spread, FM Freq, FM Depth, PD Amount, Detune, Smooth)
    static constexpr int knobCount = 7;

    struct GeneratorControls
    {
        juce::Label title;
        juce::ComboBox selector;
        std::array<juce::Slider, knobCount> knobs;
        std::array<juce::Label, knobCount> knobLabels;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>
            selectorAttachment;
        std::array<std::unique_ptr<
            juce::AudioProcessorValueTreeState::SliderAttachment>, knobCount>
            knobAttachments;
        juce::Rectangle<int> area;
    };

    std::array<GeneratorControls, 2> generators;

    void setupGenerator(int slot);
    void updateGeneratorVisibility(int slot);
    void layoutGenerator(int slot);
    void updateWaveform();

    // Carrier waveform display
    class WaveformDisplay : public juce::Component
    {
    public:
        void setState(
            const Ringmod2AudioProcessor::GeneratorSettings& newA,
            const Ringmod2AudioProcessor::GeneratorSettings& newB,
            float newShape, double newCarrierHz);

        void paint(juce::Graphics& g) override;

    private:
        Ringmod2AudioProcessor::GeneratorSettings a, b;
        float shape = 0.0f;
        double carrierHz = 440.0;
    };

    WaveformDisplay waveformDisplay;

    // Parameter attachments
    using SliderAttachment =
        juce::AudioProcessorValueTreeState::SliderAttachment;

    using ButtonAttachment =
        juce::AudioProcessorValueTreeState::ButtonAttachment;

    std::unique_ptr<SliderAttachment> frequencyAttachment;
    std::unique_ptr<SliderAttachment> mixAttachment;
    std::unique_ptr<SliderAttachment> levelAttachment;
    std::unique_ptr<SliderAttachment> ratioAttachment;
    std::unique_ptr<SliderAttachment> glideAttachment;
    std::unique_ptr<SliderAttachment> bendTimeAttachment;
    std::unique_ptr<SliderAttachment> guitarFadeOutAttachment;
    std::unique_ptr<SliderAttachment> guitarFadeOutTimeAttachment;
    std::unique_ptr<SliderAttachment> shapeAttachment;
    std::unique_ptr<SliderAttachment> carrierBendAmountAttachment;
    std::unique_ptr<SliderAttachment> carrierBendThresholdAttachment;
    std::unique_ptr<SliderAttachment> carrierBendModeAttachment;

    std::unique_ptr<ButtonAttachment> pitchTrackingAttachment;

    // UI update
    void populateFrequencyNoteSelector();
    void onFrequencyNoteSelected();
    void updateFrequencyNoteLabel();
    void timerCallback() override;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(
        Ringmod2AudioProcessorEditor)
};
