# Bugs and Flaws

Known problems and the record of fixed ones. The plan for the open items is in
[ROADMAP.md](ROADMAP.md).

Findings come from three reviews: `v2` at `a36d9c1` (19 November 2026), `v2` at `7e9f6dd`
(25 November 2026) and `feature/preset-browser` at `b905857` (23 December 2026, the
N numbers).

Severity: **Major** misbehaves or destroys data in a real session, **Medium** and
**Minor** have a narrower failure case, **Habit** is a maintenance issue.

---

## Open

### From the review of December 2026

A review of `feature/preset-browser` (`b905857`). Each item was measured or checked in
the code; items marked *(read)* were found by reading only.

| ID | Severity | Problem |
|----|----------|---------|
| N1 | Major | Input above about +9 dB drives Tube and the compressor past the turning point of their curves: the signal gets quieter, then inverts. The curves are faithful, but the original has no Input knob. The IN meter reads before the knob and shows nothing |
| N2 | Major | Master off/on keeps the old filter and compressor state: a burst at −1.5 dBFS on silent input |
| N3 | Medium | `AudioProcessor::reset()` is not overridden, with the same result after a host reset |
| N4 | Major | Gain Match measures once per host buffer: −1.97 dB at 32 samples, −0.57 dB at 512 for the same 50 Hz sine |
| N5 | Minor | Tail length is reported as 0; the filter can ring for about 190 ms |
| N6 | Minor | CrushClone presets are 7 to 10 dB louder than the Legacy ones |
| N7 | Minor | A 5 kHz sine through full Mech and Tube aliases at −17 dB. Oversampling was left out on purpose |
| N8 | Major | No macOS deployment target, so a build only runs on the system version it was built on or newer |
| N9 | Major | Host bypass on a mono-to-stereo track mutes the right channel, and stops MIDI Learn |
| N10 | Medium | `VST3_CATEGORY`, `VST3_SUBCATEGORY` and `AU_MAIN_COMPONENT_CLASS_NAME` are not JUCE options and are ignored |
| N11 | Medium | The generated bundle ID contains a space |
| N12 | Open question | Logic may not list an `aumf` AU with the normal audio effects *(read)* |
| N13 | Medium | `triggerAsyncUpdate()` on the audio thread for mapped CCs; it can block |
| N14 | Major | The editor repaints large areas 30 times per second when nothing changes, far more with locked knobs |
| N15 | Minor | A full redraw takes about 45 ms at 2× |
| N16 | Medium | Value entry misreads `1,5k` (1 kHz), `1.5` (80 Hz) and `50%` (1.00) |
| N17 | Major | No `TooltipWindow`, so no tooltip ever appears |
| N18 | Major | Opening a value box and leaving it writes the rounded value back |
| N19 | Medium | Locked knobs look disabled and the padlock looks open |
| N20 | Medium | A/B does not remember the preset name; no mark for edited presets |
| N21 | Medium | Status and secondary text is small and pale (contrast 1.6 to 3.4) |
| N22 | Minor | The OUT label is cut to "OU" |
| N23 | Minor | The Volume value box stays editable while Gain Match disables the knob |
| N24 | Minor | Factory presets switch Gain Match off, so they cannot be compared at one level |
| N25 | Minor | The window size is not remembered |
| N26 | Minor | The duotone filter graph clips at 0 dB, so resonance is invisible |
| N27 | Minor | The browser's search field keeps the risograph colours in duotone |
| N28 | Minor | The first chain chip always looks active |
| N29 | Minor | No undo for Randomize, preset loading and chain reset |
| N30 | Minor | MIDI Learn is offered on knobs only |
| N31 | Minor | Mixed wording (PATCH/preset, Randomize/Randomise), no dB units |
| N32 | Minor | Content is off centre when the host ignores the aspect ratio |
| N33 | Minor | Meters take the keyboard focus and Space; the closed browser leaves the arrow keys on the preset box *(read)* |
| N35 | Minor | CI does not run on `feature/**` |
| N36 | Minor | README lacks macOS security help and the minimum system |
| N37 | Habit | Editor and processor are about 1,600 lines each |
| N38 | Habit | No tests for value entry, idle repaints and bypass |

### From the review of 25 November 2026

#### m11. Gain Match can boost up to +60 dB

