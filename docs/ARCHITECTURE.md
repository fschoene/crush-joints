# Architecture

How CrushJoints is built today. Measured behaviour of the original is in
[MEASUREMENTS.md](MEASUREMENTS.md); current state, gaps and validation in
[STATUS.md](STATUS.md); planned work in [ROADMAP.md](ROADMAP.md).

## 1. Framework choice

JUCE (C++17) was chosen over NIH-plug, iPlug2 and DPF because:

- it provides the DSP building blocks the project needs (`IIR`,
  `StateVariableTPTFilter`, `Oversampling`, `SmoothedValue`, `AudioBuffer`);
- it covers VST3, AU, AAX and Standalone from one codebase with mature CMake
  support (`juce_add_plugin`);
- the GUI is native, with no web runtime;
- `pluginval` and the Steinberg validator work with it out of the box.

Trade-off: JUCE is GPLv3 or commercially licensed; this project is GPLv3. The
distortion coefficient tables come from reverse-camel, and the 11 additional
presets come from CrushClone; both are credited in
[RESEARCH.md](RESEARCH.md).

## 2. Repository layout

```
crush-joints/
├── CMakeLists.txt                  # JUCE CMake build
├── LICENSE                         # GPLv3
├── README.md                       # quick start
├── docs/
│   ├── RESEARCH.md                 # background, manual and sources
│   ├── MEASUREMENTS.md             # measured behaviour of the original (ground truth)
│   ├── ARCHITECTURE.md             # this file
│   ├── STATUS.md                   # current state, tests, validation, gaps
│   └── ROADMAP.md                  # versions, milestones and backlog
├── tools/analysis/                 # black-box harness for the original plugin
├── Tests/
│   ├── DSPTests.cpp                # offline DSP tests
│   └── ProcessorTests.cpp          # processor, presets and state tests
└── Source/
    ├── PluginProcessor.h/.cpp      # APVTS, presets, signal chain, plugin entry
    ├── PluginEditor.h/.cpp         # native JUCE editor
    ├── GUI/
    │   ├── CrushJointsLookAndFeel.h/.cpp  # dark blue / yellow theme
    │   ├── ChainStrip.h/.cpp              # draggable stage-order strip
    │   ├── KnobSlider.h                   # rotary slider with right-click menu
    │   ├── LevelMeter.h/.cpp              # input/output peak meters
    │   ├── PresetSelector.h               # preset combo with the cascading menu
    │   ├── PresetBrowser.h/.cpp           # preset dropdown: banks, search, favourites
    │   └── LockButton.h/.cpp              # padlock button for randomize locks
    ├── DSP/
    │   ├── Distortion.h/.cpp       # Tube + Mech waveshapers
    │   ├── LadderFilter.h/.cpp     # 2-pole resonant low-pass (historical name)
    │   ├── Compressor.h/.cpp       # measured one-knob compressor + Phat
    │   ├── Oversampler.h/.cpp      # 4x wrapper, not in the current path
    │   └── Master.h/.cpp           # mix, volume, hard clip
    └── Common/
        ├── CamelCrusherCoeffs.h/.cpp  # 101-entry distortion tables (reverse-camel)
        ├── ChainOrder.h               # stage enum, default order and encoding
        ├── CutoffCurve.h/.cpp         # original cutoff knob curve
        └── Presets.h/.cpp             # factory, CrushClone and user presets
```

The harness in `tools/analysis/` is not part of the plugin build. The original
plugin is not in the repository.

## 3. Build system

- `cmake_minimum_required(VERSION 3.22)`; C++17.
- JUCE is not fetched automatically. `JUCE_ROOT` must point at a JUCE checkout
  (tested with JUCE 9.0.4).
- `juce_add_plugin(CrushJoints …)` produces **VST3**, **AU** and **Standalone**
  on macOS. There is no CLAP, LV2 or AAX target.
- Plugin metadata: plug-in code `CJTS`, manufacturer name `rurouni flojo`,
  4-character manufacturer code `Rflo` (AU requires at least one uppercase),
  VST3 category `Fx` / subcategory `Filter`. The AU is a music effect
  (`aumf`) because MIDI input is enabled for MIDI Learn. The project version is
  `0.9.0` while the v1.0 checklist is incomplete.
