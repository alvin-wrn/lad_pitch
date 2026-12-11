# LAD Pitch

> **An improved version is out: [Fast Pitch](https://github.com/alvin-wrn/fast_pitch)** (repository `fast_pitch`), in VST3 and VST2.
>
> - **Better stereo.** LAD Pitch runs a separate engine on each channel, so on anything that differs between left and right (a panned instrument, a stereo pair, a reverb) the two channels drift apart and the image smears. Fast Pitch analyses both channels together. In a test with a tone placed to the left, shifted up 5 semitones, the two channels stayed 0.996 alike with Fast Pitch, against 0.661 with LAD Pitch (1 = identical), and the source stayed where it was.
> - **You choose the delay**, from 0.67 ms to 21.33 ms, to the hundredth of a millisecond: shorter for playing live, longer for the cleanest sound. The host is told the latency and keeps everything in time.
> - **Formants** can be kept while the pitch moves, and shifted on their own.
>
> LAD Pitch stays available here for anyone who needs zero reported latency.

**Natural pitch shifting. Real-time performance. Minimal footprint.**

![Platform](https://img.shields.io/badge/Platform-Windows%20x64-555555?style=flat-square)
![Format](https://img.shields.io/badge/Format-VST3-BD0A58?style=flat-square)
![Language](https://img.shields.io/badge/Language-Pure%20C99-00599C?style=flat-square)
![Dependencies](https://img.shields.io/badge/External%20Dependencies-Zero-2EA043?style=flat-square)
![Latency](https://img.shields.io/badge/Reported%20Latency-0%20Samples-2EA043?style=flat-square)
![Price](https://img.shields.io/badge/Price-Free-BD0A58?style=flat-square)

LAD Pitch is a free, lightweight, real-time polyphonic pitch-shifting VST3 plugin for Windows, written entirely in pure C99.

Built around the custom DSP engine originally developed for [Light Audio Driver (LAD)](https://github.com/alvin-wrn/lad), it takes a filterbank-based phase-transformation approach to pitch shifting, designed to deliver natural-sounding results with minimal latency and computational overhead.

No external runtime frameworks. No unnecessary complexity. Just pitch shifting.

![LAD Pitch Interface](docs/screenshot.png)

## Features

### Custom real-time DSP engine

- Polyphonic pitch shifting.
- Zero samples of algorithmic latency reported to the host.
- Continuous, sample-by-sample audio processing.
- No FFT-based analysis windows.
- Custom filterbank and phase-transformation algorithm.
- Dedicated processing paths for octave transformations.
- Designed to minimize bubbling, warbling, and other audible artifacts commonly associated with low-latency pitch shifting.
- True stereo processing through independent left and right DSP instances.

### Flexible pitch control

- Transposition from -48 to +48 semitones.
- Fractional semitone adjustment.
- Optional semitone snapping.
- Customizable pitch slider boundaries.
- Direct numerical input.
- Dry/Wet mixing.
- Bypass control.
- Six quick pitch presets.

### DAW integration

- Native 64-bit VST3 plugin.
- Host parameter automation.
- Plugin state saving and restoration.
- Input and output level indicators.
- Minimalistic native Windows graphical interface.

### Lightweight by design

- Written entirely in pure C99.
- Direct implementation of Steinberg's VST3 C ABI.
- Native Win32 GDI interface.
- No JUCE or other external application frameworks.
- No additional runtime dependencies beyond standard system libraries.

## The DSP engine

LAD Pitch was originally developed to address a personal need: transforming the pitch of a musical instrument in real time without sacrificing its natural character or playability.

Rather than relying on conventional window-based pitch-shifting methods, the algorithm was developed through experimentation with musical notes, their octaves, and mathematical extrapolation.

The engine combines:

- 112 logarithmically distributed frequency bands.
- Cascaded state-variable filters.
- Adaptive subband frequency and amplitude estimation.
- Complex-domain phase transformations.
- Specialized octave-doubling and octave-halving operations.
- Incremental phase rotation for general pitch ratios.
- Adaptive smoothing and gain control.
- Optimized mathematical approximations.

Audio is processed continuously without requiring large FFT analysis windows or additional lookahead buffers.

The primary objective is to preserve the musical character of the original signal while maintaining responsiveness suitable for live instrumental performance.

### A note on latency

LAD Pitch reports zero samples of latency to the VST3 host.

This refers to the plugin's reported processing delay, not the total round-trip latency of an audio system. Frequency-dependent filter response, audio interface buffers, host processing, and other system components may still introduce latency.

## Installation

### Download

Download the repository or the precompiled plugin:

- [Download repository as ZIP](https://github.com/alvin-wrn/lad_pitch/archive/refs/heads/main.zip)
- [Precompiled VST3 plugin](https://github.com/alvin-wrn/lad_pitch/tree/main/bin)

### Install

1. Extract the downloaded archive.
2. Locate the following folder:

       bin/LAD Pitch.vst3

3. Copy the entire `LAD Pitch.vst3` folder into:

       C:\Program Files\Common Files\VST3\

4. Open your DAW and perform a VST3 plugin rescan.
5. Add LAD Pitch to an audio track or effects chain.

**Important:** Preserve the complete VST3 bundle structure. Do not copy only the internal binary.

The plugin does not require Light Audio Driver or any specific ASIO driver.

## Controls

| Control | Description |
|---|---|
| Pitch | Adjusts the pitch in semitones. |
| Minimum / Maximum | Customize the pitch slider range. |
| S | Enables or disables semitone snapping. |
| Pitch value | Allows direct numerical pitch input. |
| Dry/Wet | Blends the original and pitch-shifted signals. |
| Active / Bypassed | Enables or bypasses processing. |
| Presets | Quickly selects predefined pitch values. |
| In / Out | Displays input and output peak levels. |

### Quick presets

| Preset | Application |
|---|---|
| -12 st | One octave down. |
| -5 st | Perfect fourth down. |
| -0.40 st | Fine detuning by -40 cents. |
| 0 st | Original pitch. |
| +7 st | Perfect fifth up. |
| +12 st | One octave up. |

### Interface shortcuts

- Click a numerical pitch value to enter it directly.
- Click either slider boundary to customize its range.
- Double-click the pitch slider to reset it to zero.
- Double-click the Dry/Wet slider to reset it to 100% wet.

## Suggested use cases

- Real-time guitar-to-bass pitch transformation.
- Virtual guitar downtuning.
- Octave doubling.
- Alternative instrumental tunings.
- Parallel pitch-shifted signal layering.
- Fine pitch adjustment.
- Stereo sound design.
- Creative audio manipulation.
- Live instrumental performance.

## Building from source

### Requirements

- Windows.
- A 64-bit GCC toolchain, such as MinGW-w64 or w64devkit.

Clone the repository:

    git clone https://github.com/alvin-wrn/lad_pitch.git
    cd lad_pitch

Run:

    build.bat

The compiled plugin will be generated at:

    bin/LAD Pitch.vst3/Contents/x86_64-win/LAD Pitch.vst3

The project uses native Windows system libraries and does not require an external plugin framework.

## Project structure

    lad_pitch/
    ├── bin/
    │   └── LAD Pitch.vst3/
    │       └── Contents/
    │           └── x86_64-win/
    │               └── LAD Pitch.vst3
    ├── src/
    │   ├── dsp/
    │   │   └── lad_pitch.c
    │   ├── ui/
    │   │   └── lad_pitch_ui.c
    │   └── vst3/
    │       └── lad_pitch_vst3.c
    ├── build.bat
    └── README.md

## Related projects

### Light Audio Driver (LAD)

A lightweight ASIO driver featuring flexible node-based audio routing and the original implementation of the LAD Pitch DSP engine.

[Explore Light Audio Driver on GitHub](https://github.com/alvin-wrn/lad)

## Feedback

Feedback, bug reports, compatibility reports, and suggestions are welcome.

If you encounter an issue, please include your DAW, Windows version, sample rate, buffer size, and a brief description of the problem whenever possible.

[Open an issue](https://github.com/alvin-wrn/lad_pitch/issues)

## Free for everyone

LAD Pitch is completely free.

There are no paid features, premium editions, or Patreon-exclusive versions.

I develop these tools because I enjoy combining music and technology, solving problems, and sharing what I create with the community.

If you find my work useful and would like to support its continued development, you can voluntarily support me on Patreon.

Every gesture of support is genuinely appreciated. ♡

[![Support me on Patreon](https://img.shields.io/badge/Support%20me%20on-Patreon-BD0A58?style=for-the-badge&logo=patreon&logoColor=white)](https://www.patreon.com/c/alvin_wrn)

---

**Made out of passion. Shared with everyone. Supported by those who want to.**