`PluginProcessor.cpp` (`jlimit(0.001f, 1000.0f, inputRms / mixedRms)`). A narrow filter on
bright material can push noise/rumble to full scale. Cap the boost (e.g. +24 dB).

#### m12. Input trim and Gain Match gain step per block (zipper noise)

`buffer.applyGain(...)` uses one constant gain per block for Input (±24 dB) and for
`gainMatchCurrent`. Use a `SmoothedValue` or `applyGainRamp(previous, current)`.

#### m13. Non-parameter edits do not mark the host project dirty

No call to `updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true))`. Chain
order, locks, MIDI mappings, A/B, knob mode, skin and YOLO changes may be lost on close.
Separately, `selectProgram`/`saveUserPreset`/`deleteUserPreset` call `updateHostDisplay()`
with the default flags (parameter info + latency changed), which makes hosts rescan;
send `withProgramChanged(true)` only.

#### m14. Delete dialog deletes by stale index

`PluginEditor.cpp` (`showDeletePresetDialog`) captures the program index when the dialog
opens. A host program change or state load while it is open shifts the index. Capture
the name and resolve it on confirm.

#### m15. Editor preset restored by index; Save overwrites silently

`getStateInformation` stores `currentProgram` as a combined index. On another machine or
after the library changes, the session shows the wrong user preset name; the Save dialog
suggests that name and `Presets::saveUserPreset` overwrites a same-name preset without
confirmation. Store and restore by name; confirm overwrites.

#### m16. Larger-than-prepared blocks allocate on the audio thread

`dryBuffer.makeCopyOf(buffer, true)` is guarded only by a `jassert`. If a host sends more
samples than `prepareToPlay` announced, it reallocates in `processBlock`. Process in
chunks of the prepared size or allocate generously.

#### m17. One NaN/Inf permanently silences the filter

`LadderFilter.cpp` keeps NaN in `ic1eq`/`ic2eq`; Master sanitises it to silence until the
filter is toggled. Sanitise the input or check the state per block.

#### m18. Restored A/B values are not checked for NaN

`setStateInformation` reads `a_*`/`b_*` without `isfinite`, and `jlimit` passes NaN, so
`applyParameterSnapshot` can push NaN into a parameter from a corrupt session.

#### m19. MIDI Learn robustness

- Learns any CC on any channel, including channel-mode messages (120–127) and transport
  reset CCs some hosts send.
- `mapMidiCC` runs as several separate atomic writes on the audio thread while the message
  thread clears/arms mappings; use compare-exchange on `midiLearnTarget`.
- Mapped values go through `AsyncUpdater`: not sample-accurate, and not followed in an
  offline bounce.

#### m20. Preset/A/B apply is not atomic and has no gestures

`applyPreset`/`applyParameterSnapshot` write 14 parameters one by one, so a block can run
with half the new values (e.g. high drive with the old volume). These writes and
Randomize's skip begin/end gestures, so hosts in touch/latch may not record them.

#### m21. Unsmoothed changes

Tube/Mech coefficients change once per block (`Distortion.cpp`); chain reorder switches
instantly (`processBlock` stage loop). May match the original; a short crossfade would
remove the clicks.

#### m22. Deleting the selected preset loads the previous one

`deleteUserPreset` applies the fallback preset, replacing the current sound as a side
effect. Consider keeping the parameters and only moving the selection.

### Maintenance

#### h1. Measured constants duplicated across files (drift risk)

The measured ground-truth constants exist in several places that must stay in sync:

- `0.9999` limiter ceiling: `Master.cpp` (`kLimiterCeiling`) and a bare literal in the
  processor's output clip check.
- `0.010f` smoothing time: `LadderFilter.cpp`, `Master.cpp`, `Compressor.cpp`
  (`kAmountSmoothingSeconds`).
- `2.737` volume law exponent: `Master.cpp` and `Presets.cpp` (`kExponent`).
- Volume range `[-60, +12]` and input trim range `[-24, +24]`: parameter layout,
  preset loader, `legacyVolumeToDb` and `Master::setVolume`.

`CutoffCurve::kMinHz/kMaxHz` shows the right pattern — one named constant shared by all
consumers. Give the other measured constants the same treatment (e.g. a shared
`MeasuredConstants.h` or constants in `CamelCrusherCoeffs.h`). This grew when the volume
range moved to −60 dB (`8fef4ad`): four sites now carry the new value.

