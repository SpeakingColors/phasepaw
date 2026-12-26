<p align="center"><img src="packaging/icon/phasepaw-256.png" width="120" alt="PhasePaw logo"></p>

# PhasePaw

See whether your kick and bass add up or cancel each other, and fix it with one click. Free and open source for Linux, Windows and macOS (VST3 and standalone app) by Studio 87. No AI.

<p align="center"><img src="docs/screenshot.png" width="900" alt="PhasePaw window"><br><sub>The real plugin window.</sub></p>

**[Download the latest release](https://github.com/SpeakingColors/phasepaw/releases)** (test builds: measured, not yet tried in many DAWs). [Manual (PDF)](docs/PhasePaw-manual.pdf)

## What it does
- Sits on the bass with the kick in the sidechain, or on the kick with the bass in the sidechain.
- One verdict: in phase, careful or cancelling, with the change of the low end in dB and the best this kick and bass can reach.
- Auto Align sets polarity, phase rotation and time shift in one click.
- Shows kick, bass and their sum after every kick hit, a phase needle, and a bar for every third of an octave that you can drag.
- Changes only phase and timing, never the level: the band is not an EQ.
- Tells you the same fix at the source (synth start phase or a nudge in ms), and warns when the bass has no retrigger.
- Mono and Low end buttons to check by ear.

## Install
One zip for all systems. Linux: open the `linux` folder and double click `PhasePaw-Setup`. Windows: run the `.exe`. macOS: open the `.pkg`. Details, removing and the "unknown publisher" warning: `INSTALL.txt`. Works offline.

## Build
`cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build` (JUCE is fetched by CMake). `core/` holds the tested maths ([results](docs/prototype-results.md)), `live_test` checks that the live version does the same. Playable mockup: `docs/mockup/index.html`.

## Privacy and licence
No telemetry, no network, no data collected. AGPL-3.0-or-later; the logo is not included, see LOGO.txt. Fonts: Barlow Condensed and JetBrains Mono (OFL).

This repository does not take issues or pull requests. You are welcome to fork it; forks are maintained by their owners. Support: https://ko-fi.com/studio87
