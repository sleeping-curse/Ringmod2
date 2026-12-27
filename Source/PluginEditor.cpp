
#include "PluginEditor.h"
#include <cmath>

namespace
{
    constexpr auto backgroundColour = 0xff202629;
    constexpr auto accentColour = 0xff65d6a5;
    constexpr auto textColour = 0xffeeeeee;
    constexpr auto inactiveColour = 0xff626b70;

    float sineApproximation(uint32_t phase)
    {
        constexpr float inverseTwo31 = 1.0f / 2147483648.0f;

        const float x =
            static_cast<float>(static_cast<int32_t>(phase)) * inverseTwo31;

        const float ax = std::abs(x);
        const float y = 4.0f * x * (1.0f - ax);

        return y + 0.225f * (y * std::abs(y) - y);
    }

    float triangleApproximation(float phase)
    {
        if (phase < 0.25f)
            return 4.0f * phase;

        if (phase < 0.75f)
            return 2.0f - 4.0f * phase;

        return 4.0f * phase - 4.0f;
    }

    float carrierAt(float phase, float shape)
    {
        const float sine = sineApproximation(
            static_cast<uint32_t>(phase * 4294967296.0));

        const float triangle = triangleApproximation(phase);

        return sine + shape * (triangle - sine);
    }
}

