# Implementation status

Last updated: **2026-12-23** (`fix/v2-finish`).

A factual snapshot of the repository: build, tests, validation, known gaps and
deliberate deviations. How the code is organised is in
[ARCHITECTURE.md](ARCHITECTURE.md); measured behaviour of the original is in
[MEASUREMENTS.md](MEASUREMENTS.md); planned work is in
[ROADMAP.md](ROADMAP.md).

## 1. Verified environment

| Item | Value |
|------|-------|
| OS | macOS 26 (arm64) |
| Compiler | AppleClang 21.0.0 |
| CMake | 4.4.4 |
| JUCE | 9.0.4, local checkout (not vendored) |
| Build type | Release |
| Plugin version | 0.9.0; the number for the v2 release is not set yet |

A clean build succeeds with no warnings from project sources and produces:

```
build/CrushJoints_artefacts/Release/
├── AU/CrushJoints.component
├── VST3/CrushJoints.vst3
└── Standalone/CrushJoints.app

build/CrushJointsTests_artefacts/Release/CrushJointsTests
build/CrushJointsProcessorTests_artefacts/Release/CrushJointsProcessorTests
```

## 2. Status by area

| Area | Status | Notes |
|------|--------|-------|
| CMake build | ✅ working | VST3, AU and Standalone on macOS; warning-free |
| Offline DSP tests | ✅ passing | `CrushJointsTests` |
| Processor tests | ✅ passing | `CrushJointsProcessorTests` |
| Plugin entry point | ✅ working | `createPluginFilter()` present |
| Processor/buses/state | ✅ working | stereo, mono/mono and mono/stereo; APVTS XML plus program, A/B and locks |
| Parameter set | ✅ working | 14 parameters, editor attachments bound |
| Distortion DSP | ✅ implemented | measured 101-entry Tube/Mech tables, Mech → Filter → Tube, 10 ms ramps |
| Filter DSP | ✅ implemented | 2-pole low-pass, Q = 1 + 6·Res, original cutoff curve, 10 ms ramps; the original's output limiter is missing |
| Compressor DSP | ✅ implemented | measured model; Phat = instant detector |
| Master DSP | ✅ implemented | mix, volume, ±0.9999 clip, 10 ms ramps, NaN/Inf cleanup; bypass with a 5 ms fade and a clean restart |
| Input and Gain Match | ✅ implemented | the Input boost cannot fold the signal over; Gain Match works the same at every buffer size, up to +24 dB |
| Oversampling | ⚠️ not included | deliberate: matches the original, keeps the dry/wet path latency-free |
| Factory presets | ✅ working | Default + 20 Legacy/Original + 11 CrushClone, grouped |
| User presets | ✅ working | save, overwrite, delete, favourites, import/export; XML in user app data |
| Program API | ✅ working | factory-only host program list; combined factory + user list in the editor; host current program follows the last factory preset when a user preset is active |
| A/B comparison | ✅ working | processor snapshots with their preset name; A/B and copy in the editor |
| Editor | ✅ working | two skins, preset browser, value entry, locks, resizing with a saved size, meters, knob modes, MIDI Learn on knobs and switches, safe Randomize with YOLO mode, chain strip, activity strips, tooltips, keyboard access. A full screen-reader pass is still open |
| Host validation | ✅ Reaper + validators | see below. Logic is not installed |

## 3. Tests and validation

Both suites pass:

```
$ ./build/CrushJointsTests_artefacts/Release/CrushJointsTests
All DSP tests passed.
$ ./build/CrushJointsProcessorTests_artefacts/Release/CrushJointsProcessorTests
All processor tests passed.
```

`CrushJointsTests` covers the distortion tables and recorded original output,
the cutoff curve, the filter against the analytic biquad, the compressor against
recorded original behaviour (static curve, dynamics, stereo link, bypass,
switch-on), master clipping/bypass/mix/smoothing and the preset bank
including the legacy conversion. `CrushJointsProcessorTests` covers A/B
switching and copying, bus layouts, programs, state round-trip, user presets,
randomize locks plus the safe and YOLO ranges, the signal-chain order, the
input/output meters with clip indicators, gain staging, MIDI Learn, the knob
drag mode, custom stage orders, bypass and reset, equal output at different
block sizes, the Input limit, preset selection by name, value entry, and the
editor (no repaints while idle, saved size, centring).

### Validation results

| Check | Result |
|-------|--------|
| Clean CMake configure/build | ✅ macOS arm64, no source warnings |
| `auval` | ✅ `AU VALIDATION SUCCEEDED` |
| pluginval 2.0.0-beta3, VST3 and AU, strictness 10 | ✅ (see warning note) |
| Reaper 7.86, scripted (VST3) | ✅ load, parameters, Cutoff automation, project save and reload, editor window |
| Reaper offline renders | ✅ identical at 64, 512 and 2048 samples without automation; identical after a reload; bypass and Master off return the input unchanged |
| Preset browser and value entry in Reaper | ✅ tried by hand on 23 December 2026 |
| MIDI Learn in Reaper | ✅ scripted: a controller on the plugin's own track and one sent from a second track. By hand it did not work on 23 December 2026, probably because no MIDI reached the track; to be tried again |
| Master off and on with Gain Match in Reaper | ✅ scripted render without a loudness spike |
| Logic Pro, AU | ⬜ not installed on the development machine |
| Windows/Linux | 🟡 CI jobs build and run pluginval; not tested on real hardware |

With automation, renders differ slightly between buffer sizes: parameters are read
once per block, so a larger block follows a moving curve in larger steps.

