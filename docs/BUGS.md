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

None of these block v2. The roadmap lists them under "After v2" or in the backlog.

| ID | Severity | Problem |
|----|----------|---------|
| N7 | Minor | A 5 kHz sine through full Mech and Tube aliases at −17 dB, like the original. Optional oversampling is a possible later feature |
| N12 | Open question | Logic may not list an `aumf` AU with the normal audio effects *(not tested, no Logic here)* |
| N29 | Minor | No undo for Randomize, preset loading and chain reset |
| N37 | Habit | Editor and processor are about 1,600 lines each |
| h4 | Habit | Hand-maintained parallel lists, see below |
| h6 | Habit | Some fonts and paths are still created while drawing. The large areas are cached and an idle editor does not draw |

### h4. Hand-maintained parallel lists in the preset loader/writer

`loadUserPresets` and `writeUserPresets` spell out the same ~17 attributes
independently; a field added to one side only will silently default on reload. Consider
one table-driven list. The same applies to the parameter ID strings, which are repeated
as literals across processor, editor and presets (the new `kCurrentParameterIds`/
`kPreBoomParameterIds` tables in `PluginProcessor.cpp` are a first step) — shared
`constexpr` ID constants would remove the typo/drift risk, and the C-style parameter
casts could become static_casts with a null-check assert.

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

### Fixed on `fix/v2-finish` (December 2026)

| ID | Problem | Now |
|----|---------|-----|
| N1 | Input above about +9 dB drove the curves past their turning point: quieter, then inverted | The boost rounds off towards 0 dBFS before the effects; the IN meter reads after the Input gain |
| N2, N3, N9 | Old filter and compressor state after Master off/on, a host reset or host bypass; host bypass muted the right channel on mono-to-stereo tracks | A 5 ms fade; the effects keep running unheard while bypassed, and a host reset clears them. Host bypass uses the same path as Master off |
| N4, m11, m12 | Gain Match depended on the buffer size, could add 60 dB and stepped; Input stepped | Fixed 50 ms window, capped at +24 dB, both ramp |
| N5 | Tail length 0 | 0.25 s |
| N6 | CrushClone presets 7 to 10 dB louder than the Legacy ones | Lower Volume in nine presets |
| N8, N10, N11 | No minimum macOS, ignored category options, a space in the bundle ID | macOS 11, `VST3_CATEGORIES`, `com.rurouniflojo.crushjoints` |
| N13, m19 | Mapped CCs used an async updater on the audio thread and were not followed offline; channel mode messages could be learned | Applied in the audio block; the host is told from a timer; CC 120–127 are ignored |
| N14, N15 | Constant repaints of large areas | An idle editor does not repaint; background and panels are cached |
| N16, N18, N23 | Value boxes misread `1,5k`, `1.5`, `50%`, wrote rounded values back and stayed editable with the Volume knob disabled | Fixed, shared rules in `ValueText.h` |
| N17 | Tooltips never appeared | They do |
| N19, N21, N22 | Locked knobs looked disabled, pale text, cut OUT label | Fixed |
| N20 | A/B forgot the preset name; no mark for edits | Each slot keeps its preset; a dot marks an edited one |
| N24 | Factory presets switched Gain Match off | Factory presets leave Input and Gain Match alone |
| N25, N32 | Window size forgotten; content off centre | Saved with the project; centred |
| N26, N27, N28, N31 | Invisible resonance, wrong search colours, first chip always active, mixed wording | Fixed |
| N30 | MIDI Learn on knobs only | Also on switches |
| N33 | Clicks took Space and the arrow keys from the host | Clicks leave the keyboard to the host; Tab still works |
| N35, N36 | No CI for `feature/**`; no first-start help | Added |
| N38 | No tests for value entry, idle repaints and bypass | Added |
| m13 | Non-parameter edits did not mark the project as changed | They do |
| m14, m15, m22 | Presets deleted and restored by index, silent overwrite, deleting changed the sound | By name, with a question before overwriting; the sound stays |
| m16, m17, m18 | Oversized blocks allocated; one NaN silenced the filter; NaN in saved A/B slots | Chunked, input cleaned, NaN dropped |
| m20 | Presets and A/B applied value by value without gestures | One change for the audio thread, complete gestures |
| m21 | Tube, Mech and chain order changed in steps | They ramp |
| h1 | Volume exponent and clip ceiling written down twice | Constants in `Master.h` |
| h2 | `Oversampler` compiled but unused | Not in the build; the file stays for later |
| h5 | Personal JUCE path in `CMakeLists.txt` | `JUCE_ROOT` or a nearby `JUCE` folder |

Found by Flojo in Reaper on 23 December 2026:

| Problem | Now |
|---------|-----|
| Loudness spike when Master goes back on while Gain Match reduces the level (made worse by the clean restart for N2) | The effects and Gain Match keep running unheard while bypassed; Gain Match also starts without a spike after a reset |
| The old number showed behind the typed one, and typed text was white | Only the typed text is shown, in the ink colour |
| Three meter boxes turned red on clipping | Only the top one does |
| MIDI Learn waited without a word when no MIDI reached the track | The footer says so after three seconds |

### Fixed earlier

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