//==============================================================================
Ringmod2AudioProcessorEditor::Ringmod2AudioProcessorEditor(
    Ringmod2AudioProcessor& p)
    : AudioProcessorEditor(&p),
    audioProcessor(p)
{
    auto setupSlider = [](juce::Slider& slider)
        {
            slider.setSliderStyle(
                juce::Slider::RotaryHorizontalVerticalDrag);

            slider.setTextBoxStyle(
                juce::Slider::TextBoxBelow, false, 90, 24);

            slider.setColour(
                juce::Slider::rotarySliderFillColourId,
                juce::Colour(accentColour));

            slider.setColour(
                juce::Slider::rotarySliderOutlineColourId,
                juce::Colour(0xff343b40));

            slider.setColour(
                juce::Slider::thumbColourId,
                juce::Colour(textColour));
        };

    setupSlider(frequencySlider);
    setupSlider(mixSlider);
    setupSlider(levelSlider);
    setupSlider(ratioSlider);
    setupSlider(glideSlider);
    setupSlider(shapeSlider);

    
    frequencySlider.setTextBoxStyle(
        juce::Slider::NoTextBox, false, 0, 0);

    frequencyNoteLabel.setJustificationType(
        juce::Justification::centred);

    frequencyNoteLabel.setColour(
        juce::Label::textColourId,
        juce::Colour(textColour));
    mixSlider.setTextValueSuffix(" %");
    levelSlider.setTextValueSuffix(" dB");
    shapeSlider.setTextValueSuffix(" %");
    glideSlider.setTextValueSuffix(" ms");

    shapeSlider.setRange(0.0, 100.0, 0.1);

    auto setupLabel = [](juce::Label& label, const juce::String& text)
        {
            label.setText(text, juce::dontSendNotification);
            label.setJustificationType(juce::Justification::centred);
            label.setColour(
                juce::Label::textColourId,
                juce::Colour(textColour));

            label.setFont(
                juce::Font(juce::FontOptions(15.0f, juce::Font::bold)));
        };

    setupLabel(frequencyLabel, "FREQUENCY");
    setupLabel(mixLabel, "MIX");
    setupLabel(levelLabel, "LEVEL");
    setupLabel(ratioLabel, "RATIO");
    setupLabel(glideLabel, "GLIDE");
    setupLabel(shapeLabel, "SHAPE");

    // Musical ratio presets
    static const char* presetNames[] =
    {
        "Octave Below",
        "Major Third Below",
        "Perfect Fifth Below",
        "Perfect Fourth Below",
        "Minor Third Below",
        "Unison",
        "Minor Third",
        "Major Third",
        "Perfect Fourth",
        "Perfect Fifth",
        "Minor Sixth",
        "Major Sixth",
        "Harmonic Seventh",
        "Octave Above"
    };

    for (int i = 0; i < 14; ++i)
        ratioPresets.addItem(presetNames[i], i + 1);

    ratioPresets.setTextWhenNothingSelected("Custom");
    ratioPresets.setJustificationType(juce::Justification::centred);

    setupLabel(ratioIntervalLabel, "INTERVAL");
    setupLabel(ratioWarningLabel, "");

    ratioWarningLabel.setJustificationType(
        juce::Justification::centred);

    ratioWarningLabel.setColour(
        juce::Label::textColourId,
        juce::Colour(0xffffb347));

    pitchTrackingButton.setButtonText("PITCH TRACKING");

    pitchTrackingButton.setColour(
        juce::ToggleButton::textColourId,
        juce::Colour(textColour));

    pitchTrackingButton.setColour(
        juce::ToggleButton::tickColourId,
        juce::Colour(accentColour));

    addAndMakeVisible(frequencySlider);
    addAndMakeVisible(frequencyNoteSelector);
    populateFrequencyNoteSelector();
    frequencyNoteSelector.onChange = [this]
        {
            onFrequencyNoteSelected();
        };
    frequencyNoteSelector.setSelectedId(
        97, juce::dontSendNotification);
    addAndMakeVisible(frequencyNoteLabel);
    addAndMakeVisible(mixSlider);
    addAndMakeVisible(levelSlider);
    addAndMakeVisible(ratioSlider);
    addAndMakeVisible(ratioPresets);
    addAndMakeVisible(ratioIntervalLabel);
    addAndMakeVisible(ratioWarningLabel);
    addAndMakeVisible(glideSlider);
    addAndMakeVisible(shapeSlider);

    addAndMakeVisible(frequencyLabel);
    addAndMakeVisible(mixLabel);
    addAndMakeVisible(levelLabel);
    addAndMakeVisible(ratioLabel);
    addAndMakeVisible(glideLabel);
    addAndMakeVisible(shapeLabel);

    addAndMakeVisible(pitchTrackingButton);
    addAndMakeVisible(waveformDisplay);

    frequencyAttachment =
        std::make_unique<SliderAttachment>(
            audioProcessor.parameters, "frequency", frequencySlider);

    frequencySlider.onValueChange = [this]
        {
            updateFrequencyNoteLabel();

            if (!selectingFrequencyNote &&
                frequencyNoteSelector.getSelectedId() != 97)
            {
                frequencyNoteSelector.setSelectedId(
                    97, juce::dontSendNotification);
            }
        };

    updateFrequencyNoteLabel();

    mixAttachment =
        std::make_unique<SliderAttachment>(
            audioProcessor.parameters, "mix", mixSlider);

    levelAttachment =
        std::make_unique<SliderAttachment>(
            audioProcessor.parameters, "level", levelSlider);

    ratioAttachment =
        std::make_unique<SliderAttachment>(
            audioProcessor.parameters, "ratio", ratioSlider);

    glideAttachment =
        std::make_unique<SliderAttachment>(
            audioProcessor.parameters, "glide", glideSlider);

    shapeAttachment =
        std::make_unique<SliderAttachment>(
            audioProcessor.parameters, "shape", shapeSlider);

    pitchTrackingAttachment =
        std::make_unique<ButtonAttachment>(
            audioProcessor.parameters, "pitchTracking",
            pitchTrackingButton);

    ratioPresets.onChange = [this]
        {
            const int id = ratioPresets.getSelectedId();

            static const float ratios[] =
            {
                0.5f, 0.625f, 2.0f / 3.0f, 0.75f, 0.8f,
                1.0f, 1.2f, 1.25f, 4.0f / 3.0f,
                1.5f, 1.6f, 5.0f / 3.0f, 1.75f, 2.0f
            };

            if (id >= 1 && id <= 14)
                ratioSlider.setValue(ratios[id - 1]);
        };

    shapeSlider.onValueChange = [this]
        {
            waveformDisplay.setShape(
                static_cast<float>(shapeSlider.getValue() * 0.01));
        };

    ratioSlider.onValueChange = [this]
        {
            const float ratio = static_cast<float>(ratioSlider.getValue());

            static constexpr float musicalRatios[] =
            {
                0.5f, 0.625f, 2.0f / 3.0f, 0.75f, 0.8f,
                1.0f, 1.2f, 1.25f, 4.0f / 3.0f,
                1.5f, 1.6f, 5.0f / 3.0f, 1.75f, 2.0f
            };

            static const char* musicalNames[] =
            {
                "Octave Below",
                "Major Third Below",
                "Perfect Fifth Below",
                "Perfect Fourth Below",
                "Minor Third Below",
                "Unison",
                "Minor Third",
                "Major Third",
                "Perfect Fourth",
                "Perfect Fifth",
                "Minor Sixth",
                "Major Sixth",
                "Harmonic Seventh",
                "Octave Above"
            };

            int closestIndex = -1;
            float smallestDistance = 100000.0f;

            for (int i = 0; i < 14; ++i)
            {
                const float distance =
                    std::abs(1200.0f * std::log2(ratio / musicalRatios[i]));

                if (distance < smallestDistance)
                {
                    smallestDistance = distance;
                    closestIndex = i;
                }
            }

            const bool consonant = smallestDistance <= 20.0f;

            ratioSlider.setColour(
                juce::Slider::textBoxTextColourId,
                consonant
                ? juce::Colour(0xff00ff00)
                : juce::Colour(0xffff3030));

            if (consonant)
            {
                ratioIntervalLabel.setText(
                    musicalNames[closestIndex],
                    juce::dontSendNotification);

                ratioPresets.setSelectedId(
                    closestIndex + 1,
                    juce::dontSendNotification);
            }
            else
            {
                ratioIntervalLabel.setText(
                    "Custom",
                    juce::dontSendNotification);

                ratioPresets.setSelectedId(
                    0,
                    juce::dontSendNotification);
            }

            const bool extreme = ratio > 2.0f;

            ratioWarningLabel.setText(
                extreme ? "USE AT YOUR OWN\nRISK!" : "",
                juce::dontSendNotification);

            ratioWarningLabel.setVisible(extreme);
        };

    waveformDisplay.setShape(
        static_cast<float>(shapeSlider.getValue() * 0.01));

    startTimerHz(10);

    setSize(760, 390);
}

