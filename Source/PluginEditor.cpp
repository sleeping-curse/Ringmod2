#include "PluginEditor.h"
#include <cmath>

namespace
{
    constexpr auto backgroundColour = 0xff202629;
    constexpr auto accentColour = 0xff65d6a5;
    constexpr auto textColour = 0xffeeeeee;
    constexpr auto inactiveColour = 0xff626b70;
}

void PitchTrackingToggleButton::paintButton(
    juce::Graphics& g, bool, bool)
{
    const bool enabled = getToggleState();

    const auto accent = enabled
        ? juce::Colour(0xff65d6a5)
        : juce::Colour(0xffef6262);

    const auto background = enabled
        ? juce::Colour(0xff244e40)
        : juce::Colour(0xff492b30);

    auto bounds = getLocalBounds().toFloat();

    const float boxSize = juce::jmin(38.0f, bounds.getWidth() * 0.42f);

    auto box = juce::Rectangle<float>(
        bounds.getCentreX() - boxSize * 0.5f,
        bounds.getY() + 5.0f,
        boxSize, boxSize);

    g.setColour(background);
    g.fillRoundedRectangle(box, 5.0f);

    g.setColour(accent);
    g.drawRoundedRectangle(box, 5.0f, 2.0f);

    if (enabled)
    {
        juce::Path check;
        check.startNewSubPath(
            box.getX() + boxSize * 0.22f,
            box.getY() + boxSize * 0.52f);
        check.lineTo(
            box.getX() + boxSize * 0.43f,
            box.getY() + boxSize * 0.72f);
        check.lineTo(
            box.getX() + boxSize * 0.80f,
            box.getY() + boxSize * 0.30f);

        g.strokePath(check,
            juce::PathStrokeType(3.0f,
                juce::PathStrokeType::curved,
                juce::PathStrokeType::rounded));
    }

    g.setColour(accent);
    g.setFont(juce::Font(juce::FontOptions(14.0f).withStyle("Bold")));

    g.drawText("PITCH",
        bounds.withY(box.getBottom() + 7.0f)
        .withHeight(19.0f),
        juce::Justification::centred);

    g.drawText("TRACKING",
        bounds.withY(box.getBottom() + 25.0f)
        .withHeight(19.0f),
        juce::Justification::centred);
}

void CarrierBendSwitch::mouseDown(const juce::MouseEvent& event)
{
    selectPositionFromX(event.x);
}

void CarrierBendSwitch::mouseDrag(const juce::MouseEvent& event)
{
    selectPositionFromX(event.x);
}

void CarrierBendSwitch::selectPositionFromX(int x)
{
    if (getWidth() <= 0)
        return;

    // Visual order: DOWN (2), OFF (0), UP (1).
    const int position = juce::jlimit(0, 2, (x * 3) / getWidth());
    static constexpr int parameterValues[] = { 2, 0, 1 };
    setValue(static_cast<double>(parameterValues[position]),
        juce::sendNotificationSync);
}

