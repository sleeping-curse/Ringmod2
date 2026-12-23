
#include "PluginProcessor.h"
#include "PluginEditor.h"

Ringmod2AudioProcessorEditor::Ringmod2AudioProcessorEditor(
    Ringmod2AudioProcessor& p)
    : AudioProcessorEditor(&p),
    audioProcessor(p)
{
    auto setupSlider = [](juce::Slider& slider)
        {
            slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 90, 24);
            slider.setColour(juce::Slider::rotarySliderFillColourId,
                juce::Colour(0xff65d6a5));
            slider.setColour(juce::Slider::rotarySliderOutlineColourId,
                juce::Colour(0xff343b40));
            slider.setColour(juce::Slider::thumbColourId,
                juce::Colour(0xffeeeeee));
        };

    setupSlider(frequencySlider);
    setupSlider(mixSlider);
    setupSlider(levelSlider);
    setupSlider(ratioSlider);
    setupSlider(glideSlider);
    glideSlider.setTextValueSuffix(" ms");

    auto setupLabel = [](juce::Label& label, const juce::String& text)
        {
            label.setText(text, juce::dontSendNotification);
            label.setJustificationType(juce::Justification::centred);
            label.setColour(juce::Label::textColourId,
                juce::Colour(0xffeeeeee));
            label.setFont(juce::Font(juce::FontOptions(15.0f, juce::Font::bold)));
        };

    setupLabel(frequencyLabel, "FREQUENCY");
    setupLabel(mixLabel, "MIX");
    setupLabel(levelLabel, "LEVEL");
    setupLabel(ratioLabel, "RATIO");
    setupLabel(glideLabel, "GLIDE");

    pitchTrackingButton.setButtonText("PITCH TRACKING");
    pitchTrackingButton.setColour(
        juce::ToggleButton::textColourId,
        juce::Colour(0xffeeeeee));
    pitchTrackingButton.setColour(
        juce::ToggleButton::tickColourId,
        juce::Colour(0xff65d6a5));

    addAndMakeVisible(frequencySlider);
    addAndMakeVisible(mixSlider);
    addAndMakeVisible(levelSlider);
    addAndMakeVisible(ratioSlider);
    addAndMakeVisible(glideSlider);

    addAndMakeVisible(frequencyLabel);
    addAndMakeVisible(mixLabel);
    addAndMakeVisible(levelLabel);
    addAndMakeVisible(ratioLabel);
    addAndMakeVisible(glideLabel);

    addAndMakeVisible(pitchTrackingButton);

    frequencyAttachment = std::make_unique<SliderAttachment>(
        audioProcessor.parameters, "frequency", frequencySlider);

    mixAttachment = std::make_unique<SliderAttachment>(
        audioProcessor.parameters, "mix", mixSlider);

    levelAttachment = std::make_unique<SliderAttachment>(
        audioProcessor.parameters, "level", levelSlider);

    ratioAttachment = std::make_unique<SliderAttachment>(
        audioProcessor.parameters, "ratio", ratioSlider);

    glideAttachment = std::make_unique<SliderAttachment>(
        audioProcessor.parameters, "glide", glideSlider);

    pitchTrackingAttachment = std::make_unique<ButtonAttachment>(
        audioProcessor.parameters, "pitchTracking", pitchTrackingButton);

    setSize(720, 300);
}

void Ringmod2AudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff171b1e));

    g.setColour(juce::Colour(0xff65d6a5));
    g.setFont(juce::Font(juce::FontOptions(25.0f, juce::Font::bold)));
    g.drawText("RING MODULATOR",
        0, 15, getWidth(), 35,
        juce::Justification::centred);

    g.setColour(juce::Colour(0xff69747b));
    g.setFont(juce::Font(juce::FontOptions(11.0f)));
    g.drawText("SLEEPING CURSE FX",
        0, 48, getWidth(), 20,
        juce::Justification::centred);
}

void Ringmod2AudioProcessorEditor::resized()
{
    const int width = getWidth() / 5;
    const int top = 105;

    pitchTrackingButton.setBounds(
        (getWidth() - 180) / 2, 72, 180, 25);

    frequencyLabel.setBounds(0, top, width, 25);
    mixLabel.setBounds(width, top, width, 25);
    levelLabel.setBounds(width * 2, top, width, 25);
    ratioLabel.setBounds(width * 3, top, width, 25);
    glideLabel.setBounds(width * 4, top, width, 25);

    frequencySlider.setBounds(10, top + 25, width - 20, 140);
    mixSlider.setBounds(width + 10, top + 25, width - 20, 140);
    levelSlider.setBounds(width * 2 + 10, top + 25, width - 20, 140);
    ratioSlider.setBounds(width * 3 + 10, top + 25, width - 20, 140);
    glideSlider.setBounds(width * 4 + 10, top + 25, width - 20, 140);
}
