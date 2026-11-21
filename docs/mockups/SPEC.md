# CrushJoints UI — Direction Spec (A + F, shared layout, two skins)

Base window **860 × 440**, fixed aspect, content laid out in design coordinates and scaled as a
whole (the editor already does this in `PluginEditor::resized`).
Element inventory is taken from `Source/PluginEditor.cpp`.

**Both skins ship.** A **Style** button switches between them. The two skins share one layout, so
switching repaints only — **no element reflows** (verified: max 1 px delta across 149 visible
elements; see §5).

---

## 0. Element inventory (both skins)

- **Header:** wordmark `CRUSHJOINTS`; `A/B` label + slots **A**, **B**, copy **A → B**; a vertical
  divider; `Patch` label + preset combo (grouped: Default / Legacy / CrushClone / User);
  `Save…`; `Delete` (disabled unless a user preset); flexible space; **`Style`**; `Randomize`
  (right-click → YOLO).
- **Chain strip:** order chips `MECH · FILTER · TUBE · COMPRESSOR` (draggable, each with a grip),
  a fixed dashed `MASTER` chip, and a `drag to reorder` hint.
- **Modules:** `GAIN` (Input, Match toggle, "Match off"/"Match x.x dB"), `DISTORTION` (Tube, Mech,
  locks, On), `FILTER` (Cutoff, Res, locks, On), `COMPRESSOR` (Amount, lock, On, Phat),
  `MASTER` (Volume, Mix, locks, On), `LEVELS` (In/Out meters, clip latch).
- **Footer:** `Preset: <name>` + status/tagline.

---

## 1. Shared layout (identical in both skins)

| Region | Metric |
|---|---|
| Window | 860 × 440, border 3 px, padding 12 px, column gap 6 px |
| Header | height 34 px; buttons 30 px tall |
| Grid rules | full-width 3 px rule under the header and under the chain |
| Chain | height 30 px; chips 26 px tall, fixed widths (74/92/74/128/92) |
| Modules | flex row, 8 px gaps, 1 px vertical grid dividers between columns |
| Module foot strip | 40 px, reserved in **both** skins (A: tick ruler, F: illustration) |
| Knobs | big 84 px, small 48 px; value arc inset 4 px so it clears the module border |
| Locks | one per lockable parameter, inline beside its knob label (Tube, Mech, Cutoff, Res, Amount, Volume, Mix) |
| Footer | height 26 px |
| Radii | skin A 2 px; skin F 6 px / pills |
| Type | wordmark 20 px Arial Black; labels 10 px; values 12 px tabular; tracking .08em |

**Layout-affecting values are skin-independent** (window/footer/module borders, rule height,
foot-strip height). Only colour, radius, border thickness of *fixed-size* controls, type face,
shadow and grain differ per skin — so nothing moves on switch.

---

## 2. Skin A — neo-brutalist risograph

| token | value | use |
|---|---|---|
| `paper` | `#F3EEE2` | background / control fill |
| `paper-2` | `#EAE3D2` | hover / recessed |
| `ink` | `#17140F` | structure, text, outlines |
| `accent` | `#FF5A1F` | **state only** |
| `clip` | `#E4002B` | semantic: clipping |
| `ok` / `warn` | `#1E8A5A` / `#E8A400` | meter zones |
| `dim` / `dim-ink` | `#8A8072` / `#B7AE9C` | disabled / bypassed |

- Radii 2 px; borders 3 px; shadow `4 px 4 px 0 ink`; module titles are ink chips.
- Knob: outline circle, ink ring, thick accent arc, ink needle. Foot: tick ruler.
- Bypass overlay: 45° hatch.

## 3. Skin F — risograph duotone

| token | value | use |
|---|---|---|
| `paper` | `#F3EDE0` | cream stock |
| `paper-2` | `#E9E1CE` | recessed |
| `ink` | `#2B3A8F` | indigo — structure, text, control bodies |
| `accent` | `#F06A4D` | coral — **state only** |
| `clip` | `#B3123C` | semantic: clipping |
| `dim` | `#9AA0C9` | disabled / bypassed |

