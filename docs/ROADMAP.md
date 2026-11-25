# Roadmap

Navigation for CrushJoints development. Measured facts about the original live
in [MEASUREMENTS.md](MEASUREMENTS.md), the code design in
[ARCHITECTURE.md](ARCHITECTURE.md), and the current state in
[STATUS.md](STATUS.md).

## Versions

| Version | Status | Summary |
|---------|--------|---------|
| **Version 1** | Core complete; release validation finishing | Faithful CamelCrusher clone plus the workflow needed to use it: full DSP chain, original 20-program bank plus CrushClone presets, user presets, mono/stereo support, A/B and a resizable editor |
| **Version 2** | In progress | Workflow and sound-shaping upgrades: input/output meters, knob modes/MIDI Learn, gain staging, modular effect order, accessibility, final styling, smarter Randomize |
| **Version 3** | Not started | Post-v2 sound-shaping candidates, starting with a dynamic de-mud EQ band |

## Version 1 — faithful clone + modern workflow

### Scope at a glance

- Tube + Mech distortion from the measured coefficient tables.
- 2-pole low-pass filter with the original cutoff curve, between Mech and Tube.
- The original's one-knob compressor and Phat mode (measured model).
- Master mix, volume, full bypass and the original ±0.9999 clip.
- Default preset plus the original 20-program factory bank and 11 CrushClone
  presets, grouped as Legacy/Original, CrushClone and User.
- Disk-backed user presets, real program API, A/B snapshots and state
  persistence.
- Native mono/mono, mono/stereo and stereo/stereo bus layouts.
- Resizable dark blue/yellow editor with labels, locks, readout and
  double-click reset.

### Milestone 1 — Real DSP (completed 2026-10-25)

- [x] Import the 101-entry Tube and Mech coefficient tables and store them in
      `Source/Common/CamelCrusherCoeffs.cpp`.
- [x] Implement the Tube and Mech stages with interpolation between table
      entries (run as Mech → Filter → Tube since Milestone 4c).
- [x] Implement the 2-pole low-pass filter (reworked in Milestone 4c: Q 1–7,
      original cutoff curve).
- [x] Implement the one-knob compressor with Phat (replaced in Milestone 4c by
      the measured model of the original).
- [x] Implement Master volume, dry/wet, full bypass, the ±0.9999 clip and
      NaN/Inf sanitation.
- [x] Add `Tests/DSPTests.cpp`.
- [x] Correct the Telephone preset flags (filter on, compressor off).
- [x] Keep the build warning-free.

Decision: **no oversampling in v1.** It matches the original's aliasing
character and keeps the dry/wet path latency-free. The `Oversampler` wrapper
remains available for a future optional quality mode.

### Milestone 2 — State, presets and automation (completed 2026-10-25)

- [x] Return the real current program from `getCurrentProgram()`.
- [x] Store/restore the program index in the plugin state.
- [x] Implement `changeProgramName()` for user presets.
- [x] Sync the editor's preset box with host-driven program changes.
- [x] Persist A/B slots and the active slot.
- [x] Processor-level A/B comparison with edit capture and slot copying.
- [x] User preset save/overwrite/delete backed by an XML bank in the user
      application data directory.
- [x] Editor controls for A/B, copy, save and delete.
- [x] Processor tests for A/B, programs and state, including a temporary preset
      bank file.

### Milestone 3 — GUI completion (completed)

- [x] Value readout showing the preset name, then the dragged parameter value.
- [x] CamelCrusher-inspired dark blue + yellow theme.
- [x] Visible labels for every parameter knob.
- [x] Double-click reset to each parameter's default.
- [x] Per-parameter padlock buttons that exclude a value from Randomize.
- [x] Randomize skips on/off and Phat switches and respects locks.
- [x] Lock flags persisted in plugin state.
- [x] Resizable/scalable layout from 80 % to 150 % with a fixed aspect ratio.
- [x] Module containers dim when bypassed; Master off dims all modules.
- [x] Visual snapshots at multiple sizes via `CRUSHJOINTS_RENDER_UI=1`.

