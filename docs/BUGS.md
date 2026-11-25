# Bugs and Flaws

A review of the `v2` branch (commit `a36d9c1`), recorded on 2026-11-19. The review went
through the branch history (60 commits) and audited the final state of `Source/`, `Tests/`
and the build/CI files. Every finding was verified against the code and, where JUCE
behaviour matters, against the JUCE 9.0.4 sources on disk. Suspected findings that could
not be confirmed were not recorded; several suspects were checked and cleared (see
"Verified clean" at the end).

Status re-checked on `v2` (after the two-skin styling rewrite, 2026-11-22): both offline
test suites pass, and the fixed items below are verified absent from the code. This file
now tracks only what is still open.

Note on Boom: the review's central incidents (M1, M2) were caused by inserting the Boom
parameter mid-list. Boom has since been removed entirely (`dbab914`); the findings below
describe the historical layouts, and the state migration now covers three eras
(ID-keyed current, 13-entry Boom-era positional, 12-entry pre-Boom positional).

Severity classes:

- **Major** — will misbehave or destroy user data in a real host/session.
- **Minor** — a defect with a concrete but narrower failure scenario.
- **Habit** — a maintainability issue (duplication, dead code, drift risk), not a runtime bug.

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

## Open

Found by a read-only hardening review of `v2` (commit `7e9f6dd`) on 2026-11-25. Each item
was verified against the code and, where JUCE behaviour matters, the JUCE 9.0.4 sources.
Not yet built or reproduced in a test.

### Major

#### M6. Mix ramp breaks at 100 % wet (clicks)

`PluginProcessor.cpp` (`needsDrySignal = mix < 0.999f`) and `Master.cpp` (no-dry branch).
When the Mix target reaches ≥ 0.999 the processor skips the dry copy and Master's
`smoothedMix` is never advanced. A jump from e.g. 30 % to 100 % (preset, A/B, Randomize,
automation step, fast drag) switches instantly instead of ramping over 10 ms, and the
smoother keeps its stale value, so the next move below 100 % starts from it and clicks
again. Fix: keep the dry path while `mix < 0.999 || master.isMixSmoothing()` (or always
capture dry); Gain Match's mixed-RMS estimate should use the same smoothed mix.

#### M7. User preset library can lose data

`Presets.cpp` (`saveUserPreset`, `deleteUserPreset`, `renameUserPreset`, `loadUserPresets`).

- Every plugin instance loads its own copy of the library at construction and writes its
  in-memory list on save. Instance B saving after instance A erases A's preset. Two
  processes writing at once also share the same `.tmp` sibling.
- A file refused on load (newer version, > 2 MB, DOCTYPE, parse error) leaves the list
  empty; the next save overwrites the whole file. M5/m8 protect reading, not writing.

Fix: re-read the file under a `juce::InterProcessLock` before every read-modify-write;
refuse to write (or keep a `.bak`) when the file exists but did not load.

### Minor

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

---

## Habits

### h1. Measured constants duplicated across files (drift risk)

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

### h2. Dead code shipped in the plugin target

- `Source/DSP/Oversampler.cpp/.h` is compiled into the plugin but never used (no
  oversampling in the signal path). Its comment also says "factor 2 => 4x oversampling" —
  a JUCE factor of 2 is 2×.
- `Master::processBlock`'s master-off branch is unreachable from the plugin (the
  processor bypasses before ever calling `master.processBlock`), and its comment
  ("output the untouched input") does not match what it copies (the post-trim,
  post-gain-match dry buffer).
Delete, or wire up, whichever is intended.

### h4. Hand-maintained parallel lists in the preset loader/writer

`loadUserPresets` and `writeUserPresets` spell out the same ~17 attributes
independently; a field added to one side only will silently default on reload. Consider
one table-driven list. The same applies to the parameter ID strings, which are repeated
as literals across processor, editor and presets (the new `kCurrentParameterIds`/
`kPreBoomParameterIds` tables in `PluginProcessor.cpp` are a first step) — shared
`constexpr` ID constants would remove the typo/drift risk, and the C-style parameter
casts could become static_casts with a null-check assert.

### h5. Hardcoded machine-specific path

`CMakeLists.txt` defaults `JUCE_ROOT` to `/Volumes/WDB/user/flo/JUCE` — a
machine-specific path baked into the repo. Harmless because it is a cache default that
CI overrides, but it surprises other checkouts; consider requiring `-DJUCE_ROOT` or an
environment variable.

### h6. Allocations and duplicated math in `paint()`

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
4. **Mix sweep continuity (M6).** No test moves Mix 0.3 → 1.0 → 0.5 and checks the output
   ramps without a step.
5. **Two preset-library instances (M7).** No test saves from two `Presets` objects on the
   same file, or saves over a file that was refused on load.

---

## Verified clean

Areas that were examined and found clean, for the record:

- **Processor audio path.** `processBlock` touches only atomics and pre-allocated
  buffers; parameter reads use the atomic `get()`; MIDI learn is relayed to the message
  thread via `AsyncUpdater`; the A/B lock is never taken on the audio thread; `dryBuffer`
  is sized in `prepareToPlay`.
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
  destruction order, destructor cleanup, change-guarded repaints, layout arithmetic,
  focus order and keyboard handling all verified.
- **Historic fix commits.** `24e06dd` (no host notification from `setStateInformation`),
  `6b1efcc` (switches as two-choice parameters) and `832afea` (chain persistence) do
  what they say and introduced no regressions in the areas scanned.
- **Gain-staging rework (`8fef4ad`).** The raw-input Gain Match target, the
  hold-through-silence behaviour and the −60 dB volume floor are consistent across the
  parameter layout, `Master`, the preset loader and the docs, and are covered by the
  updated `testGainStaging` cases.
