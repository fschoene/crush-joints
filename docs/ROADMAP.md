# Roadmap

What is finished, what is left for version 2 and what comes later. Related
documents:

- [STATUS.md](STATUS.md): current state, validation results, deliberate deviations
- [BUGS.md](BUGS.md): known problems, with the IDs used below
- [ARCHITECTURE.md](ARCHITECTURE.md): how the features work
- [MEASUREMENTS.md](MEASUREMENTS.md): measured behaviour of the original

IDs such as N14 or m17 refer to entries in [BUGS.md](BUGS.md). N numbers come
from the code review of December 2026.

## Versions

| Version | Status | Summary |
|---------|--------|---------|
| **Version 1** | Complete, released together with v2 | Faithful CamelCrusher clone: DSP chain, original 20-program bank, CrushClone presets, user presets, mono/stereo, A/B, resizable editor |
| **Version 2** | Complete except for a try of MIDI Learn with a real controller | Meters, gain staging, reorderable chain, MIDI Learn, two skins, safe Randomize, accessibility, preset browser |
| **After v2** | Planned | Checks and decisions that need other hosts or more measurements |
| **Version 3** | Not started | New sound shaping, starting with a dynamic de-mud EQ |

## Version 1 — faithful clone (complete)

- [x] Tube and Mech from the measured coefficient tables.
- [x] 2-pole low-pass with the original cutoff curve and Q range.
- [x] The measured one-knob compressor and Phat mode.
- [x] Mix, volume law, bypass and the ±0.9999 clip.
- [x] Original 20-program bank, 11 CrushClone presets and user presets.
- [x] Program API, A/B snapshots and state.
- [x] Mono/mono, mono/stereo and stereo/stereo.
- [x] Resizable editor with labels, locks, readout and double-click reset.
- [x] Offline tests, `pluginval`, `auval`, CI and release workflows.

Version 1 only had the 0.9.0 pre-release tag. Its two open points moved to
[After v2](#after-v2): a second DAW, and the original's filter output limiter.

## Version 2 — GUI and workflow upgrades

### Features (complete)

- [x] Input and output peak meters with latched clip indicators.
- [x] Right-click knob menu with Linear/Circular drag and MIDI Learn.
- [x] Keyboard navigation and accessibility labels.
- [x] Safe Randomize with an optional YOLO mode.
- [x] Gain staging: global Input gain and automatic Gain Match.
- [x] Reorderable effect chain with Master fixed last.
- [x] Two skins (risograph and duotone) with module activity strips.
- [x] Preset browser with banks, search, favourites and import/export.
- [x] Preset library that is safe with several instances (M7) and a
      click-free Mix ramp (M6).

[ARCHITECTURE.md](ARCHITECTURE.md) describes how each of them works.

### Finishing touches

From the December 2026 review and the older open entries in BUGS.md. All done on
`fix/v2-finish`.

**Editor**

- [x] Stop the constant repaints and cache the background (N14, N15).
- [x] Show tooltips (N17).
- [x] Value boxes: never change a value that was only looked at, understand
      `1,5k`, `1.5` and `50%`, and follow the disabled Volume knob
      (N16, N18, N23).
- [x] Readable text contrast, the full OUT label, a closed padlock and no
      dimming for locked knobs (N19, N21, N22).
- [x] Remember the window size and keep the content centred (N25, N32).
- [x] Visible filter resonance, skin colours in the search field, a neutral
      chain strip, consistent wording and dB units (N26, N27, N28, N31).
- [x] MIDI Learn on switches (N30) and keyboard focus that leaves Space and the
      arrow keys to the host (N33).

**Audio**

- [x] No old sound after Master off/on, a host reset or host bypass
      (N2, N3, N9), and a correct tail length (N5).
- [x] Gain Match that does not depend on the buffer size, is capped and does
      not step (N4, m11, m12).
- [x] Input gain that cannot fold the signal over, with a meter that shows the
      overload (N1).
- [x] Survive invalid samples and oversized blocks (m16, m17).
- [x] Smooth Tube, Mech and chain-order changes (m21).
- [x] MIDI Learn that is safe on the audio thread and works in an offline
      render (N13, m19).

**Presets and project state**

- [x] Tell the host about changes that are not parameters (m13).
- [x] Follow user presets by name, confirm overwriting, and keep the sound when
      the selected preset is deleted (m14, m15, m22).
- [x] A/B slots that remember their preset, and a mark for edited presets (N20).
- [x] Apply presets and A/B in one step, with automation gestures (m18, m20).
- [x] Even out the loudness of the CrushClone presets and keep Gain Match on
      while browsing factory presets (N6, N24).

**Build and release**

- [x] Minimum macOS version, correct plugin category and a valid bundle ID
      (N8, N10, N11).
- [x] CI for feature branches and first-start help in the README (N35, N36).
- [x] Shared constants and no machine-specific path (h1, h5). The unused
      `Oversampler` stays out of the plugin build (h2).

### Definition of done for v2

Reaper on macOS is the only host available, so it is the test platform for v2.

- [x] Every finishing touch above is done or moved to a later section.
- [x] Offline tests cover the fixed problems and pass without warnings.
- [x] `pluginval` strictness 10 (VST3 and AU) and `auval` pass.
- [x] Reaper, scripted: load, automation, bypass, project save and reload, and
      an offline render that matches at different buffer sizes.
- [x] Reaper: MIDI Learn and the preset browser tried by hand and working
      (before the finishing touches).
- [x] Reaper: a second look by hand. The preset browser works. It led to four fixes:
      no loudness spike when Master goes back on with Gain Match, readable value
      entry, a single clip lamp, and chain chips that move while dragging.
- [ ] Reaper: MIDI Learn by hand, with MIDI sent to the plugin's track.
- [x] README, STATUS and ARCHITECTURE match the code.
- [x] Version number set for the release: 2.0.0 (tag `v2.0.0`).

## After v2

Work that needs another host, another system or more measurements.

- [ ] Logic Pro: the AU is a MIDI-controlled effect (`aumf`), which Logic may not
      list with the normal audio effects (N12). Check this first. If it is a
      problem, build the AU without MIDI input.
- [ ] A second DAW for presets, state and automation.
- [ ] Windows and Linux on real machines.
- [ ] The original's filter output limiter
      ([MEASUREMENTS.md](MEASUREMENTS.md) §5).
- [ ] Screen-reader pass.
- [ ] Code upkeep: one table for preset attributes and parameter IDs (h4), and
      smaller editor and processor files (N37). Fewer allocations while drawing (h6).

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
- Parameter linking (for example Tube/Mech blend).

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
- Original UI geometry/assets for pixel-exact styling (artwork and trademark
  review required).

### Workflow

- Optional oversampling, off by default, against aliasing (N7). Decided on
  23 December 2026: not in v2, possible later. The dry signal for Mix, Gain
  Match and bypass must be delayed to match, latency must be reported, and the
  filter compared with the original again.
- Preset comparison.
- An undo step for Randomize, preset loading and chain reset (review N29); A/B
  covers part of this today.
- Session management and auto-save.
- Preset import/export as `.FXP`/`.FXB` or JSON.

### Technical

- CLAP support (for example via `clap-juce-extensions`).
- Deeper VST3 validation.
- Audio-buffer and SIMD optimisation.
- User themes/skins.
- OSC or web-based control surface.

### Accessibility and integration

- Touch/tablet support.
- Localisation.
- Global settings panel.
- DAW-specific compatibility work.

### Performance

- Variable/quality-selectable oversampling.
- CPU usage indicator.
- SIMD paths for the waveshapers.
- Memory-efficient preset handling.
