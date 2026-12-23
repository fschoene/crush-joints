# Architecture

How CrushJoints is built today. Measured behaviour of the original is in
[MEASUREMENTS.md](MEASUREMENTS.md); current state, gaps and validation in
[STATUS.md](STATUS.md); planned work in [ROADMAP.md](ROADMAP.md).

## 1. Framework choice

JUCE (C++17) was chosen over NIH-plug, iPlug2 and DPF because:

- it provides the audio building blocks the project needs (`SmoothedValue`,
  `AudioBuffer`, parameters and state);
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
│   ├── BUGS.md                     # known and fixed problems
│   └── ROADMAP.md                  # versions, milestones and backlog
├── tools/analysis/                 # black-box harness for the original plugin
├── Tests/
│   ├── DSPTests.cpp                # offline DSP tests
│   └── ProcessorTests.cpp          # processor, presets and state tests
└── Source/
    ├── PluginProcessor.h/.cpp      # APVTS, presets, signal chain, plugin entry
    ├── PluginEditor.h/.cpp         # native JUCE editor
    ├── GUI/
    │   ├── CrushJointsLookAndFeel.h/.cpp  # draws both skins
    │   ├── ChainStrip.h/.cpp              # draggable stage-order strip
    │   ├── KnobSlider.h                   # rotary slider with right-click menu
    │   ├── LevelMeter.h/.cpp              # input/output peak meters
    │   ├── PresetSelector.h               # preset combo that opens the browser
    │   ├── PresetBrowser.h/.cpp           # preset dropdown: banks, search, favourites
    │   └── LockButton.h/.cpp              # padlock button for randomize locks
    ├── DSP/
    │   ├── Distortion.h/.cpp       # Tube + Mech waveshapers
    │   ├── LadderFilter.h/.cpp     # 2-pole resonant low-pass (historical name)
    │   ├── Compressor.h/.cpp       # measured one-knob compressor + Phat
    │   ├── Oversampler.h/.cpp      # not in the build, kept for later
    │   └── Master.h/.cpp           # mix, volume, hard clip
    └── Common/
        ├── CamelCrusherCoeffs.h/.cpp  # 101-entry distortion tables (reverse-camel)
        ├── ChainOrder.h               # stage enum, default order and encoding
        ├── CutoffCurve.h/.cpp         # original cutoff knob curve
        ├── Presets.h/.cpp             # factory, CrushClone and user presets
        └── ValueText.h                # reads typed values
