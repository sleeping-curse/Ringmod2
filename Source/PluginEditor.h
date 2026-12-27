
#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"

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
    juce::Slider shapeSlider;

    juce::ComboBox ratioPresets;
    juce::Label ratioIntervalLabel;
    juce::Label ratioWarningLabel;

    // Pitch tracking
    juce::ToggleButton pitchTrackingButton;

    // Labels
    juce::Label frequencyLabel;
    juce::Label frequencyNoteLabel;
    juce::Label mixLabel;
    juce::Label levelLabel;
    juce::Label ratioLabel;
    juce::Label glideLabel;
    juce::Label shapeLabel;

    // Carrier waveform display
    class WaveformDisplay : public juce::Component
    {
    public:
        void setShape(float newShape);

        void paint(juce::Graphics& g) override;

    private:
        float shape = 0.0f;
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
    std::unique_ptr<SliderAttachment> shapeAttachment;

    std::unique_ptr<ButtonAttachment> pitchTrackingAttachment;

    // UI update
    void populateFrequencyNoteSelector();
    void onFrequencyNoteSelected();
    void updateFrequencyNoteLabel();
    void timerCallback() override;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(
        Ringmod2AudioProcessorEditor)
};