void CarrierBendSwitch::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    constexpr float gap = 3.0f;
    const float segmentWidth = (bounds.getWidth() - 2.0f * gap) / 3.0f;
    const int selected = juce::jlimit(0, 2, juce::roundToInt(getValue()));
    static const char* labels[] = { "DOWN", "OFF", "UP" };
    static constexpr int parameterValues[] = { 2, 0, 1 };

    for (int i = 0; i < 3; ++i)
    {
        auto segment = juce::Rectangle<float>(
            bounds.getX() + i * (segmentWidth + gap),
            bounds.getY(), segmentWidth, bounds.getHeight());

        const bool active = parameterValues[i] == selected;
        const bool isOff = i == 1;

        g.setColour(isOff
            ? (active ? juce::Colour(0xff842f35) : juce::Colour(0xff48272b))
            : (active ? juce::Colour(0xff244e40) : juce::Colour(0xff293237)));
        g.fillRoundedRectangle(segment, 5.0f);

        g.setColour(isOff
            ? (active ? juce::Colour(0xffff777f) : juce::Colour(0xffb85b63))
            : (active ? juce::Colour(0xff65d6a5) : juce::Colour(0xff626b70)));
        g.drawRoundedRectangle(segment, 5.0f, active ? 2.0f : 1.0f);

        g.setFont(juce::Font(juce::FontOptions(12.0f).withStyle("Bold")));
        g.drawFittedText(labels[i], segment.toNearestInt(),
            juce::Justification::centred, 1);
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
    setupSlider(bendTimeSlider);
    setupSlider(guitarFadeOutSlider);
    setupSlider(guitarFadeOutTimeSlider);
    setupSlider(shapeSlider);
    setupSlider(carrierBendAmountSlider);
    setupSlider(carrierBendThresholdSlider);

    carrierBendAmountSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    carrierBendAmountSlider.setTextBoxStyle(
        juce::Slider::TextBoxRight, false, 58, 22);
    carrierBendThresholdSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    carrierBendThresholdSlider.setTextBoxStyle(
        juce::Slider::TextBoxRight, false, 58, 22);
    bendTimeSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    bendTimeSlider.setTextBoxStyle(
        juce::Slider::TextBoxRight, false, 58, 22);
    guitarFadeOutSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    guitarFadeOutSlider.setTextBoxStyle(
        juce::Slider::TextBoxRight, false, 52, 22);
    guitarFadeOutTimeSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    guitarFadeOutTimeSlider.setTextBoxStyle(
        juce::Slider::TextBoxRight, false, 58, 22);

    carrierBendModeSelector.setSliderStyle(juce::Slider::LinearHorizontal);
    carrierBendModeSelector.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    carrierBendModeSelector.setRange(0.0, 2.0, 1.0);

    for (int slot = 0; slot < 2; ++slot)
    {
        for (auto& knob : generators[static_cast<size_t>(slot)].knobs)
            setupSlider(knob);

        setupGenerator(slot);
    }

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
    bendTimeSlider.setTextValueSuffix(" ms");
    guitarFadeOutSlider.setTextValueSuffix(" %");
    guitarFadeOutTimeSlider.setTextValueSuffix(" ms");
    carrierBendAmountSlider.setTextValueSuffix(" st");
    carrierBendThresholdSlider.setTextValueSuffix(" dBFS");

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
    setupLabel(bendTimeLabel, "BEND TIME");
    setupLabel(shapeLabel, "SHAPE");
    setupLabel(carrierBendModeLabel, "MODE");
    setupLabel(carrierBendSectionTitle, "CARRIER BEND");
    setupLabel(guitarFadeOutLabel, "GUITAR FADE OUT");
    setupLabel(guitarFadeOutTimeLabel, "FADE OUT TIME");
    setupLabel(carrierBendAmountLabel, "AMOUNT");
    setupLabel(carrierBendThresholdLabel, "ATTACK THRESHOLD");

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
    addAndMakeVisible(bendTimeSlider);
    addAndMakeVisible(guitarFadeOutSlider);
    addAndMakeVisible(guitarFadeOutTimeSlider);
    addAndMakeVisible(shapeSlider);
    addAndMakeVisible(carrierBendModeSelector);
    addAndMakeVisible(carrierBendAmountSlider);
    addAndMakeVisible(carrierBendThresholdSlider);
    addAndMakeVisible(inputLevelMeter);

    addAndMakeVisible(frequencyLabel);
    addAndMakeVisible(mixLabel);
    addAndMakeVisible(levelLabel);
    addAndMakeVisible(ratioLabel);
    addAndMakeVisible(glideLabel);
    addAndMakeVisible(bendTimeLabel);
    addAndMakeVisible(shapeLabel);
    addAndMakeVisible(carrierBendModeLabel);
    addAndMakeVisible(carrierBendSectionTitle);
    addAndMakeVisible(guitarFadeOutLabel);
    addAndMakeVisible(guitarFadeOutTimeLabel);
    addAndMakeVisible(carrierBendAmountLabel);
    addAndMakeVisible(carrierBendThresholdLabel);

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

    bendTimeAttachment =
        std::make_unique<SliderAttachment>(
            audioProcessor.parameters, "carrierBendTime", bendTimeSlider);

    guitarFadeOutAttachment =
        std::make_unique<SliderAttachment>(
            audioProcessor.parameters, "guitarFadeOut", guitarFadeOutSlider);

    guitarFadeOutTimeAttachment =
        std::make_unique<SliderAttachment>(
            audioProcessor.parameters, "guitarFadeOutTime", guitarFadeOutTimeSlider);

    shapeAttachment =
        std::make_unique<SliderAttachment>(
            audioProcessor.parameters, "shape", shapeSlider);

    carrierBendModeAttachment =
        std::make_unique<SliderAttachment>(
            audioProcessor.parameters, "carrierBend", carrierBendModeSelector);

    carrierBendAmountAttachment =
        std::make_unique<SliderAttachment>(
            audioProcessor.parameters, "carrierBendAmount", carrierBendAmountSlider);

    carrierBendThresholdAttachment =
        std::make_unique<SliderAttachment>(
            audioProcessor.parameters, "carrierBendThreshold", carrierBendThresholdSlider);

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

    updateWaveform();

    startTimerHz(10);

    setSize(760, 830);
}