```

The harness in `tools/analysis/` is not part of the plugin build. The original
plugin is not in the repository.

## 3. Build system

- `cmake_minimum_required(VERSION 3.22)`; C++17.
- JUCE is not fetched automatically. `JUCE_ROOT` (CMake or environment variable)
  points at a JUCE checkout; without it, a `JUCE` folder next to or one level
  above the repository is used (tested with JUCE 9.0.4).
- The minimum system is macOS 11 (`CMAKE_OSX_DEPLOYMENT_TARGET`).
- `juce_add_plugin(CrushJoints …)` produces **VST3**, **AU** and **Standalone**
  on macOS. There is no CLAP, LV2 or AAX target.
- Plugin metadata: plug-in code `CJTS`, manufacturer name `rurouni flojo`,
  4-character manufacturer code `Rflo` (AU requires at least one uppercase),
  bundle ID `com.rurouniflojo.crushjoints`, VST3 categories
  `Fx`, `Distortion`, `Dynamics` and `Filter`. The AU is a music effect
  (`aumf`) because MIDI input is enabled for MIDI Learn. The project version is
  `0.9.0` until the v2 release sets a new one.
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

`.github/workflows/ci.yml` runs on every pull request and on pushes to `main`,
`research`, `v2`, `fix/**` and `feature/**`. The macOS arm64 job builds Release, runs both test suites, `auval`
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
  → Input gain (its boost rounds off towards 0 dBFS)
  → [reorderable: Mech, Filter, Tube, Compressor]
  → Gain Match (optional)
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

1. Copies a mono input to both channels of a stereo output.
2. Handles MIDI CCs, also while bypassed: learns a mapping when armed, otherwise
   uses the mapped value from this block on. Nothing on the audio thread waits or
   posts messages; a 30 Hz timer passes the change on to the parameter and the
   host. In an offline render the parameter is set directly. CC 120–127 are ignored.
3. Reads all parameters once per block. A preset or A/B switch arrives as one
   change.
4. Bypass (Master off or the host's bypass) fades over 5 ms to the untouched input.
   The effects keep running unheard while bypassed, so Gain Match, the filter and
   the compressor are up to date when it is switched back on.
5. Works in chunks no larger than the prepared buffers. Broken samples (NaN, Inf)
   are removed at the input.
6. Applies the Input gain with a 10 ms ramp, to the wet and the dry side. On the wet
   side the boost rounds off from 0.7 towards 0 dBFS, because the original's curves
   turn around above it. The IN meter reads the level after the gain and before
   this limit.
7. Runs the stages in the stored order. An order change fades out and in over 5 ms.
8. If Gain Match is on, compares the raw input with the mixed signal over a 50 ms
   window, updated every 32 samples whatever the buffer size. The correction ramps
   and stays between −60 and +24 dB. Right after a reset it looks 32 samples ahead
   and follows at once, so playback does not start with a spike. Master Volume is
   ignored while it is on.
9. `master.processBlock` applies Mix, Volume, the ±0.9999 clip and NaN/Inf cleanup.

`reset()` clears all of this state, and the reported tail is 0.25 s for the filter.

The order and the module behaviour are measured; see
[MEASUREMENTS.md](MEASUREMENTS.md) §7. `tube_on` bypasses both distortion
stages; the filter and compressor have their own switches. There is no
oversampling, which matches the original.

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
  values, each with its preset name and stage order. Switching captures the
  current parameters and applies the other snapshot through `setValueNotifyingHost`, so the host sees the change. DSP
  classes hold no A/B state.
- Right-clicking a knob opens a menu with Linear/Circular drag mode and MIDI
  Learn/clear actions; switches offer MIDI Learn. The drag mode applies to all knobs and is stored in the
  plugin state.
- The CHAIN strip above the modules shows the four effect stages in processing
  order and Master pinned last. Drag a chip to reorder: it follows the mouse and the others
  make room, and the sound changes on release. Double-click resets the original order.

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
- `saveUserPreset(name)` captures the current values and appends or overwrites a user
  preset with the same name (case-insensitive); it returns the combined index or
  −1. Renaming is available through the host API.
- `deleteUserPreset(index)` only accepts user presets; deleting the active
  one keeps the current sound.
- Factory presets leave Input and Gain Match as they are, so they can be compared at
  one level. User presets store both.
- The preset box shows a dot when the settings differ from the loaded preset.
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

- `presetName` (the selected preset) and `currentProgram` (its index, for older
  versions),
- `editorWidth`,
- `hostProgram` (last factory index exposed to the host),
- `knobDragMode`,
- `yoloRandomize`,
- `uiStyle`,
- a `CHAIN` child tree with the current stage order,
- a versioned `AB` child tree with parameter-ID-keyed snapshots, their stage
  orders, preset names and the active slot (positional v1/v2 states are migrated),
- a `LOCKS` child tree with the seven randomize lock flags,
- a versioned `MIDI` child tree with the CC number assigned to each parameter
  by ID.

On restore the stored parameter values are authoritative. The
selected preset is found by its name; if it is missing, no other preset takes its
place. `hostProgram` is clamped to the stable factory bank. Changes that are not
parameters tell the host that the project has changed. Legacy state without an
`AB` child initialises both slots from the restored parameters; missing lock
flags default to unlocked.

## 7. Editor

Native JUCE components with an 860×440 design resolution, scaled as one
`AffineTransform` from 80 % to 150 %. The size is saved with the project, and the
content stays centred when the host ignores the aspect ratio.

### Layout and skins

- Header: wordmark, A/B label and slots, copy, Preset label, preset combo,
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

- Knobs use the Linear or Circular drag style without a built-in text box; each
  knob has an uppercase label, a padlock and a separate value label. The value
  label is updated from `Slider::onValueChange`, so host automation and presets
  stay in sync. Clicking a value box opens a text editor for typing a value
  (`1,5k`, `1.5` and `50%` work; a value that was only looked at stays exact);
  double-click resets to the parameter default, and the right-click menu also
  provides Type value…, Linear/Circular drag and MIDI Learn.
- On/off and Phat are `AnimatedToggleButton`s drawn as two-position switches;
  the knob slides between positions at 60 Hz. Gain Match uses a label-first
  variant.
- Switching a module off dims its knobs, labels, values, locks and foot strip
  and draws a hatch (risograph) or halftone wash (duotone) over the panel; the
  On switch stays bright. Master off dims all modules. A locked parameter
  keeps its look and shows a closed padlock.
- MIDI Learn draws a pulsing accent ring around the armed control and shows
  `MIDI learn: move a controller` in the footer. After three seconds it says
  whether no MIDI arrives at all or only messages other than controllers. The learned CC is confirmed in the
  footer.
- YOLO Randomize is drawn as a hazard-striped button and reported as `YOLO` in
  the footer status.
- Meters are segmented vertical peak meters with peak hold and a latched clip
  indicator; the top segment turns the semantic clip colour, the live dB number
  sits at the bottom, and clicking the meter clears both clip indicators.
- The duotone foot strips show live module activity: an input scope, the
  Tube/Mech transfer curve, the cutoff/resonance response, compressor gain
  reduction and output density. The distortion strip draws the real curves:
  Mech dashed, Mech and Tube together solid. Master dot
  brightness is scaled by Mix. The processor publishes a lock-free input-scope
  ring, compressor reduction and the existing meter peaks; the editor’s 30 Hz
  timer repaints a strip only when its content has changed. Background and panels are
  cached images, so an idle editor does not draw at all. The risograph strips
  are static tick rulers.
- Every interactive control is in an explicit tab order, gets a visible focus
  ring when reached with Tab (a click leaves the keyboard to the host), and has an accessibility title/description. The custom level meters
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
Tube and Mech changes ramp over 10 ms.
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
locks, the signal-chain order, meters, gain staging, MIDI Learn, the knob drag
mode, custom stage orders, bypass and reset, different block sizes, the Input
limit, value entry and the editor.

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
