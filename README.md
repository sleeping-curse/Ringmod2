# Ringmod2

**A real-time, dual-generator ring modulator for guitar and other audio sources.**

Ringmod2 is an audio effect by **Sleeping Curse FX**. It combines two independently configurable carrier generators, continuous waveform morphing, automatic pitch tracking and performance-oriented Carrier Bend controls.

The project is open source and released under the GNU Affero General Public License v3.0.

<img width="758" height="830" alt="image" src="https://github.com/user-attachments/assets/c52e175a-adfc-4ab1-a8c6-7695106dc4bf" />

## Download

The latest release is **[Ringmod2 v1.5.0](https://github.com/sleeping-curse/Ringmod2/releases/tag/v1.5.0)**.

- Windows x64
- VST3
- Download the `Ringmod2-v1.5.0-Windows-x64.zip` archive from the [Releases page](https://github.com/sleeping-curse/Ringmod2/releases).

### Installation

1. Download and extract the ZIP archive.
2. Copy the complete `Ringmod2.vst3` folder into your system VST3 directory, usually:
   `C:\Program Files\Common Files\VST3\`
3. Rescan plugins in your DAW if necessary.

## Features

### Dual carrier generators

Two independent generators, **A** and **B**, can be configured separately. Each generator offers eight waveform types:

- **Sine** – a classic ring-modulation carrier.
- **Triangle** – a bright, harmonically focused waveform.
- **Inharmonic Cluster** – multiple partials with adjustable spread.
- **FM** – frequency-modulated sine carrier.
- **Phase Distortion** – a sine waveform with adjustable phase shaping.
- **Dual Carrier** – two sine carriers with adjustable detuning.
- **Square** – a pulse-like waveform with adjustable edge smoothing.
- **Sawtooth** – a ramp waveform with adjustable reset smoothing.

The **Shape** control continuously morphs between Generator A and Generator B. A waveform display provides a visual preview of the selected generators and the resulting morph.

Triangle, Square and Sawtooth each have a dedicated **Smooth** control. Smoothing rounds waveform transitions while retaining the characteristic shape: triangle flanks, square plateaus and the sawtooth ramp are preserved.

### Pitch tracking and frequency control

- **Pitch Tracking** uses a YIN-based detector to follow input pitch (60–1200 Hz).
- With tracking disabled, the carrier frequency is set manually from 20 to 5000 Hz.
- **Ratio** scales the detected pitch to set the carrier frequency.
- Musical interval presets are available, alongside continuous ratio adjustment.
- **Glide** controls the transition time for tracked frequency changes.

If no reliable pitch is detected, the processor falls back to the manual Frequency setting.

### Carrier Bend

Carrier Bend adds an attack-triggered upward or downward carrier pitch movement:

- Three-position mode switch: **DOWN / OFF / UP**.
- **Amount** sets the bend interval, from 0 to 36 semitones.
- **Attack Threshold** sets the input level required to trigger the bend.
- **Bend Time** sets the bend duration.

The input level meter helps monitor the signal level used by the attack detector.

### Guitar Fade Out

The **Guitar Fade Out** control adjusts the reduction of the dry guitar signal during the bend, with a separate **Fade Out Time** control.

### Output

- **Mix** controls the balance between dry input and processed signal.
- **Level** adjusts output gain from -12 to +12 dB.
- Mono and stereo processing.
- Parameter state is saved and restored by the host.

## Parameters

| Parameter | Range | Default |
|---|---:|---:|
| Shape | 0–100% | 0% |
| Frequency | 20–5000 Hz | 440 Hz |
| Mix | 0–100% | 100% |
| Level | -12 to +12 dB | 0 dB |
| Pitch Tracking | On / Off | On |
| Ratio | 0.05–2.5 | 0.5 |
| Glide | 0–500 ms | 0 ms |
| Carrier Bend | Down / Off / Up | Off |
| Bend Amount | 0–36 semitones | 12 st |
| Attack Threshold | -60–0 dBFS | -30 dBFS |
| Bend Time | 0–2000 ms | 0 ms |
| Guitar Fade Out | 0–100% | 0% |
| Fade Out Time | 0–500 ms | 100 ms |

### Generator-specific controls

Only the controls relevant to the selected waveform are shown.

| Generator | Control | Range | Default |
|---|---|---:|---:|
| Inharmonic Cluster | Partials | 2–12 | 6 |
| Inharmonic Cluster | Spread | 0–100% | 35% |
| FM | Modulator Frequency | 1–5000 Hz | 170 Hz |
| FM | Depth | 0–100% | 35% |
| Phase Distortion | Intensity | 0–100% | 50% |
| Dual Carrier | Detune | 0–1200 cents | 25 cents |
| Triangle / Square / Sawtooth | Smooth | 0–100% | 0% |

Generator A defaults to Sine; Generator B defaults to Triangle.

## Build from source

### Requirements

- Windows
- JUCE 9.0.7
- Visual Studio 2026
- A C++17-compatible compiler

### Build steps

1. Open `Ringmod2.jucer` in Projucer.
2. Configure the JUCE module paths for your installation.
3. Save the project and open the generated Visual Studio solution.
4. Select the **Release** configuration and **x64** platform.
5. Build the solution.

## License

Ringmod2 is free software licensed under the **GNU Affero General Public License v3.0 (AGPL-3.0)**.

See the [LICENSE](LICENSE) file for the complete license text.

## Author

**Sleeping Curse FX**

[GitHub repository](https://github.com/sleeping-curse/Ringmod2)