//==============================================================================
Ringmod2AudioProcessorEditor::~Ringmod2AudioProcessorEditor()
{
    stopTimer();
}

void InputLevelMeter::setLevels(float newInputDb, float newThresholdDb)
{
    newInputDb = juce::jlimit(-60.0f, 0.0f, newInputDb);
    newThresholdDb = juce::jlimit(-60.0f, 0.0f, newThresholdDb);

    if (std::abs(inputDb - newInputDb) < 0.2f
        && std::abs(thresholdDb - newThresholdDb) < 0.05f)
        return;

    inputDb = newInputDb;
    thresholdDb = newThresholdDb;
    repaint();
}

void InputLevelMeter::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    auto bar = bounds.removeFromTop(12.0f).reduced(1.0f, 1.0f);

    g.setColour(juce::Colour(0xff343b40));
    g.fillRoundedRectangle(bar, 3.0f);

    const float levelPosition =
        juce::jmap(inputDb, -60.0f, 0.0f, 0.0f, bar.getWidth());
    auto fill = bar.withWidth(juce::jlimit(0.0f, bar.getWidth(), levelPosition));

    g.setColour(juce::Colour(accentColour));
    g.fillRoundedRectangle(fill, 3.0f);

    const float thresholdX = bar.getX()
        + juce::jmap(thresholdDb, -60.0f, 0.0f, 0.0f, bar.getWidth());

    g.setColour(juce::Colour(0xffffb347));
    g.drawLine(thresholdX, bar.getY() - 2.0f,
        thresholdX, bar.getBottom() + 2.0f, 2.0f);

    g.setFont(juce::Font(juce::FontOptions(10.0f)));
    g.setColour(juce::Colour(textColour));
    g.drawText(juce::String(inputDb, 1) + " dBFS",
        getLocalBounds().withTop(14), juce::Justification::centredLeft);
    g.setColour(juce::Colour(0xffffb347));
    g.drawText("THR " + juce::String(thresholdDb, 1),
        getLocalBounds().withTop(14), juce::Justification::centredRight);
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

    const int bendMode = juce::roundToInt(
        audioProcessor.parameters.getRawParameterValue("carrierBend")->load());
    const bool bendEnabled = bendMode != 0;

    carrierBendModeSelector.setEnabled(trackingEnabled);
    carrierBendAmountSlider.setEnabled(trackingEnabled && bendEnabled);
    // Attack Threshold is only relevant while Carrier Bend is active.
    carrierBendThresholdSlider.setEnabled(trackingEnabled && bendEnabled);
    carrierBendModeLabel.setColour(
        juce::Label::textColourId,
        trackingEnabled ? juce::Colour(textColour) : juce::Colour(inactiveColour));
    carrierBendAmountLabel.setColour(
        juce::Label::textColourId,
        trackingEnabled && bendEnabled
            ? juce::Colour(textColour) : juce::Colour(inactiveColour));
    carrierBendThresholdLabel.setColour(
        juce::Label::textColourId,
        trackingEnabled && bendEnabled
            ? juce::Colour(textColour) : juce::Colour(inactiveColour));
    carrierBendAmountSlider.setAlpha(
        trackingEnabled && bendEnabled ? 1.0f : 0.4f);
    carrierBendThresholdSlider.setAlpha(
        trackingEnabled && bendEnabled ? 1.0f : 0.4f);
    bendTimeSlider.setEnabled(trackingEnabled && bendEnabled);
    bendTimeLabel.setColour(
        juce::Label::textColourId,
        trackingEnabled && bendEnabled
            ? juce::Colour(textColour) : juce::Colour(inactiveColour));
    bendTimeSlider.setAlpha(
        trackingEnabled && bendEnabled ? 1.0f : 0.4f);

    guitarFadeOutSlider.setEnabled(trackingEnabled && bendEnabled);
    guitarFadeOutTimeSlider.setEnabled(trackingEnabled && bendEnabled);
    const auto fadeControlColour = trackingEnabled && bendEnabled
        ? juce::Colour(textColour) : juce::Colour(inactiveColour);
    guitarFadeOutLabel.setColour(
        juce::Label::textColourId, fadeControlColour);
    guitarFadeOutTimeLabel.setColour(
        juce::Label::textColourId, fadeControlColour);
    guitarFadeOutSlider.setAlpha(
        trackingEnabled && bendEnabled ? 1.0f : 0.4f);
    guitarFadeOutTimeSlider.setAlpha(
        trackingEnabled && bendEnabled ? 1.0f : 0.4f);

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

    // Glide remains pitch-tracking smoothing in every Carrier Bend mode.
    glideSlider.setEnabled(trackingEnabled);
    glideLabel.setColour(
        juce::Label::textColourId, trackingColour);
    glideSlider.setAlpha(trackingEnabled ? 1.0f : 0.4f);

    inputLevelMeter.setLevels(
        audioProcessor.getInputLevelDb(),
        static_cast<float>(carrierBendThresholdSlider.getValue()));

    updateWaveform();
}

