---
name: CrushJoints Project Guide
description: Project-specific invariants and workflow for the CrushJoints JUCE plugin repository. Use whenever working in this repo — touching parameters, presets, state, A/B slots, chain order, DSP modules, the editor, CI, or releases. Covers the build/test/validate loop and the breaking-change rules (positional A/B indexes, AU version hints, host program list, preset file format, measured constants). Load before adding, reordering or renaming parameters, before changing the preset file format, and before claiming work is done.
---

# CrushJoints — project invariants and workflow

CrushJoints is a JUCE 8/9 audio plugin (VST3/AU/Standalone, CMake) approximating the
original CamelCrusher. Development happens on the `v2` branch; docs live in `docs/`.

## Ground truth

- `docs/MEASUREMENTS.md` is the authority for all DSP behaviour. The measured constants
  (`2.737` volume law, `±0.9999` limiter, `0.010 s` smoothing, the compressor parabola
  table, the cutoff curve) are ground truth, not taste. They currently exist in more
  than one file — if you change one, change every copy (see `docs/BUGS.md` h1) or
  centralise it first.
- `docs/STATUS.md` records validation results; update it when behaviour changes.
- `docs/BUGS.md` lists known unfixed defects — check it before touching the areas it
  describes, and update it when you fix one.

## Breaking-change rules

These invariants span files and history; each one has already produced a real bug once
(`docs/BUGS.md`). Read before structural changes:

1. **Parameter list order is load-bearing.** A/B snapshots are serialised positionally
   (`"a0".."a14"` in `getStateInformation`/`setStateInformation`). Adding, removing or
   reordering parameters without migrating the `AB` child scrambles restored slots
   (BUGS.md M1). Any parameter change needs a version marker on the `AB`/`MIDI`
   children plus a migration, or ID-keyed entries.
2. **AU parameter order depends on version hints.** Parameters are constructed with
   bare string IDs, so every hint is 0 and the hosted AU order is hash order. A newly
   added parameter must get a version hint higher than every existing hint, or AU
   projects automate the wrong parameters (BUGS.md M2). Pin the hosted order with a
   regression test.
3. **The host program list includes user presets** (`getNumPrograms` = factory +
   user). This is a deliberate, test-pinned design with a known flaw when the library
   changes between save and restore (BUGS.md M3). Do not "fix" it silently; it is a
   product decision recorded in BUGS.md.
4. **Preset file format.** All user presets live in one XML file
   (`Presets.xml`, path in `Presets::getDefaultUserPresetFile`). The loader must stay
   defensive: validate before applying, treat non-finite numbers as invalid (`jlimit`
   passes NaN), cap file size, read the `version` attribute. The write path is not
   crash-safe against short writes (BUGS.md M4) — improve it, do not copy its pattern.
5. **Switches are two-choice parameters, not `AudioParameterBool`** (commit `6b1efcc`)
   — hosts sending arbitrary normalised values stay discrete. Keep `makeOnOff`.
6. **`setStateInformation` must not notify the host** (commit `24e06dd`, pluginval
   race). Editor refresh goes through `sendChangeMessage`, never
   `updateHostDisplay`, from state restore.

## Build, test, validate

```sh
# Configure (JUCE_ROOT defaults to /Volumes/WDB/user/flo/JUCE in CMakeLists.txt)
cmake -B build -DCMAKE_BUILD_TYPE=Release -DJUCE_ROOT=/path/to/JUCE
cmake --build build --config Release -j8

# Offline tests — both must pass
./build/CrushJointsTests_artefacts/Release/CrushJointsTests
./build/CrushJointsProcessorTests_artefacts/Release/CrushJointsProcessorTests
```

Definition of done, in order:

1. Both test binaries pass.
2. Zero compiler warnings in `Source/`, `Tests/`, `tools/analysis/` (CI gates on this).
3. `pluginval --strictness-level 10` passes on the VST3 (the project's own bar; see
   `docs/STATUS.md` for the exact invocations, including AU).
4. If DSP behaviour changed: re-check against `docs/MEASUREMENTS.md`, and use
   `tools/analysis` (built with `-DCRUSHJOINTS_BUILD_TOOLS=ON`, renders via `cjrender`)
   to compare against the recorded original before believing a deviation is intended.

## Workflow notes

- Phase scope and milestone discipline live in `docs/ROADMAP.md`; check the current
  version's scope before inventing scope.
- Architecture (signal chain, parameters, presets, state, editor) is documented in
  `docs/ARCHITECTURE.md` — keep it in sync when you change any of those.
- The filter is not a ladder filter despite the file name; the distortion's `tubeOn`
  flag gates both Tube and Mech (one switch, matching the original). Read the class
  comments before "fixing" names or behaviour.