#### h2. Dead code shipped in the plugin target

- `Source/DSP/Oversampler.cpp/.h` is compiled into the plugin but never used (no
  oversampling in the signal path). Its comment also says "factor 2 => 4x oversampling" —
  a JUCE factor of 2 is 2×.
- `Master::processBlock`'s master-off branch is unreachable from the plugin (the
  processor bypasses before ever calling `master.processBlock`), and its comment
  ("output the untouched input") does not match what it copies (the post-trim,
  post-gain-match dry buffer).
Delete, or wire up, whichever is intended.

#### h4. Hand-maintained parallel lists in the preset loader/writer

`loadUserPresets` and `writeUserPresets` spell out the same ~17 attributes
independently; a field added to one side only will silently default on reload. Consider
one table-driven list. The same applies to the parameter ID strings, which are repeated
as literals across processor, editor and presets (the new `kCurrentParameterIds`/
`kPreBoomParameterIds` tables in `PluginProcessor.cpp` are a first step) — shared
`constexpr` ID constants would remove the typo/drift risk, and the C-style parameter
casts could become static_casts with a null-check assert.

#### h5. Hardcoded machine-specific path

`CMakeLists.txt` defaults `JUCE_ROOT` to `/Volumes/WDB/user/flo/JUCE` — a
machine-specific path baked into the repo. Harmless because it is a cache default that
CI overrides, but it surprises other checkouts; consider requiring `-DJUCE_ROOT` or an
environment variable.

#### h6. Allocations and duplicated math in `paint()`

`LevelMeter::paint` re-implements the dB mapping of `getNormalisedLevel()`/
`getLevelText()` instead of calling them — and the dB readout added in `8fef4ad` is a
third copy of the same mapping. The paint paths also construct `ColourGradient`/`juce::Font`
objects per repaint (meters, chain strip chips, editor background). The duotone
`ModuleFoot` paints add several `juce::Path` objects per 30 Hz frame, and the new skin
code constructs fonts per paint. Not observable today, but the drawn bar, the readout
and the screen-reader value can drift apart if one copy of the mapping changes, and the
allocations add up under animation. Have `paint()` call the accessors and hoist the
reusable objects/paths.

---

## Test coverage gaps

Remaining gaps, after the additions in `f3c1b2f` and `670ded7`:

1. **Hosted-AU parameter-order regression test.** The version hints are unit-tested
   (`testParameterVersionHints`), but nothing pins the hosted AU order itself: a test
   should reproduce JUCE's `generateAUParameterID` hash + version-hint sort and compare
   against a frozen list. This matters again after the Boom removal (`dbab914`): the
   hint-1 group keeps its internal hash order, but the real hosted order has not been
   verified in an AU host since the parameter set changed — do that once (Logic)
   before the next parameter is added.
2. **Legacy state without an `AB` child.** The pre-Boom and Boom-era positional states
   are covered by fixtures; the oldest fallback — a state with no `AB` child at all —
   is still never executed by any test.
3. **Preset/program activity while audio is being processed.** No test runs program
   changes, preset saves or A/B switches against a running `processBlock`.

---

## Fixed (for reference)

- **M1** — positional A/B snapshot corruption on pre/post-Boom states: fixed by
  parameter-ID-keyed, versioned `AB`/`MIDI` state with positional migration. The
  fixtures cover the 12-entry pre-Boom and the 13-entry Boom-era layouts (the Boom-era
  Boom slot is dropped, not shifted) (`670ded7`, adapted in `dbab914`).
- **M2** — AU parameter order: all parameters now carry version hints (legacy = 1,
  Input/Gain Match = 2) (`670ded7`; the Boom parameter was removed later in `dbab914`).
- **M3** — user presets were removed from the host program list. The host now sees
  only the stable 32 factory programs; the editor keeps a combined factory + user
  list, and the plugin state preserves both the editor index and the last factory
  index shown to the host. This removes the program-count-dependent decode that
  could apply a different preset when the user bank changed.
- **M4** — safe preset-library write (memory buffer, `.tmp` sibling, size check, single
  replace) (`f3c1b2f`).