//==============================================================================
void Ringmod2AudioProcessorEditor::setupGenerator(int slot)
{
    static const char* suffixes[] =
    { "Partials", "Spread", "FmFreq", "FmDepth", "PdAmount", "Detune", "Smooth" };
    static const char* names[] =
    { "PARTIALS", "SPREAD", "MOD FREQ", "DEPTH", "INTENSITY", "DETUNE", "SMOOTH" };
    static const char* units[] = { "", " %", " Hz", " %", " %", " ct", " %" };

    auto& g = generators[static_cast<size_t>(slot)];
    const juce::String prefix = slot == 0 ? "a" : "b";

    auto setupText = [this](juce::Label& label, const juce::String& text)
        {
            label.setText(text, juce::dontSendNotification);
            label.setJustificationType(juce::Justification::centred);
            label.setColour(juce::Label::textColourId, juce::Colour(textColour));
            label.setFont(juce::Font(juce::FontOptions(13.0f, juce::Font::bold)));
            addAndMakeVisible(label);
        };

    setupText(g.title, slot == 0 ? "GENERATOR A" : "GENERATOR B");

    g.selector.addItemList(Ringmod2AudioProcessor::getGeneratorNames(), 1);
    g.selector.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(g.selector);

    for (size_t i = 0; i < static_cast<size_t>(knobCount); ++i)
    {
        g.knobs[i].setTextValueSuffix(units[i]);
        addChildComponent(g.knobs[i]);
        setupText(g.knobLabels[i], names[i]);

        g.knobAttachments[i] = std::make_unique<SliderAttachment>(
            audioProcessor.parameters, prefix + suffixes[i], g.knobs[i]);
    }

    g.selector.onChange = [this, slot]
        {
            updateGeneratorVisibility(slot);
            updateWaveform();
        };

    g.selectorAttachment = std::make_unique<
        juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
            audioProcessor.parameters,
            slot == 0 ? "genA" : "genB", g.selector);

    updateGeneratorVisibility(slot);
}

