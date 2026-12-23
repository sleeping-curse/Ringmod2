#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"

class Ringmod2AudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    Ringmod2AudioProcessorEditor(Ringmod2AudioProcessor&);
    ~Ringmod2AudioProcessorEditor() override = default;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    Ringmod2AudioProcessor& audioProcessor;

    juce::Slider frequencySlider;
    juce::Slider mixSlider;
    juce::Slider levelSlider;
    juce::Slider ratioSlider;
    juce::Slider glideSlider;

    juce::ToggleButton pitchTrackingButton;

    juce::Label frequencyLabel;
    juce::Label mixLabel;
    juce::Label levelLabel;
    juce::Label ratioLabel;
    juce::Label glideLabel;

    using SliderAttachment =
        juce::AudioProcessorValueTreeState::SliderAttachment;

    std::unique_ptr<SliderAttachment> frequencyAttachment;
    std::unique_ptr<SliderAttachment> mixAttachment;
    std::unique_ptr<SliderAttachment> levelAttachment;
    std::unique_ptr<SliderAttachment> ratioAttachment;
    std::unique_ptr<SliderAttachment> glideAttachment;

    using ButtonAttachment =
        juce::AudioProcessorValueTreeState::ButtonAttachment;

    std::unique_ptr<ButtonAttachment> pitchTrackingAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Ringmod2AudioProcessorEditor)
};