//==============================================================================
Ringmod2AudioProcessorEditor::~Ringmod2AudioProcessorEditor()
{
    stopTimer();
}
void Ringmod2AudioProcessorEditor::updateFrequencyNoteLabel()
{
    const double hz = frequencySlider.getValue();

    if (hz <= 0.0)
        return;

    const double midi = 69.0 + 12.0 * std::log2(hz / 440.0);
    const int nearest = juce::roundToInt(midi);
    const int cents = juce::roundToInt((midi - nearest) * 100.0);

    static const char* names[] = {
        "C", "C#", "D", "D#", "E", "F",
        "F#", "G", "G#", "A", "A#", "B"
    };

    juce::String text =
        juce::String(names[nearest % 12])
        + juce::String(nearest / 12 - 1);

    if (cents != 0)
        text << (cents > 0 ? " +" : " ") << cents << " cents";

    frequencyNoteLabel.setText(
        text, juce::dontSendNotification);
}
void Ringmod2AudioProcessorEditor::populateFrequencyNoteSelector()
{
    static const char* names[] = {
        "C", "C#", "D", "D#", "E", "F",
        "F#", "G", "G#", "A", "A#", "B"
    };

    frequencyNoteSelector.clear();

    // E0 (MIDI 16) to D#8 (MIDI 111)
    for (int midi = 16; midi <= 111; ++midi)
    {
        const int note = midi % 12;
        const int octave = midi / 12 - 1;
        const juce::String label =
            juce::String(names[note]) + juce::String(octave);

        frequencyNoteSelector.addItem(label, midi - 15);
    }
    frequencyNoteSelector.addItem("Custom", 97);
}
void Ringmod2AudioProcessorEditor::onFrequencyNoteSelected()
{
    const int selectedId = frequencyNoteSelector.getSelectedId();

    if (selectedId <= 0 || selectedId == 97)
        return;

    const int midi = selectedId + 15;
    const double hz = 440.0 * std::pow(2.0, (midi - 69) / 12.0);

    selectingFrequencyNote = true;
    frequencySlider.setValue(hz, juce::sendNotificationSync);
    selectingFrequencyNote = false;
}
//==============================================================================
void Ringmod2AudioProcessorEditor::timerCallback()
{
    const bool trackingEnabled =
        audioProcessor.parameters
        .getRawParameterValue("pitchTracking")->load() > 0.5f;

    // Manual frequency: disabled while pitch tracking is active
    frequencySlider.setEnabled(!trackingEnabled);
    frequencyLabel.setColour(
        juce::Label::textColourId,
        trackingEnabled
        ? juce::Colour(inactiveColour)
        : juce::Colour(textColour));

    frequencySlider.setAlpha(trackingEnabled ? 0.4f : 1.0f);

    // Tracking controls: disabled when pitch tracking is inactive
    ratioSlider.setEnabled(trackingEnabled);
    ratioPresets.setEnabled(trackingEnabled);

    const auto trackingColour = trackingEnabled
        ? juce::Colour(textColour)
        : juce::Colour(inactiveColour);

    const auto manualColour = trackingEnabled
        ? juce::Colour(inactiveColour)
        : juce::Colour(textColour);

    ratioLabel.setColour(
        juce::Label::textColourId, trackingColour);

    ratioIntervalLabel.setColour(
        juce::Label::textColourId, trackingColour);

    ratioWarningLabel.setColour(
        juce::Label::textColourId,
        trackingEnabled
        ? juce::Colour(0xffffb347)
        : juce::Colour(inactiveColour));

    ratioSlider.setAlpha(trackingEnabled ? 1.0f : 0.4f);
    ratioPresets.setAlpha(trackingEnabled ? 1.0f : 0.4f);

    // Glide follows the same tracking dependency
    glideSlider.setEnabled(trackingEnabled);
    glideLabel.setColour(
        juce::Label::textColourId, trackingColour);
    glideSlider.setAlpha(trackingEnabled ? 1.0f : 0.4f);
}