- Radii 6 px / pills; borders 2 px; soft shadow `6 px 6 px 0 rgba(43,58,143,.16)`; 4 px halftone grain.
- Knob: filled indigo disc, coral arc, cream needle. Foot: functional illustration.
- Bypass overlay: halftone wash (indigo dots at 40%).

### Functional module illustrations (F)
Driven from the audio thread via **lock-free atomics / FIFO → 30 Hz editor timer → partial repaint**
(never drawn or locked on the audio thread — R7.9).

| Module | Illustration | Source data |
|---|---|---|
| GAIN | input waveform / scope | input peak/RMS ring buffer |
| DISTORTION | waveshaper transfer curve | Tube + Mech drive |
| FILTER | low-pass response curve | cutoff + res |
| COMPRESSOR | live gain-reduction bars | compressor GR |
| MASTER | output density (halftone) | output level / mix |

Cost tier 1: coarse dot/bar grid + pre-rendered halftone tile. FFT/OpenGL only if profiling justifies it.

---

## 4. State matrix (both skins)

| State | Rendering | Trigger |
|---|---|---|
| **Normal** | accent only on active controls | default |
| **Module off / bypassed** | knobs, foot strip, illustration and locks at 30%; hatch (A) / halftone wash (F); the On switch keeps its accent | module On = false |
| **Keyboard focus** | dashed accent ring, offset 4 px | `setWantsKeyboardFocus`, Tab order |
| **Clipping** | top meter segments turn semantic `clip` colour; latch until clicked | `getInputLevels().clipped` |
| **MIDI-learn armed** | solid accent ring pulses; footer reads "MIDI learn: move a CC" | `startMidiLearn` |
| **YOLO mode** | Randomize becomes hazard-striped; footer/tooltip reports mode | `isYoloRandomizeEnabled` |
| **Disabled / locked** | dim ink + filled padlock; Volume dims while Gain Match is on | `isParameterLocked`, `gain_match` |

---

## 5. No-jump guarantee

Measured by toggling the skin class and diffing `getBoundingClientRect` of every element in the
window: **149 elements visible in both skins, maximum delta 1 px** (the combo caret, from the 1 px
border difference). Implementation notes:
- window / footer / module borders and the grid-rule height are fixed, not skin variables;
- F's module padding is +1 px to compensate its 1 px-thinner border;
- F's meter padding is +1 px to compensate its thinner meter border;
- chain chips and header buttons have fixed widths, and header items are `flex:0 0 auto`;
- the 40 px module foot strip is reserved in both skins.

---

## 6. JUCE mapping

- **Tokens:** a header of `static const juce::Colour` per skin; a `Style` enum on the processor (non-parameter
  state) selects the active skin; the Style button flips it and repaints.
- **LookAndFeel_V4 overrides:** `drawRotarySlider`, `drawToggleButton`, `drawButtonBackground`,
  `drawComboBox`, `drawGroupComponentOutline`.
- **Reuse:** `LevelMeter`, `ChainStrip`, `KnobSlider`, `LockButton`, `RandomizeButton`.
- **Illustrations (F):** one custom `Component` per module; audio → atomics/FIFO → existing 30 Hz
  `timerCallback()` → `repaint(region)`; pre-build `Path`/`Image` members (never allocate in `paint`).
- **Scaling:** keep 860 × 440 design size; the existing `AffineTransform` content scaling handles DPI.
- **Accessibility:** keep existing `setTitle`/`setDescription`/`setHelpText` and explicit focus order.

---

## 7. Rule notes / open decisions

- **Accent vs. clip:** both skins separate them (accent = state, `clip` = semantic red) — a deliberate
  change from the current plugin, where the accent also served as the clip colour (H5.2, C4.4).
- **Skin F uses two inks by design** (indigo + coral): indigo structural, coral state-only — within
  "one dominant accent, two maximum" (H5.2).
- **Meters:** segmented peak meters keep the peak-hold + clip-latch contract (C4.4).
- **Fidelity process:** high-fi mockups; do not treat as final until visually verified in a host (Pr6.4).