The `auval` and AU pluginval runs used a copy of the build with its own name and
code, so the installed plugin was not replaced.

CPU load of the whole processor (Apple M4, stereo, all modules, Mix and Gain Match
on): 0.08 to 0.12 % of one core at 48 kHz and 0.16 to 0.19 % at 96 kHz, for blocks
of 32 to 1024 samples. Latency is zero.

pluginval's AU validation logs `Current program is -1` as a warning. The value
comes from the host-side AU wrapper reading `kAudioUnitProperty_PresentPreset`;
JUCE's AU client only sets that property after a program change, so the warning
appears for JUCE AUs in general. The test passes.

Commands used (macOS):

```sh
# Install the AU for auval / host visibility
cp -R build/CrushJoints_artefacts/Release/AU/CrushJoints.component \
      ~/Library/Audio/Plug-Ins/Components/

auval -v aumf CJTS Rflo

pluginval validate --strictness-level 5 \
          build/CrushJoints_artefacts/Release/VST3/CrushJoints.vst3
pluginval validate --strictness-level 10 \
          build/CrushJoints_artefacts/Release/VST3/CrushJoints.vst3
pluginval validate --strictness-level 10 \
          build/CrushJoints_artefacts/Release/AU/CrushJoints.component
```

## 4. Known gaps and deviations

Ordered roughly by impact. "Measured" items come from
[MEASUREMENTS.md](MEASUREMENTS.md).

0. **Filter output limiter is missing.** The original limits the filter output
   at about ±1.0: gain falls as `1/envelope` once an envelope attacking at
   113.3 per second passes 1.0, then recovers very slowly. It fits DC steps
   exactly but is only partly identified for sines and noise (a sine settles at
   1.027 where the model gives 1.000; noise peaks of 2.2 pass where the model
   limits to 1.4). It matters for hot, resonant settings, where random A/B tests
   differ by up to about −7 dB RMS; most settings agree to better than −45 dB.
   See [MEASUREMENTS.md](MEASUREMENTS.md) §5.
1. **One DAW only.** Reaper on macOS is the test platform for v2. Logic may not
   list the AU with the normal audio effects because it takes MIDI
   ([BUGS.md](BUGS.md), N12). A second DAW comes after v2.
2. **No oversampling.** This matches the original and keeps the dry/wet path
   latency-free, but high Mech settings can alias like the original. The
   `Oversampler` wrapper stays in the repository, outside the build, for a
   possible optional mode after v2.
3. **Input gain (deliberate).** The original has no Input knob, and its curves
   turn around above 0 dBFS: more level gets quieter, then inverted. The Input
   boost therefore rounds off towards 0 dBFS before the effects. Signals that
   are already hotter without the boost behave like the original.
4. **Randomize is safe by default.** The default ranges and joint limits
   deliberately avoid extreme settings; right-click the Randomize button to
   enable YOLO mode with the original unconstrained behaviour.
5. **Master volume range is wider than the original (deliberate).** The plugin
   keeps −60…+12 dB; the original is −∞…0 dB with `gain = knob^2.737`. The 20
   factory presets are converted with that law and stay inside the range. Mix
   and Volume use the original's 10 ms knob-domain ramps.
6. **Compressor and filter are measured models.** They match the original to
   better than −65 dB on test signals. The remaining differences are the filter
   limiter (item 0), the exact filter state when switched on, and the Amount-fade
   shape when the compressor is switched on (within a few percent).
7. **Format coverage.** Only VST3, AU and Standalone are built; there is no
   CLAP, LV2 or AAX target.
8. **CrushClone presets are quieter than in CrushClone (deliberate).** Nine of
   them have a lower Volume, so they sit near the Legacy bank.
9. **User presets are a single XML bank.** There is no sorting and no
   `.fxp`/`.fxb` import. An unreadable library is moved aside, and the factory
   bank stays available.
10. **Preset conversion uses measured laws.** The 20 raw values match the
    original `.fxb`; cutoff uses the original knob curve and volume the measured
    `knob^2.737` law. Factory and user presets load correctly in Reaper.
11. **Program indices changed with Milestone 4a.** Default is 0, CrushClone
    1–11, Legacy/Original 12–31 and User starts at 32. States saved before this
    change keep their parameter values but may show a different program name.
12. **Mono/stereo verification.** Mono/mono, mono/stereo and stereo/stereo pass
    offline tests and were verified in Reaper; Logic remains optional for the
    broader host matrix.
13. **Cutoff parameter range changed.** `cutoff` is now 80 Hz–16 kHz with the
    original knob curve (it was 20 Hz–20 kHz with a skew). Saved states keep
    their Hz value, clamped to the new range, so the knob position changes.
14. **AU type changed to `aumf`.** MIDI Learn requires MIDI input, so JUCE
    exposes the AU as a music effect (`aumf CJTS Rflo`) instead of an effect
    (`aufx`). Sessions saved against the earlier `aufx` identity will not find
    the new build.

## 5. Reproducing the build and tests

```sh
rm -rf build
cmake -B build -DCMAKE_BUILD_TYPE=Release -DJUCE_ROOT=/path/to/JUCE  # optional, see README
cmake --build build --config Release -j8
./build/CrushJointsTests_artefacts/Release/CrushJointsTests
./build/CrushJointsProcessorTests_artefacts/Release/CrushJointsProcessorTests
```

`build/`, `.idea/` and `.DS_Store` are gitignored. The black-box harness is in
[`tools/analysis/`](../tools/analysis/README.md).
