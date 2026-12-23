# Ringmod2

A real-time ring modulator VST3 audio effect by Sleeping Curse FX.

## Features

- Sine-wave ring modulation.
- Manual carrier frequency: 20 to 5000 Hz.
- YIN-based automatic pitch tracking (60 to 1200 Hz).
- Adjustable pitch ratio.
- Adjustable glide for smooth pitch transitions.
- Mix control (0 to 100%).
- Output level control (-12 to +12 dB).
- Mono and stereo processing.
- Automatic parameter state save and restore.

## Parameters

| Parameter | Range | Default |
|---|---:|---:|
| Frequency | 20 to 5000 Hz | 440 Hz |
| Mix | 0 to 100% | 100% |
| Level | -12 to +12 dB | 0 dB |
| Pitch Tracking | On / Off | On |
| Ratio | 0.05 to 4.0 | 0.5 |
| Glide | 0 to 500 ms | 0 ms |

When Pitch Tracking is enabled, the detected input pitch is multiplied by the Ratio parameter to determine the carrier frequency. If no reliable pitch is detected, the plugin falls back to the manual Frequency setting.

## Build requirements

- JUCE 9.0.7
- Visual Studio 2026 (Windows build)
- C++17 compatible compiler

Open `Ringmod2.jucer` with Projucer and configure the JUCE module paths for your installation. Then open the generated Visual Studio solution and build the Release configuration.

VST3 is the tested plugin format. Audio Unit is also configured as a project target, but has not been tested and requires macOS.

## License

This project is licensed under the GNU Affero General Public License v3.0 (AGPL-3.0).

See [LICENSE](LICENSE).

## Author

Sleeping Curse FX