- **M5** — `nan`/`inf` rejected with finite fallback; file-size cap; DTD/DOCTYPE files
  rejected; unknown format versions refused (`f3c1b2f`).
- **M6** — the Mix ramp into and out of fully wet: the processor keeps the dry
  signal while Master's mix smoother is still ramping (`Master::needsDryBuffer`), and
  the smoother advances in fully wet blocks so it never resumes from a stale value.
  Covered by `testMixRampContinuity`.
- **M7** — preset library data loss: every save, delete and rename re-reads the file
  under a `juce::InterProcessLock` and resolves the target by name, so instances no
  longer erase each other's presets; a library written by a newer version is never
  overwritten; an unreadable library is moved to `Presets.unreadable.xml` before the
  write. Opening the editor re-reads the library, and the current user preset follows
  its name. Covered by `testPresetLibrarySharing` and `testSharedPresetLibrary`.
- **m1** — MIDI learn/mapped CCs are handled before the Master-off bypass, so a mapped
  CC can turn the plugin back on (`670ded7`).
- **m2** — MIDI Learn is cancelled when the editor closes, the learned CC is reported,
  and the armed hint survives unrelated change broadcasts (`670ded7`, `8fef4ad`).
- **m3** — all three async/modal callbacks (knob menu, save dialog, delete dialog) use
  `SafePointer` (`f3c1b2f`, `670ded7`).
- **m4** — `currentProgram` and `knobDragMode` are atomics (`f3c1b2f`, `670ded7`).
- **m5** — `setStateInformation` rejects a foreign state root tag (`f3c1b2f`).
- **m6** — user presets live in `~/Library/Application Support/CrushJoints/` with a
  one-time copy from the old location (`f3c1b2f`).
- **m7** — user presets can no longer shadow factory names (save, load, rename)
  (`f3c1b2f`).
- **m8** — the written `version` attribute is read; newer files are refused (`f3c1b2f`).
- **m9** — preset containers are guarded by a `CriticalSection` (`f3c1b2f`).
- **m10** — mouse-driven chain reordering updates the accessibility description
  (`670ded7`).
- **h3** — Boom comments refreshed (`670ded7`).
- **h2 (partial)** — `LevelMeter`’s unused horizontal branch was removed in the
  skin rewrite; the Oversampler and Master-off branch remain.
- **h5 (partial)** — the chain strip derives its chip count from `kNumStages`
  (`670ded7`).
- **Test gaps 1 and 4** — malformed/untrusted preset tests and invalid program index
  tests exist (`f3c1b2f`); cross-version state fixtures for both migration eras exist
  (`670ded7`).
- **Process note** — CI triggers on `v2` and `fix/**` pushes (`f3c1b2f`).

---

## Verified clean

Areas that were examined and found clean, for the record:

- **Processor audio path.** `processBlock` touches only atomics and pre-allocated
  buffers; parameter reads use the atomic `get()`; the A/B lock is never taken on the
  audio thread. (The MIDI relay was listed here by mistake, see N13.)
- **`applyPreset` host notification.** `*param = value` uses
  `AudioParameterFloat/Choice::operator=`, which calls `setValueNotifyingHost`
  (verified in the JUCE 9.0.4 sources) — presets do notify the host.
- **`ChainOrder.h`.** Correct permutation validation on every write path; encode/decode
  round-trips; decode results re-validated by every consumer.
- **`CutoffCurve`.** Correct at both edges and bijective; the table is the single source
  shared by the parameter range and the loader.
- **`CamelCrusherCoeffs`.** Pinned by an independent reference implementation in
  `DSPTests`.
- **Editor lifetime and layout.** LookAndFeel declaration order, attachment
  destruction order, destructor cleanup, layout arithmetic,
  focus order and keyboard handling all verified. (Repaints were listed here by
  mistake, see N14.)
- **Historic fix commits.** `24e06dd` (no host notification from `setStateInformation`),
  `6b1efcc` (switches as two-choice parameters) and `832afea` (chain persistence) do
  what they say and introduced no regressions in the areas scanned.
- **Gain-staging rework (`8fef4ad`).** The raw-input Gain Match target, the
  hold-through-silence behaviour and the −60 dB volume floor are consistent across the
  parameter layout, `Master`, the preset loader and the docs, and are covered by the
  updated `testGainStaging` cases.
