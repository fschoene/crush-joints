# CrushJoints

A JUCE-based distortion and compressor plugin, inspired by the classic CamelCrusher by Camel Audio. As I struggled
to get the original to work on my new system, I had to compromise and tinker alot with other options when opening 
older projects. Even then, sometimes the results still left something to be desired, so as an avid enjoyer of the
original, this project was incepted. It has to be stated, that this is no attempt of a complete one-to-one clone
of the plugin, but rather an attempt to approximate the original's sounds as close as possible. This allows to 
add some extra features, while still offering the same sound.  
This project is heavily influenced/inspired by other peoples projects, specifically:
 - **[reverse-camel](https://github.com/soerenbnoergaard/reverse-camel)**: for the black box analysis of the tube and mech distortion modules
 - **[CrushClone](https://github.com/doxiedevops/CrushClone)**: for the general idea of building this (also I snatched their presets)

## Overview

![CrushJoints editor — risograph skin](docs/images/editor.png)

![CrushJoints editor — duotone skin](docs/images/editor-f.png)

The fundamental aim of CrushJoints is to be a faithful recreation of the CamelCrusher effect chain. 
In this regard it is featuring:
- Tube and Mech distortion dials
- 12 dB/octave low-pass filter with resonance (Q 1–7)
- One-knob compressor with Phat mode
- Safe Randomize (right-click for the unconstrained YOLO mode)
- Master volume and mix controls
- The 20 presets of the original

Beyond that, CrushJoints also has:
- A/B parameter comparison with copy-between-slots
- A resizable interface
- Per-parameter randomize locks
- 11 additional CrushClone presets
- Global input gain and automatic gain matching
- Two switchable skins (risograph and duotone) with a Style button
- Live module activity strips in the duotone skin
- Reorderable effect chain (Mech, Filter, Tube, Compressor; Master fixed last)
- Input and output peak meters with clip indicators
- Right-click menu with MIDI Learn for every knob and switch, and Linear/Circular knob drag
- A preset browser with search, favourites and import/export
- Keyboard navigation with focus rings and accessibility labels
- Native mono/stereo bus support for mono tracks

## Install

> **important note:** The functionality of the plugin was, to this point, only tested on MacOS on Reaper 7.
> Although GitHub compiles versions for both Windows and Linux. I don't have the means to test them. If you are
> running the plugin on either of these systems and it does (not) work for you, let me know!

The plugin needs macOS 11 (Big Sur) or newer on macOS.

1. Go to the release page and download the appropriate file for your system
2. There is no installer, just the plain VST3/AU plugin files, so you have to copy them 
 wherever these usually live on your system. That means generally:
   - **for macOS**: `CrushJoints.vst3` → `~/Library/Audio/Plug-Ins/VST3/` and
     `CrushJoints.component` → `~/Library/Audio/Plug-Ins/Components/`
     (use `/Library/Audio/Plug-Ins/...` to install for all users)
   - **for Windows**: the `CrushJoints.vst3` folder → `C:\Program Files\Common Files\VST3\`
   - **for Linux**: the `CrushJoints.vst3` folder → `~/.vst3/`
     (or `/usr/lib/vst3/` for a system-wide install)
3. Start your DAW. If this is not done automatically, let it rescan for new plugins.

**macOS says the plugin is damaged or cannot be checked?** The builds are not signed with an Apple
developer certificate, so macOS blocks downloaded copies. If you trust the download, remove the block
in the Terminal and rescan in your DAW:

```sh
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/CrushJoints.vst3
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/CrushJoints.component
```


## MIDI Learn

Right-click a knob or switch, choose MIDI Learn and move a controller. The plugin only sees MIDI that
reaches its own track. An audio track gets none by default. In Reaper, set the input of the track with CrushJoints to your MIDI
controller and arm the track.

To keep an audio input on that track, use a second track for the controller:

1. Choose the controller as its MIDI input, arm it and turn on record monitoring.
2. Add a send from it to the track with CrushJoints: audio *None*, MIDI *All*.

If nothing arrives, the plugin says so in its footer after three seconds.

## Building (MacOS)

### Prerequisites
- Xcode Command Line Tools
- CMake 3.22 or newer
- A JUCE 8/9 source checkout (tested with JUCE 9.0.4)

### Build Steps
1. Clone the repo
2. Point CMake at your JUCE checkout:
   ```sh
   cmake -B build -DCMAKE_BUILD_TYPE=Release -DJUCE_ROOT=/path/to/JUCE
   ```
   `JUCE_ROOT` can be left out when a `JUCE` folder is next to or one level above
   the repository, or when the `JUCE_ROOT` environment variable is set.
3. Build:
   ```sh
   cmake --build build --config Release -j8
   ```

The built artefacts are in `build/CrushJoints_artefacts/Release/`.
Copy the VST3/AU bundles to `~/Library/Audio/Plug-Ins/VST3/` and
`~/Library/Audio/Plug-Ins/Components/` respectively.

Run the offline tests with:

```sh
./build/CrushJointsTests_artefacts/Release/CrushJointsTests
./build/CrushJointsProcessorTests_artefacts/Release/CrushJointsProcessorTests
```

User presets are saved to
`~/Library/Application Support/CrushJoints/Presets.xml` on macOS. They appear in
the plugin's own preset list; the host program list stays on the stable 32
factory presets. The preset browser is grouped by bank and also offers search,
favourites (shared by all instances) and import/export of user presets.

## Development

Project documentation lives in [docs/](docs/):

- [Background](docs/RESEARCH.md) — CamelCrusher history, manual, original UI and sources
- [Measurements](docs/MEASUREMENTS.md) — measured behaviour of the original (ground truth)
- [Architecture](docs/ARCHITECTURE.md) — build, signal chain, parameters, presets, state and editor
- [Status](docs/STATUS.md) — tests, validation results, known gaps and deviations
- [Roadmap](docs/ROADMAP.md) — version scope, milestones and idea backlog
- [Bugs](docs/BUGS.md) — known and fixed problems

This project follows a phased development approach described in the roadmap.

## License

This project is licensed under the GPLv3 license - see the LICENSE file for details.