The remaining GUI work moved to [Version 2](#version-2--gui-and-workflow-upgrades).

### Milestone 4a — Original preset bank and categories (completed)

- [x] Add the original 20-program factory bank, verified value for value against
      the original `CamelCrusherPresetsA.fxb` (2026-10-28).
- [x] Map the legacy normalized cutoff and volume values with the measured knob
      laws; keep tube/mech/res/amount/mix and switches direct.
- [x] Keep the 11 CrushClone presets as a separate group, with Default outside
      the groups at the top.
- [x] Group presets as Legacy/Original, CrushClone and User.
- [x] Saving a user preset adds it to the User group; deleting removes it.
- [x] Keep group headings display-only and program indices stable.
- [x] Fix American Crunch / British Clean: both are 100 % wet in the original.
- [x] Tests for all 20 presets, group contents, user save/delete and host
      program names.

### Milestone 4b — Mono/stereo bus compatibility (completed)

- [x] Accept mono → mono, stereo → stereo and mono → stereo (centred output).
- [x] Update `isBusesLayoutSupported` and make `processBlock` channel-count
      aware.
- [x] Make `prepareToPlay`, the dry buffer, filter, compressor and master use
      the negotiated channel count.
- [x] Offline tests for every supported layout, including level preservation and
      stereo independence.
- [x] Verify mono VST3 and AU in Reaper.

### Milestone 4c — Measurement-driven fidelity pass (completed except the filter limiter)

Source of truth: [MEASUREMENTS.md](MEASUREMENTS.md), produced with
[`tools/analysis/`](../tools/analysis/README.md).

- [x] Black-box harness: offline x86_64 VST2 host plus Python scripts.
- [x] Distortion order Mech → Tube, with tests against recorded original output.
- [x] Output clip: hard clip at ±0.9999.
- [x] Cutoff: 80 Hz–16 kHz with the measured curve (`CutoffCurve`); legacy
      preset conversion fixed.
- [x] Volume: the positive range (−60…+12 dB) is kept as a deliberate
      deviation; the 20 factory presets use the measured `knob^2.737` law.
- [x] Filter: linear 2-pole biquad with `Q = 1 + 6·Res`, 10 ms parameter ramps.
- [x] Compressor and Phat: the measured model replaces the earlier design.
- [x] Signal chain order Mech → Filter → Tube → Compressor → Master, with a
      processor test.
- [x] Mix/Volume 10 ms smoothing, linear in the knob value.
- [x] Regression tests against recorded measurements.
- [ ] Filter output limiter of the original (measured, partly identified; see
      [MEASUREMENTS.md](MEASUREMENTS.md) §5).

### Milestone 4 — Validation and release (in progress)

- [x] Extend the test harness: offline render comparison, fuzzing through
      pluginval strictness 10, and `tools/analysis/benchmark_cpu.py`.
- [x] `pluginval` on the VST3 at strictness 5 and 10.
- [x] `pluginval` on the AU at strictness 5 and 10; `auval` passes.
- [x] Manual Reaper pass: parameter automation, factory/user preset switching,
      project reload, A/B slots and master bypass all work.
- [ ] Logic Pro (AU); not installed on the development machine.
- [ ] Verify presets, state and automation in a second DAW.
- [x] Add GitHub Actions CI: macOS on every PR/push (build, tests, `auval`,
      pluginval 5); Windows and Linux VST3 builds on `main` pushes and manual
      runs; release workflow for tags (macOS universal VST3+AU, Windows/Linux
      VST3, pluginval 5/10, packaged downloads).
- [x] Add the GPLv3 `LICENSE`.
- [x] Keep the build warning-free.

### Definition of done for v1.0

- [x] All four DSP modules implemented with documented provenance.
- [x] No pass-through stubs left in the signal chain.
- [x] A/B comparison and a persistent user preset bank.
- [x] Preset, program, A/B and state behaviour covered by offline tests.
- [x] Original 20-program factory bank integrated and verified.
- [x] Preset groups Legacy/Original, CrushClone and User.
- [x] Mono/mono, stereo/stereo and mono/stereo layouts supported, tested and
      verified in Reaper.
- [ ] Presets, state and host automation verified in at least two DAWs.
- [x] `pluginval` strictness 5+ and `auval` pass.
- [x] VST3, AU and Standalone artefacts built from a clean checkout.
- [x] README, docs and LICENSE consistent with the implementation.

## Version 2 — GUI and workflow upgrades

Starts after the v1 release work. Initial scope:

- [x] Input and output peak meters with latched clipping indicators, fed by
      the processor.
- [x] Right-click knob menu with Linear/Circular drag and MIDI Learn.
- [x] Keyboard navigation and accessibility labels.
- [x] Safe Randomize by default: musical ranges and joint limits avoid harsh or
      dangerously loud combinations. Right-clicking Randomize toggles the
      original unconstrained YOLO mode.
- [x] Gain staging: a global input gain and an optional automatic gain match
      (see below).
- [x] Modular effect order: freely reorder Mech, Filter, Tube and Compressor,
      with Master fixed last (see below).
- [x] Overhauled styling: two switchable skins (risograph + duotone), a Style
      button, token-driven colours/geometry and module activity strips.
- [x] Preset browser: a skinned dropdown with banks that cascade, built-in
      search, star favourites and user preset import/export (promoted from the
      backlog; see below).

### Gain staging

Implemented as two independent controls:

1. **Input**: a global pre-chain gain in dB (−24…+24, default 0), saved with
   the preset. It affects both the wet chain and the dry side of Mix, so it is
   useful for pushing Mech/Tube and the compressor while acting as an overall
   input gain.
2. **Gain Match**: measures the **raw input before gain** and the mixed dry/wet
   signal before Master, then applies a stereo-linked correction to both
   branches, capped at ±60 dB. It reduces quickly (20 ms) to catch transients,
   releases slowly (300 ms), and holds its last value through silence. Master
   Volume is ignored while Gain Match is on (the knob is disabled); Mix and the
   ±0.9999 clip still act as usual. The correction is displayed under the MATCH
   switch.

The computed gain is not a parameter and is not stored in presets; only Input
and the Gain Match switch are. The detector is RMS for now; a K-weighted
loudness mode could be a later refinement. Master off bypasses at the start of
the chain, so input gain and match are skipped entirely.

### Modular effect order

Implemented with a **CHAIN strip** above the modules:

- The reorderable stages are **Mech, Filter, Tube and Compressor**; Master is
  fixed last. The default is the measured original order
  **Mech → Filter → Tube → Compressor**.
- Drag a chip to move a stage; double-click the strip to restore the default.
- The order is stored in the `CHAIN` state child, in each A/B snapshot, and in
  presets (user preset XML uses `stage0`…`stage3`; old states and presets fall
  back to the default).
- Processing walks a four-stage order array and calls the existing DSP stage
  functions, so no DSP code was rewritten. Changing the order while audio runs
  can click because the filter and compressor carry state; accepted for v2.
- Tests cover the default chain, a custom chain, invalid orders, state restore,
  A/B slot orders, user-preset XML and the factory default.

### Styling

The editor now ships two skins, chosen with the header's **Style** button and
stored as `uiStyle` in the plugin state (not a parameter):

- **Risograph** — off-white paper, ink structure, orange state colour, hard
  4 px shadows, module title chips and tick-ruler foot strips.
- **Duotone** — cream paper, indigo structure, coral state colour, soft 6 px
  shadows, halftone grain and functional activity strips.

The two skins share one layout to the pixel; switching only changes tokens,
radii, borders and paint, never element positions. The F skin's foot strips
show an input scope, transfer/filter curves, compressor reduction bars and
output density, driven by lock-free processor snapshots at 30 Hz. The
animations are deliberately lightweight (no FFT or OpenGL); if profiling shows
they cost too much they can be reduced to static illustrations without changing
the layout.

### Preset browser

Promoted from the Workflow backlog (search/filter, favourites, import/export):

- **One skinned dropdown.** Clicking the PATCH box opens the preset browser
  instead of a system menu: a search field on top, the banks (Favourites,
  Default, Legacy / Original, CrushClone, User) on the left and the presets of
  the hovered bank on the right, so the banks cascade like submenus. It uses
  the active skin's paper, ink, accent, border and shadow. The box itself keeps
  the flat list, so the arrow keys on a closed box still step through every
  preset.
- **Search.** Typing searches every bank at once. Every word must match the
  preset name, or be a whole word of the bank name ("crunch user"). Up/Down
  and Return pick a result; Left/Right change the bank while the field is
  empty; Escape or a click outside closes it.
- **Favourites.** Every preset row ends in a star that toggles the favourite
  (also Ctrl/Cmd+D); the Favourites bank lists them in the order they were
  added. Favourites are stored by name as `FAVOURITE` elements in the user
  library (`Presets.xml`), so all instances share them under the same
  cross-process lock as the presets; renaming a user preset keeps its
  favourite and deleting it removes it. Older builds ignore the elements, but
  a save from an older build drops them.
- **Import/export.** The browser's Export... button writes the User bank (without
  favourites) as a library file; Import... adds the presets of such a
  file to the User bank. Clashing names get a numbered suffix ("Name (2)"),
  presets already present with identical settings are skipped, and nothing is
  overwritten. `.fxp`/`.fxb` import stays in the Legacy compatibility backlog.