- Compile definitions: `JUCE_WEB_BROWSER=0`, `JUCE_USE_CURL=0`,
  `JUCE_STRICT_MODE=1`, `JUCE_VST3_CAN_REPLACE_VST2=0`. The plugin accepts MIDI
  input for controller learn (`NEEDS_MIDI_INPUT TRUE`).
- Recommended JUCE config, LTO and warning flags are enabled.

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release -DJUCE_ROOT=/path/to/JUCE
cmake --build build --config Release -j8
```

Artefacts:

```
build/CrushJoints_artefacts/Release/
├── AU/CrushJoints.component
├── VST3/CrushJoints.vst3
└── Standalone/CrushJoints.app

build/CrushJointsTests_artefacts/Release/CrushJointsTests
build/CrushJointsProcessorTests_artefacts/Release/CrushJointsProcessorTests
```

The test targets are disabled with `-DCRUSHJOINTS_BUILD_TESTS=OFF`. The offline
renderer used by `tools/analysis/compare_clone.py` and
`tools/analysis/benchmark_cpu.py` is built only with
`-DCRUSHJOINTS_BUILD_TOOLS=ON`.

### Continuous integration

`.github/workflows/ci.yml` runs on every pull request and push to `main` or
`research`. The macOS arm64 job builds Release, runs both test suites, `auval`
and pluginval strictness 5. Windows x64 and Linux x64 build the VST3, run both
test suites and pluginval; those jobs run on pushes to `main` and manual
dispatches rather than every PR, so a second platform cannot block unrelated
work. A docs job checks relative Markdown links with `tools/ci/check_docs.py`.

`.github/workflows/release.yml` runs on `v*` tags and manual dispatches. It
checks the tag against the CMake version, builds macOS universal (arm64 +
x86_64), Windows x64 and Linux x64, runs tests and pluginval (strictness 5 and
10), and attaches the packages to the GitHub release. The macOS package contains
the VST3 and AU; the Windows and Linux packages contain the VST3 and are marked
as built/pluginval-tested but not tested on real hardware or in a DAW.

CI fetches JUCE at a pinned tag. The Standalone is built but not packaged.

## 4. Signal chain

Supported main bus layouts:

| Input | Output | Behaviour |
|-------|--------|-----------|
| Stereo | Stereo | Primary path |
| Mono | Mono | Single-channel processing |
| Mono | Stereo | Mono input duplicated before the dry capture and DSP chain; centred output |

Stereo input with mono output is rejected.

```
Audio In
  → [reorderable: Mech, Filter, Tube, Compressor]
  → Master (mix + volume + hard clip)
  → Audio Out