void Ringmod2AudioProcessorEditor::updateGeneratorVisibility(int slot)
{
    using P = Ringmod2AudioProcessor;

    auto& g = generators[static_cast<size_t>(slot)];
    const int type = g.selector.getSelectedItemIndex();

    const bool visible[] =
    {
        type == P::cluster, type == P::cluster,
        type == P::fm, type == P::fm,
        type == P::phaseDistortion,
        type == P::dualCarrier,
        type == P::triangle || type == P::square || type == P::sawtooth
    };

    for (size_t i = 0; i < static_cast<size_t>(knobCount); ++i)
    {
        g.knobs[i].setVisible(visible[i]);
        g.knobLabels[i].setVisible(visible[i]);
    }

    layoutGenerator(slot);
}

void Ringmod2AudioProcessorEditor::layoutGenerator(int slot)
{
    auto& g = generators[static_cast<size_t>(slot)];

    if (g.area.isEmpty())
        return;

    auto area = g.area.reduced(8, 6);
    g.title.setBounds(area.removeFromTop(20));
    g.selector.setBounds(area.removeFromTop(28).reduced(60, 0));
    area.removeFromTop(4);

    int count = 0;

    for (auto& knob : g.knobs)
        count += knob.isVisible() ? 1 : 0;

    if (count == 0)
        return;

    constexpr int knobWidth = 120;
    int x = area.getCentreX() - count * knobWidth / 2;

    for (size_t i = 0; i < static_cast<size_t>(knobCount); ++i)
    {
        if (!g.knobs[i].isVisible())
            continue;

        g.knobLabels[i].setBounds(x, area.getY(), knobWidth, 18);
        g.knobs[i].setBounds(x + 5, area.getY() + 18,
            knobWidth - 10, area.getHeight() - 18);
        x += knobWidth;
    }
}

void Ringmod2AudioProcessorEditor::updateWaveform()
{
    waveformDisplay.setState(
        audioProcessor.getGeneratorSettings(0),
        audioProcessor.getGeneratorSettings(1),
        static_cast<float>(shapeSlider.getValue() * 0.01),
        frequencySlider.getValue());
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

    g.setColour(juce::Colour(0xff343b40));

    // Main controls section.
    g.drawRoundedRectangle(
        juce::Rectangle<float>(5.0f, 65.0f,
            static_cast<float>(getWidth() - 10), 220.0f),
        8.0f, 1.2f);

    // Generator A and B sections.
    for (const auto& generator : generators)
        g.drawRoundedRectangle(generator.area.toFloat(), 8.0f, 1.0f);

    // Shape and waveform preview section.
    g.drawRoundedRectangle(
        juce::Rectangle<float>(5.0f, 475.0f,
            static_cast<float>(getWidth() - 10), 135.0f),
        8.0f, 1.2f);

    // Carrier Bend section, moved to the bottom.
    g.drawRoundedRectangle(
        juce::Rectangle<float>(5.0f, 620.0f,
            static_cast<float>(getWidth() - 10), 195.0f),
        8.0f, 1.2f);
}