### V2 notes

- Additional features only enter V2 by promoting an item from the backlog.
- MIDI mappings, the knob drag mode, chain order and gain-staging settings
  belong in the plugin state.
- Keyboard focus order, focus rings and accessibility labels are implemented;
  screen-reader testing remains manual.
- The host program list is the stable 32-preset factory bank. User presets are
  editor-only and preserved in the plugin state, so changing the user bank no
  longer changes the host Program parameter's value space.

## Version 3 — planned sound shaping (not started)

Candidate work for after v2. Nothing here is committed until it is promoted
into a version scope with acceptance criteria.

### Dynamic de-mud EQ

A dynamic EQ band in the low-mid region that only ducks when the band gets
busy, instead of applying a permanent static cut. This is not a replacement
for Boom; it is a corrective, programme-dependent stage.

- **Band.** Start with one stereo-linked bell centred in the muddy low-mid
  range (roughly 150–500 Hz; the exact centre, width and cut range are to be
  chosen by measurement and listening). A user-facing Frequency control is an
  open question; the first prototype should be a fixed band.
- **Detector and gain.** Band-passed detector, stereo-linked, with a depth
  limit and threshold. The detector should follow both level and how
  concentrated the energy is in the band, so broadband bass does not trigger
  an unnecessary cut.
