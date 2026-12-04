# LAD Pitch (VST3)

**Zero-latency polyphonic pitch shifter VST3 plugin for Windows.**

Written entirely in pure C99 with zero external dependencies, built around the custom filterbank & phase-transformation DSP engine from [Light Audio Driver (LAD)](https://github.com/alvin-wrn/lad).

## Features

- **Pure C99 & dependency-free** (uses Steinberg's C ABI `vst3_c_api.h` and native Win32 GDI).
- **True stereo processing** (independent Left/Right DSP instances).
- **0 samples algorithmic delay** reported to the host.
- **Editable pitch range** (`-48` to `+48` semitones), **Snap Semitone** (`S`), **Dry/Wet**, **Bypass**, quick presets (`-12 st`, `-5 st`, `-0.40 st`, `0 st`, `+7 st`, `+12 st`), and full DAW automation + state saving.

## Installation

Copy `bin/LAD Pitch.vst3` into `C:\Program Files\Common Files\VST3\` and scan for new plugins in your DAW (e.g. FL Studio).

## Build

Run `build.bat` using GCC (MinGW-w64 / `w64devkit`).

## Free for everyone

[![Support me on Patreon](https://img.shields.io/badge/Support%20me%20on-Patreon-BD0A58?style=for-the-badge&logo=patreon&logoColor=white)](https://www.patreon.com/c/alvin_wrn)