//==============================================================================
void Ringmod2AudioProcessorEditor::resized()
{
    const int width = getWidth() / 6;
    const int top = 85;

    // Main controls section.
    frequencyLabel.setBounds(0, top, width, 25);
    mixLabel.setBounds(width, top, width, 25);
    levelLabel.setBounds(width * 2, top, width, 25);
    ratioLabel.setBounds(width * 3, top, width, 25);
    glideLabel.setBounds(width * 4, top, width, 25);
    pitchTrackingButton.setBounds(
        width * 5 + 2, top + 45, width - 4, 105);

    frequencySlider.setBounds(
        10, top + 25, width - 20, 100);
    frequencyNoteLabel.setBounds(
        10, top + 130, width - 10, 22);
    frequencyNoteSelector.setBounds(
        10, top + 155, width - 20, 28);
    mixSlider.setBounds(
        width + 10, top + 25, width - 20, 140);
    levelSlider.setBounds(
        width * 2 + 10, top + 25, width - 20, 140);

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

    // Generator A and B sections.
    for (int slot = 0; slot < 2; ++slot)
    {
        generators[static_cast<size_t>(slot)].area =
            juce::Rectangle<int>(10 + slot * 375, 300, 365, 165);
        layoutGenerator(slot);
    }

    // Shape control and live waveform preview.
    shapeLabel.setBounds(15, 485, 130, 22);
    shapeSlider.setBounds(15, 507, 130, 90);
    waveformDisplay.setBounds(
        165, 490, getWidth() - 185, 105);

    // Carrier Bend section at the bottom.
    carrierBendSectionTitle.setBounds(0, 632, getWidth(), 22);

    // Four evenly spaced control groups, centred within the section.
    constexpr int groupY = 660;
    constexpr int labelHeight = 20;

    carrierBendModeLabel.setBounds(25, groupY, 160, labelHeight);
    carrierBendModeSelector.setBounds(25, groupY + 23, 160, 30);
    carrierBendAmountLabel.setBounds(25, groupY + 59, 160, labelHeight);
    carrierBendAmountSlider.setBounds(25, groupY + 81, 160, 22);

    carrierBendThresholdLabel.setBounds(205, groupY, 165, labelHeight);
    carrierBendThresholdSlider.setBounds(205, groupY + 23, 165, 34);
    inputLevelMeter.setBounds(205, groupY + 60, 165, 34);

    bendTimeLabel.setBounds(390, groupY, 165, labelHeight);
    bendTimeSlider.setBounds(390, groupY + 23, 165, 34);

    guitarFadeOutLabel.setBounds(575, groupY, 160, labelHeight);
    guitarFadeOutSlider.setBounds(575, groupY + 23, 160, 34);
    guitarFadeOutTimeLabel.setBounds(575, groupY + 60, 160, labelHeight);
    guitarFadeOutTimeSlider.setBounds(575, groupY + 82, 160, 22);
}

//==============================================================================
void Ringmod2AudioProcessorEditor::WaveformDisplay::setState(
    const Ringmod2AudioProcessor::GeneratorSettings& newA,
    const Ringmod2AudioProcessor::GeneratorSettings& newB,
    float newShape, double newCarrierHz)
{
    const auto same = [](const auto& x, const auto& y)
        {
            return x.type == y.type && x.partials == y.partials
                && x.spread == y.spread && x.fmHz == y.fmHz
                && x.fmDepth == y.fmDepth && x.pdAmount == y.pdAmount
                && x.detuneCents == y.detuneCents && x.smooth == y.smooth;
        };

    // Redraw only when something visible has changed.
    if (same(a, newA) && same(b, newB)
        && shape == juce::jlimit(0.0f, 1.0f, newShape)
        && carrierHz == newCarrierHz)
        return;

    a = newA;
    b = newB;
    shape = juce::jlimit(0.0f, 1.0f, newShape);
    carrierHz = newCarrierHz;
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

    constexpr int points = 512;
    constexpr double shownCycles = 2.0;

    std::array<float, points + 1> samples{};
    float peak = 1.0f;

    for (int i = 0; i <= points; ++i)
    {
        const double cycles = shownCycles * i / points;
        const float first =
            Ringmod2AudioProcessor::previewSample(a, cycles, carrierHz);
        const float second =
            Ringmod2AudioProcessor::previewSample(b, cycles, carrierHz);

        samples[static_cast<size_t>(i)] = first + shape * (second - first);
        peak = juce::jmax(peak, std::abs(samples[static_cast<size_t>(i)]));
    }

    for (int i = 0; i <= points; ++i)
    {
        const float phase =
            static_cast<float>(i) / static_cast<float>(points);

        const float sample = samples[static_cast<size_t>(i)] / peak;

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