- **Compressor coupling.** The depth should scale with the compressor Amount,
  and Phat mode may use a faster/peakier detector or a different threshold.
  The exact mapping is deliberately undecided until the prototype is measured.
- **Placement.** Initial candidate is after the compressor and before Master.
  Whether this becomes a new reorderable CHAIN stage or stays fixed is an open
  design decision because it affects state, A/B snapshots, presets and the
  editor.
- **Ballistics.** Attack and release may be fixed, exposed, or programme-
  dependent in an opto-style release. Do not expose them as parameters until
  the tuning build shows which controls actually need user adjustment.
- **Tuning build.** Before the production UI, build a diagnostic version that
  exposes the detector level, current band reduction in dB, threshold and the
  effective attack/release state. Show the reduction in the editor and emit it
  from the offline renderer (`tools/analysis/`) so settings can be judged on
  real material. The production UI may keep only a reduction meter.
- **Acceptance criteria.** No clicks or zipper noise on fast gain changes;
  stable with silence and stereo material; clean bypass; saved in state,
  presets and A/B; covered by static and dynamic reduction tests; measured
  before/after on the analysis corpus; CPU cost recorded.

## Guiding principles

1. **Sound first.** A faithful DSP chain is the point of the project. GUI polish
   and format coverage come after the audio is right.
2. **Verify against the original.** Measure it with `tools/analysis/` and record
   the results in [MEASUREMENTS.md](MEASUREMENTS.md). Reverse-camel's tables and
   CrushClone's presets are secondary sources; measurements win.
3. **Keep the plugin shippable at every step.** Do not break the working
   VST3/AU/Standalone build while adding features.
4. **Document deviations.** If the clone intentionally differs from the original
   (for example the −60…+12 dB master range), record it in
   [STATUS.md](STATUS.md) and in the code.

## Idea backlog

Unscheduled ideas; none are commitments. To schedule one, move it into the
Version 1, 2 or 3 scope above and add acceptance criteria.

### GUI

- Real-time parameter visualisation.
- Compact/expanded modular views.
- Colour coding for active modules.
- Parameter linking (for example Tube/Mech blend).
- Improved MIDI mapping.

### DSP

- Extra distortion flavours.
- EQ module (graphic or parametric).
- Delay/reverb.
- LFO modulation.
- Monophonic mode.
- Stereo widening.

#### Multiband processing (potential, large)

A Saturn-style split where each frequency band has its own full effect chain is
not a v2-sized change. It needs a crossover (Linkwitz-Riley or similar), one
independent stateful chain per band, per-band parameters and preset/state/A-B
formats, a band editor UI, and careful CPU/latency/phase work. Register it as a
potential future feature; start with a design spike or prototype outside the
main plugin before scheduling it. A smaller first step could be a fixed two-band
split with only drive/amount per band, but that is a different product decision.

### Legacy compatibility

- Original parameter order/IDs and legacy chunk import/export.
- Same-identity VST2 session recall: the original is `CamelCrusher` with unique
  ID `CaCr`, 17 parameters (12 used, 5 reserved), 20 programs and program
  chunks; the AU is `aumf` / `CaCr` / `CamA`. This is a larger, separate
  compatibility project.
- Original UI geometry/assets for pixel-exact styling (v2; artwork and
  trademark review required).

### Workflow

- Preset comparison (search/filter, favourites and XML import/export shipped
  in v2).
- Session management and auto-save.
- Preset import/export as `.FXP`/`.FXB` or JSON.

### Technical

- CLAP support (for example via `clap-juce-extensions`).
- Deeper VST3 validation.
- Audio-buffer and SIMD optimisation.
- User themes/skins.
- OSC or web-based control surface.

### Accessibility and integration

- Keyboard shortcuts.
- Touch/tablet support.
- Localisation.
- Global settings panel.
- DAW-specific compatibility work.

### Performance

- Variable/quality-selectable oversampling.
- CPU usage indicator.
- SIMD paths for the waveshapers.
- Memory-efficient preset handling.