//==============================================================================
void Ringmod2AudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(backgroundColour));

    g.setColour(juce::Colour(accentColour));
    g.setFont(juce::Font(juce::FontOptions(25.0f, juce::Font::bold)));

    g.drawFittedText(
        "RINGMOD2",
        getLocalBounds().removeFromTop(45),
        juce::Justification::centred,
        1);

    g.setColour(juce::Colour(0xff8c999e));
    g.setFont(juce::Font(juce::FontOptions(11.0f)));

    g.drawFittedText(
        "SLEEPING CURSE FX",
        getLocalBounds().removeFromTop(65).removeFromBottom(20),
        juce::Justification::centred,
        1);
}

//==============================================================================
void Ringmod2AudioProcessorEditor::resized()
{
    const int width = getWidth() / 6;
    const int top = 105;

    pitchTrackingButton.setBounds(
        (getWidth() - 180) / 2, 70, 180, 25);

    frequencyLabel.setBounds(0, top, width, 25);
    mixLabel.setBounds(width, top, width, 25);
    levelLabel.setBounds(width * 2, top, width, 25);
    ratioLabel.setBounds(width * 3, top, width, 25);
    glideLabel.setBounds(width * 4, top, width, 25);
    shapeLabel.setBounds(width * 5, top, width, 25);

    frequencySlider.setBounds(
        10, top + 25, width - 20, 140);

    frequencyNoteLabel.setBounds(
        10, top + 165, width - 20, 25);

    frequencyNoteSelector.setBounds(
        10, top + 192, width - 20, 28);

    mixSlider.setBounds(
        width + 10, top + 25, width - 20, 140);

    levelSlider.setBounds(
        width * 2 + 10, top + 25, width - 20, 140);

    // RATIO
    ratioSlider.setBounds(
        width * 3 + 10, top + 25, width - 20, 100);

    ratioIntervalLabel.setBounds(
        width * 3 + 5, top + 130, width - 10, 22);

    ratioPresets.setBounds(
        width * 3 + 10, top + 155, width - 20, 28);

    ratioWarningLabel.setBounds(
        width * 3 + 5, top + 187, width - 10, 40);

    glideSlider.setBounds(
        width * 4 + 10, top + 25, width - 20, 140);

    // SHAPE
    waveformDisplay.setBounds(
        width * 5 + 10, top + 25, width - 20, 45);

    shapeSlider.setBounds(
        width * 5 + 10, top + 75, width - 20, 110);
}

//==============================================================================
void Ringmod2AudioProcessorEditor::WaveformDisplay::setShape(
    float newShape)
{
    shape = juce::jlimit(0.0f, 1.0f, newShape);
    repaint();
}

//==============================================================================
void Ringmod2AudioProcessorEditor::WaveformDisplay::paint(
    juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();

    g.setColour(juce::Colour(0xff293237));
    g.fillRoundedRectangle(bounds, 6.0f);

    const float centreY = bounds.getCentreY();
    const float amplitude = bounds.getHeight() * 0.38f;

    g.setColour(juce::Colour(0xff59666b));
    g.drawHorizontalLine(
        static_cast<int>(centreY),
        bounds.getX() + 10.0f,
        bounds.getRight() - 10.0f);

    juce::Path waveform;

    constexpr int points = 256;

    for (int i = 0; i <= points; ++i)
    {
        const float phase =
            static_cast<float>(i) / static_cast<float>(points);

        const float sample = carrierAt(phase, shape);

        const float x =
            bounds.getX() + 10.0f
            + phase * (bounds.getWidth() - 20.0f);

        const float y = centreY - sample * amplitude;

        if (i == 0)
            waveform.startNewSubPath(x, y);
        else
            waveform.lineTo(x, y);
    }

    g.setColour(juce::Colour(accentColour));
    g.strokePath(
        waveform,
        juce::PathStrokeType(2.0f));
}