```

The default order is the measured original chain:

```
Mech → Filter → Tube → Compressor
```

Users can reorder the four effect stages with the CHAIN strip; Master is always
last. The order is stored per preset and per A/B snapshot.

`CrushJointsAudioProcessor::processBlock`:

1. Activates `ScopedNoDenormals`.
2. If Master is off, handles MIDI learn/mapped controllers, updates the meters
   and returns immediately: trim, effects, volume and clipping are bypassed.
3. Applies the global Input gain (both the wet chain and the dry side of Mix).
4. Handles incoming MIDI CCs: learns a mapping when armed, otherwise applies the
   mapped CC to its parameter through an async update on the message thread.
5. Reads the APVTS parameters and pushes them into the DSP objects.
6. If Mix is below 100 %, copies the post-input-gain signal into a pre-allocated
   dry buffer.
7. Walks the stored chain order and calls `distortion.processMech`,
   `filter.processBlock`, `distortion.processTube` or
   `compressor.processBlock` for each stage.
8. If Gain Match is on, compares the input RMS with the mixed dry/wet RMS and
   applies a slow correction to both branches before Master. Master Volume is
   ignored while Gain Match is on.
9. Calls `master.processBlock` for Mix, Volume (unless Gain Match is on), the
   ±0.9999 clip and NaN/Inf sanitation.

The order and the module behaviour are measured; see
[MEASUREMENTS.md](MEASUREMENTS.md) §7. `tube_on` bypasses both distortion
stages; the filter and compressor have their own switches. There is no
oversampling in the path (matching the original); the `Oversampler` wrapper is
unused.

## 5. Parameters

Fourteen APVTS parameters, created in the processor constructor and bound by ID
in the editor.

| Parameter | ID | Type | Range | Default |
|-----------|----|------|-------|---------|
| Tube | `tube` | float | 0.0–1.0 | 0.0 |
| Mech | `mech` | float | 0.0–1.0 | 0.0 |
| Distortion on | `tube_on` | choice (Off/On) | — | true |
| Cutoff | `cutoff` | float Hz, original knob curve | 80–16000 | 16000 |
| Resonance | `res` | float | 0.0–1.0 | 0.0 |
| Filter on | `lpf_on` | choice (Off/On) | — | false |
| Amount | `amount` | float | 0.0–1.0 | 0.0 |
| Phat | `phat` | choice (Off/On) | — | false |
| Compressor on | `comp_on` | choice (Off/On) | — | true |
| Volume | `volume` | float dB | −60–+12 | 0.0 |
| Mix | `mix` | float | 0.0–1.0 | 1.0 |
| Master on | `master_on` | choice (Off/On) | — | true |
| Input | `input_trim` | float dB | −24–+24 | 0.0 |
| Gain Match | `gain_match` | choice (Off/On) | — | false |

Notes:

- The original volume is −∞…0 dB with `gain = knob^2.737`. The −60…+12 dB range
  is a deliberate deviation, kept for the CrushClone presets that use positive
  gain; the gain law and its 10 ms knob-domain ramp are the measured ones. See
  [STATUS.md](STATUS.md).
- `cutoff` stores Hz, but its `NormalisableRange` uses the measured knob curve
  (`CutoffCurve`), so the knob, host automation and preset conversion share one
  law.
- The six switches are two-choice parameters (`Off`/`On`), not
  `AudioParameterBool`. This keeps their stored value discrete (0/1) when a host
  sends an arbitrary normalised value, which pluginval and DAW automation
  expect.
- A/B comparison is a processor-level pair of snapshots of all 14 normalised
  values. Switching captures the current parameters and applies the other
  snapshot through `setValueNotifyingHost`, so the host sees the change. DSP
  classes hold no A/B state.
- Right-clicking a knob opens a menu with Linear/Circular drag mode and MIDI
  Learn/clear actions. The drag mode applies to all knobs and is stored in the
  plugin state.
- The CHAIN strip above the modules shows the four effect stages in processing
  order and Master pinned last. Drag a chip to reorder; double-click resets the
  original order.

## 6. Presets, programs and state

- `Common/Presets.cpp` defines 32 factory patches: Default, 11 CrushClone and
  20 Legacy/Original.
- User presets are XML in
  `~/Library/Application Support/CrushJoints/Presets.xml` on macOS
  (`userApplicationDataDirectory`, so the same code works elsewhere).
- Program indices: Default `0`, CrushClone `1–11`, Legacy/Original `12–31`,
  user presets from `32` in insertion order. The host program API exposes only
  the 32 factory presets. The editor uses the combined factory + user list via
  `getNumUiPrograms()`, `getCurrentUiProgram()` and `selectProgram()`. It puts
  Default at the top outside the groups, then displays Legacy/Original,
  CrushClone and User, mapping combo IDs back to combined indices.
- `saveUserPreset(name)` captures the 12 values and appends or overwrites a user
  preset with the same name (case-insensitive); it returns the combined index or
  −1. Renaming is available through the host API.
- `deleteUserPreset(index)` only accepts user presets; deleting the active
  program falls back to the previous one.
- Factory presets cannot be renamed or deleted.
- Favourites are preset names stored as `FAVOURITE` elements in the same
  library file and written under the same lock (`setFavourite`,
  `getFavouriteIndices`). Names are unique across the bank, so one name list
  covers factory and user presets; favourites of missing presets are dropped on
  load, renames carry them over and deletes remove them.
- `exportUserPresets(file)` writes the user presets without favourites;
  `importUserPresets(file)` reads a library file without the factory-name
  filter and appends its presets, giving clashing names a numbered suffix and
  skipping presets that already exist with identical settings.

### Program API

- `getNumPrograms()`, `getCurrentProgram()`, `setCurrentProgram(index)` and
  `getProgramName(index)` expose the **factory bank only**. The host program
  list therefore has a stable 32 entries; adding or deleting user presets does
  not change its step count or decode.
- `setCurrentProgram(index)` applies a factory preset, updates the active A/B
  slot, calls `updateHostDisplay()` and broadcasts a change.
- `getNumUiPrograms()`, `getCurrentUiProgram()` and `selectProgram(index)` are
  editor-only and use the combined factory + user list.
- `currentProgram` stores the combined editor index. `hostProgram` stores the
  last factory index shown to the host; it is preserved when a user preset is
  selected, so the hosted Program value and the plugin state agree.
- `getProgramName(index)` returns the name for a combined index; the host only
  asks for factory indices.
- `changeProgramName(index, newName)` still renames user presets by combined
  index; the host never sees those indices.

### State

`getStateInformation`/`setStateInformation` serialise the APVTS tree plus:

- `currentProgram` (editor combined index),
- `hostProgram` (last factory index exposed to the host),
- `knobDragMode`,
- `yoloRandomize`,
- `uiStyle`,
- a `CHAIN` child tree with the current stage order,
- a versioned `AB` child tree with parameter-ID-keyed snapshots, their stage
  orders and the active slot (positional v1/v2 states are migrated),
- a `LOCKS` child tree with the seven randomize lock flags,
- a versioned `MIDI` child tree with the CC number assigned to each parameter
  by ID.

On restore the stored parameter values are authoritative. `currentProgram` is
clamped to the combined editor list if the user bank changed; `hostProgram` is
clamped to the stable factory bank. Legacy state without an
`AB` child initialises both slots from the restored parameters; missing lock
flags default to unlocked.

## 7. Editor

Native JUCE components with an 860×440 design resolution, scaled as one
`AffineTransform` from 80 % to 150 %.

### Layout and skins

- Header: wordmark, A/B label and slots, copy, Patch label, preset combo,
  Save/Delete, Style and Randomize. The preset combo (`PresetSelector`) keeps a
  flat item list for its label and arrow keys, but opening it shows
  `PresetBrowser` in a `PresetBrowserPopup`: a transparent layer over the
  scaled content component that closes on a click outside. The browser only
  displays the entries the editor gives it and reports choices, favourite
  toggles and Import/Export through callbacks; the editor refreshes it on
  every processor change. Other popup menus (knob and Randomize right-click)
  are drawn by `CrushJointsLookAndFeel` in the active skin.
- Chain strip with draggable Mech/Filter/Tube/Compressor chips, a fixed Master
  chip and a “drag to reorder” hint.
- Six columns: Gain, Distortion, Filter, Compressor, Master and Levels. Every
  module has a 40 px foot strip; the Levels column has the segmented meters.
- Small-knob centres align with the large Input and Amount centres. Match and
  every module On switch share the compressor On row; Phat sits one row below
  it.
- Footer readout: preset/MIDI-learn message on the left, a short status tag
  (`Ready`, `Learn`, `YOLO`, `Clip`) on the right.
- Two skins ship: **risograph** (off-white paper, ink structure, orange state,
  hard shadows, title chips, tick rulers) and **duotone** (cream paper, indigo
  structure, coral state, soft shadows, halftone grain, activity
  illustrations). The Style button swaps `UiTokens`; geometry is fixed, so
  switching only repaints and never reflows.
- The skin is an editor preference stored as `uiStyle` in the state root. It is
  not a parameter and has no AU/VST3 parameter identity.
- `CrushJointsLookAndFeel` owns the token set and draws the knobs, buttons,
  toggles, combo, module frames and value boxes. Components read shared token
  colour IDs; components that draw directly use `UiTokens` from the look and
  feel.

### Controls and state

- Knobs use `RotaryHorizontalVerticalDrag` without a built-in text box; each
  knob has an uppercase label, a padlock and a separate value label. The value
  label is updated from `Slider::onValueChange`, so host automation and presets
  stay in sync. Clicking a value box opens a text editor for typing a value;
  double-click resets to the parameter default, and the right-click menu also
  provides Type value…, Linear/Circular drag and MIDI Learn.
- On/off and Phat are `AnimatedToggleButton`s drawn as two-position switches;
  the knob slides between positions at 60 Hz. Gain Match uses a label-first
  variant.
- Switching a module off dims its knobs, labels, values, locks and foot strip
  and draws a hatch (risograph) or halftone wash (duotone) over the panel; the
  On switch stays bright. Master off dims all modules. A locked parameter is
  dimmed and its padlock is filled, but remains adjustable.
- MIDI Learn draws a pulsing accent ring around the armed knob and shows
  `MIDI learn: move a CC` in the footer. The learned CC is confirmed in the
  footer.
- YOLO Randomize is drawn as a hazard-striped button and reported as `YOLO` in
  the footer status.
- Meters are segmented vertical peak meters with peak hold and a latched clip
  indicator; the top segments turn the semantic clip colour, the live dB number
  sits at the bottom, and clicking the meter clears both clip indicators.
- The duotone foot strips show live module activity: an input scope, the
  Tube/Mech transfer curve, the cutoff/resonance response, compressor gain
  reduction and output density. The distortion strip draws both drive
  contributions at once: Tube adds a high-frequency ripple to the transfer
  curve, while Mech draws a progressively harder dashed curve. Master dot
  brightness is scaled by Mix. The processor publishes a lock-free input-scope
  ring, compressor reduction and the existing meter peaks; the editor’s 30 Hz
  timer advances a phase and repaints only those strips. The risograph strips
  are static tick rulers.
- Every interactive control is in an explicit tab order, gets a visible focus
  ring, and has an accessibility title/description. The custom level meters
  expose a progress-bar value; the chain strip exposes its order and supports
  keyboard reordering (left/right select, up/down move).
- All controls use `SliderAttachment`/`ButtonAttachment`, so changes are
  reflected immediately and are host-automation safe.
- Randomize changes only continuous parameters, skips switches and respects
  locks. By default it uses safe ranges and joint limits; right-clicking the
  button (or Shift+Space) opens the YOLO option, which restores the original
  full-range behaviour. The mode is stored with the plugin state.
- The editor listens to processor broadcasts, so host program changes and
  saved/deleted presets refresh the combo and the skin.

## 8. DSP modules

Each DSP class follows the same pattern:

- `prepareToPlay(sampleRate, samplesPerBlock, numChannels)` configures state;
- `processBlock(AudioBuffer<float>&)` is the audio hook;
- setters clamp and store parameters.

`Distortion` looks up the 101-entry tables with linear interpolation, so
automation is smooth while integer knob positions match the measured curves.
`Compressor` contains the measured model. `Master` applies the dry/wet blend, the measured
volume law with 10 ms knob-domain ramps, the ±0.9999 clip and NaN/Inf
sanitation.

### Tests

`Tests/DSPTests.cpp` (`CrushJointsTests`) covers the coefficient anchors, the
waveshapers against an independent reference and against recorded original
output, the cutoff curve, the filter against the analytic biquad, the compressor
against recorded original behaviour (static curve, dynamics, stereo link,
bypass, switch-on), master clipping/bypass/mix/smoothing and the preset
bank including the legacy conversion.

`Tests/ProcessorTests.cpp` (`CrushJointsProcessorTests`) covers A/B switching
and copying, bus layouts, programs, state round-trip, user presets, randomize
locks, the signal-chain order, meters, gain staging, MIDI learn mapping/state,
the knob drag mode and custom stage orders.

```sh
./build/CrushJointsTests_artefacts/Release/CrushJointsTests
./build/CrushJointsProcessorTests_artefacts/Release/CrushJointsProcessorTests
```

`CRUSHJOINTS_RENDER_UI=1` renders 80 %, 100 % and 150 % editor snapshots to
`/tmp/crush-editor-*.png`, including a 2× whole-UI snapshot used for
`docs/images/editor.png`. Detailed results and known gaps are in
[STATUS.md](STATUS.md).

## 9. Plugin entry point

`Source/PluginProcessor.cpp` defines:

```cpp
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new CrushJointsAudioProcessor();
}
```
