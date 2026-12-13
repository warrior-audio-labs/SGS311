# SGS 311 Design — Triple Morphing Filter

Build-ready design based on the Model 291e specification in the workspace guidelines (`Buchla Effects and Timbre Design Spec.md`, Model 291e section) plus owner decisions locked during co-design on 2026-12-11. Items labelled **clone decision** are deliberate choices where sources are silent; implement as written.

## 1. Identity and packaging

- Module spoken name: **SGS 311**. Description field subtitle: "Triple Morphing Filter — three morphing bandpass filters with snapshot morphing, in the Buchla 291e manner."
- Plugin slug: `SGS311`. Brand: Warrior Audio Labs. Test build file: `SGS311-mac-arm64.vcvplugin`.
- Package lives in `SGS Buchla-style Modules/SGS311/`. Monophonic per filter path (channel 1 only if polyphonic cables arrive).

## 2. Panel

- Size: **28HP wide (420 px) × standard Rack height (380 px)**.
- Layout: global Morph controls across the top; three live filter bands (Filter 1/2/3) below; snapshot editor along the bottom including All Input/Output at its right end.
- Grid: twelve widget columns at x = 20 + i×32 (i=0..11, last centre 372). Rows: globals y=54; Filter 1 y=126; Filter 2 y=198; Filter 3 y=270; snapshot editor y=334. Within each filter band assign its 12 widgets in tab order (§4) left to right. Snapshot band in tab order: Snapshot selector, Morph Time, Filter 1 Centre/Bandwidth/Amplitude, Filter 2 Centre/Bandwidth/Amplitude, Filter 3 Centre/Bandwidth/Amplitude, All Input, All Output (13 widgets — the band uses the same 32 px columns starting x=18; the implementer verifies bounds).
- Screws: standard four corners. SVG (`res/SGS311.svg`, 420×380): title "SGS 311", subtitle "Triple Morphing Filter", band labels (Morph, Filter 1/2/3, Snapshots, All In/Out) and small control labels. All text inside panel; artwork secondary.
- Widget creation order is the §4 tab order, independent of coordinates.

## 3. Architecture summary

Three resonant bandpass filters (RBJ constant-peak-gain biquads, as SGS 306, no self-oscillation), usable independently (own input/output) or in parallel (All Input feeding all three, All Output summing them, Solo switches selecting which filters reach the All sum). Eight stored snapshots each hold centre/bandwidth/amplitude positions for all three filters plus a morph time. With Morphing Off the live knobs govern; with Morphing On the snapshot table governs via a continuous morph position, CV, or pulse-advanced timed morphs (§7).

## 4. Tab order (creation order, exact)

Globals: Morph Amount, Morph CV Input, Morph CV Attenuverter, Morph Advance Pulse Input, Morphing On switch.
Filter 1, then 2, then 3: Centre Frequency knob, Centre CV Input, Centre CV Attenuverter, Bandwidth knob, Bandwidth CV Input, Bandwidth CV Attenuverter, Amplitude knob, Amplitude CV Input, Amplitude CV Attenuverter, Solo switch, Audio Input, Audio Output.
Snapshot editor: Snapshot selector, Morph Time knob, Snapshot Filter 1 Centre, Snapshot Filter 1 Bandwidth, Snapshot Filter 1 Amplitude, Snapshot Filter 2 Centre, Snapshot Filter 2 Bandwidth, Snapshot Filter 2 Amplitude, Snapshot Filter 3 Centre, Snapshot Filter 3 Bandwidth, Snapshot Filter 3 Amplitude.
Shared: All Input port, All Output port.

Totals: **35 parameters, 15 inputs, 4 outputs** (54 tab stops).

## 5. Parameters (IDs are build contract)

Globals: Morph Amount 0, Morph CV Attenuverter 1, Morphing On 2.
Per filter block of seven (base = filter×7): Centre 3+base, Centre Attenuverter 4+base, Bandwidth 5+base, Bandwidth Attenuverter 6+base, Amplitude 7+base, Amplitude Attenuverter 8+base, Solo 9+base. (Filter 1 base 0 → IDs 3–9; Filter 2 → 10–16; Filter 3 → 17–23.)
Snapshot editor: Snapshot Selector 24, Morph Time 25, Snap F1 Centre 26, Snap F1 Bandwidth 27, Snap F1 Amplitude 28, Snap F2 Centre 29, Snap F2 Bandwidth 30, Snap F2 Amplitude 31, Snap F3 Centre 32, Snap F3 Bandwidth 33, Snap F3 Amplitude 34.
`PARAMS_LEN = 35`.

| Parameter | Widget | Range | Default | Randomize |
|---|---|---|---|---|
| Morph amount | RoundBlackKnob | 0…1 | 0 (snapshot 1) | On |
| Morph CV attenuverter | RoundBlackKnob | −1…+1 | +1 | On |
| Morphing on | CKSS switch | Off/On | Off | **Off** |
| Centre frequency (×3) | RoundBlackKnob normalised→20 Hz–20 kHz log (`20×1000^v`) | Custom effective display (§7) | F1 250 Hz, F2 800 Hz, F3 2500 Hz | On |
| Centre CV attenuverter (×3) | RoundBlackKnob | −1…+1 | +1 | On |
| Bandwidth Q (×3) | RoundBlackKnob normalised→Q 0.5–20 log (`0.5×40^v`) | §7 display | Q6 | On |
| Bandwidth CV attenuverter (×3) | RoundBlackKnob | −1…+1 | +1 | On |
| Amplitude (×3) | RoundBlackKnob | 0…1 | 1 (100%) | On |
| Amplitude CV attenuverter (×3) | RoundBlackKnob | −1…+1 | +1 | On |
| Solo (×3) | CKSS switches | Off/On | Off | **Off** |
| Snapshot selector | RoundBlackSnapKnob | 1–8 | 1 | **Off** (editor) |
| Morph time | RoundBlackKnob | 0…10 s | 1 s | **Off** (editor) |
| Snapshot Centre/Bandwidth/Amplitude (×9) | RoundBlackKnobs | Same normalised ranges as live fields | Formant defaults (§10) | **Off** (editor) |

Names (exact pattern): "Morph amount", "Morph CV attenuverter", "Morphing on", "Filter 1 centre frequency", "Filter 1 centre CV attenuverter", "Filter 1 bandwidth", "Filter 1 bandwidth CV attenuverter", "Filter 1 amplitude", "Filter 1 amplitude CV attenuverter", "Filter 1 solo", and equivalents for Filters 2/3; "Snapshot selector", "Snapshot morph time", "Snapshot filter 1 centre", "Snapshot filter 1 bandwidth", "Snapshot filter 1 amplitude", and equivalents.

## 6. Ports (IDs are build contract)

Inputs in tab order: Morph CV 0, Morph Advance Pulse 1; per filter Centre CV / Bandwidth CV / Amplitude CV / Audio Input (Filter 1 = 2–5, Filter 2 = 6–9, Filter 3 = 10–13); All Input 14. `INPUTS_LEN = 15`.
Outputs: Filter 1 Output 0, Filter 2 Output 1, Filter 3 Output 2, All Output 3. `OUTPUTS_LEN = 4`.

Names (exact pattern): "Morph CV input", "Morph advance pulse input", "Filter 1 centre CV input", "Filter 1 bandwidth CV input", "Filter 1 amplitude CV input", "Filter 1 audio input", "Filter 1 audio output", and equivalents; plus "All input", "All output".

## 7. Effective parameters and displays

All reads sanitised/clamped. Live field positions are normalised (centre `v`→`20×1000^v` Hz; bandwidth `v`→`0.5×40^v` Q; amplitude 0–1).

- **Morphing Off:** per filter, centre position = `clamp(knob + centreAtten×clamp(centreCv/10,−1,1), 0, 1)` (CV term only when connected), bandwidth position likewise, amplitude = `clamp(ampKnob + ampAtten×clamp(ampCv/10,−1,1), 0, 1)`. Displays speak effective Hz/Q/% while the relevant CV is patched (custom quantities with per-sample snapshots, suite pattern).
- **Morphing On:** live knobs and per-filter CVs are ignored for centre/bandwidth/amplitude. Morph position `p = clamp(morphAmountKnob + (morphCvConnected ? morphAtten×clamp(morphCv/10,−1,1) : 0), 0, 1)`, unless a pulse morph animation is running (§8). Snapshot-space position `s = p×7`; interpolate stored normalised positions between snapshots `floor(s)` and `floor(s)+1` (clamped) per field. Morph Amount quantity display: effective "Snapshot X.X of 8" style value from the snapshot position (one decimal), where X = p×7+1.
- Snapshot editor fields display normalised-unit values in their live units (Hz/Q/%) from stored positions, edited directly (no CVs apply to snapshot fields).

## 8. Morph advance pulses and animations (locked model)

State: `morphTargetIndex` (0–7, default 0), animation `{active, fromPos, toPos, elapsed, duration}`.

- On Morph Advance rising edge, **only when Morphing On**: `morphTargetIndex = (morphTargetIndex + 1) mod 8`; begin animation from the current morph position `p` to `morphTargetIndex/7` over `snapshots[morphTargetIndex].morphTime` seconds (0 s = jump). During animation, `p` is the animation output (linear); Morph CV/knob changes during the animation are ignored until it completes, at which point knob control resumes from the animation end position (the Morph Amount knob param is **not** rewritten — it only conflicts if the user moves it, which cancels the animation and returns control to the knob).
- Toggling Morphing Off cancels any animation and returns control to live knobs. Toggling On sets `morphTargetIndex = round(p×7)` from the knob position.

## 9. Signal routing (locked)

- Filter input: its Audio Input if connected; else All Input if connected; else silence (0 V, sanitised). No normalled sources on this module.
- Filter output (individual jack): `biquad(input) × amplitude`, clamped ±10 V. Biquad centre clamped to 10 Hz…0.45×sampleRate in coefficient computation.
- **All Output:** sum of filter outputs (post-amplitude, pre-jack-clamp values clamped per contribution to ±10 V), then clamp ±10 V. If any Solo switch is On, only soloed filters contribute to the sum; individual outputs are unaffected.
- **Expand:** no ports, no hidden coupling between instances (documented omission). Cascading two SGS 311s is done with explicit cables (e.g. All Output 1 → All Input 2).

## 10. Stored snapshots, JSON, menu actions (locked)

- `dataToJson`: `{ "snapshots": [ {time, f:[{c,b,a}×3]} ×8 ] }` (normalised positions, time in seconds). `dataFromJson` type-checks and clamps every field (positions 0–1, time 0–10); missing data keeps current snapshots.
- Default snapshot content (all 8): Filter centres 250/800/2500 Hz (normalised ≈0.366/0.534/0.699), Q6 (≈0.674), amplitudes 1.0, morph time 1 s.
- Snapshot editor apply/sync follows the suite focused-editor pattern for the selected snapshot (selector change syncs; per-sample apply writes editor fields into stored snapshot).
- Menu actions, each wrapped in `history::ModuleChange` with spoken names: **"Capture current settings to snapshot"** — copies the current effective filter positions (§7: live knob bases when Morphing Off, morph-interpolated positions when On; CV contributions excluded) into the selected snapshot. **"Clear snapshot"** — resets the selected snapshot to the §10 defaults.
- `onReset`: Rack restores parameter defaults; module additionally resets all snapshots to §10 defaults, morph target/animation cleared, morph position from knob (0), biquad states cleared.

## 11. Defaults and randomize (locked summary)

- New module: Morphing Off, Morph Amount 0, Morph attenuverter +100%; live filters at formant defaults with all attenuverters +100%, Solo Off; snapshot selector 1, morph time 1 s.
- Randomize: live filter knobs and attenuverters, Morph Amount, and Morph attenuverter randomize via Rack. Morphing On, Solo switches, and all snapshot editor parameters have `randomizeEnabled=false`, so stored snapshots survive Randomize (per locked decision).

## 12. Factory presets (four, locked set)

Files in `presets/SGS311/*.vcvpreset` (params + snapshots data; Morphing Off in all presets, Morph Amount 0). Snapshot centre sets (Hz, F1/F2/F3), Q and amplitudes per the generation rules below; unlisted fields use defaults.

| Preset | Snapshot centres (Hz) | Q / Amp |
|---|---|---|
| Formant Journey | 1:250/800/2500 · 2:300/900/2200 · 3:350/1000/2000 · 4:400/1200/1800 · 5:450/1400/1600 · 6:500/1600/1500 · 7:550/1800/1400 · 8:600/2000/1300 | Q 6→9→6 as listed by position (6,7,8,9,8,7,6,6), Amp 100% |
| Dark to Bright | All filters track base × [1,2,4,8,16,32,64,128] from 100 Hz for F1, with F2 = base×2.7 and F3 = base×7 per snapshot | Q4, Amp 100% |
| Resonant Peaks | Snapshots 1–4 formant defaults; 5:1000/1000/1000, 6:3000/3000/3000, 7:6000/6000/6000, 8:10000/10000/10000 | Q6 snaps 1–4, Q16 snaps 5–8, Amp 100% |
| Gentle Drift | Centres vary ±20% around defaults by snapshot (multipliers 0.8,0.9,1.0,1.1,1.2,1.1,1.0,0.9 applied per filter in rotation) | Q6–8 alternating, Amp 100% |

Morph times 1 s in all presets.

## 13. Package file structure and verification (build contract)

```
SGS311/
  Makefile
  plugin.json               (slug SGS311, name "SGS 311", brand Warrior Audio Labs, version 2.0.0, GPL-3.0-or-later)
  src/plugin.cpp
  src/SGS311.cpp            (module + widget per §§2–11)
  src/BandpassFilter.hpp    (shared with SGS 306 design; Rack-free RBJ bandpass)
  res/SGS311.svg            (420×380 panel per §2)
  presets/SGS311/*.vcvpreset (four files per §12)
```

Per `docs/Build-Checklist.md`, plus SGS 311-specific tests:

1. Filter response: sine sweep peaks at set centre (±5%) with −3 dB bandwidth ≈ centre/Q for each filter; no self-oscillation at Q20, zero input.
2. Live CV: Centre CV +5 V at +100% attenuator moves centre by the §7 normalised amount; Amplitude CV 0%/100% extremes mute/full-scale the output.
3. Morph interpolation: Morphing On, position midway between snapshots 1–2 yields the arithmetic midpoint of normalised centre/bandwidth/amplitude positions.
4. Pulse advance: from snapshot 1, one pulse animates to snapshot 2 over its morph time (position reaches 1/7 at duration ±1 sample); 8 pulses wrap to snapshot 1; pulses ignored while Morphing Off.
5. Solo/All: with All Input driven, All Output equals the sum of three filter outputs; enabling Filter 2 Solo reduces the sum to Filter 2 alone while individual outputs are unchanged.
6. Capture/Clear: capture with Morphing Off copies live knob positions into the selected snapshot (verified via JSON); clear restores §10 defaults; both are undoable via Rack history actions (harness checks the action path exists by code inspection + compile).
7. Persistence: JSON round-trip of snapshots; corrupt values (position 2, time −1, wrong types) clamp/default safely.
8. Static: 35 params / 15 inputs / 4 outputs once each in §4 order; no duplicates; widgets inside 420×380.
9. Compile clean + `-Wall -Wextra` syntax clean. Owner VoiceOver/ear test at build-cycle end.

## 14. Clone decisions and deviations summary

- Centre range 20 Hz–20 kHz and Q range 0.5–20 are chosen clone ranges (hardware ranges unpublished in the sources consulted), published in spoken displays.
- Morph model (§§7–8): continuous snapshot-space interpolation plus pulse-advanced timed morphs, realising the documented voltage/pulse morphing with per-snapshot times.
- Expand coupling between two 291e units is omitted and documented (§9); cascading is by explicit cables.
- Snapshot editor and Capture/Clear menu workflow (§10) realise the documented snapshot storage for RackAccess; hardware LED/button workflow is replaced.

## 15. Acceptance criteria

Complete when implemented exactly as above, Build Checklist Gates 1–8 pass (including §13 tests), the four presets load and fully determine the documented sounds, packaging/installation is hash-verified on go-ahead, and the plain-English completion report is delivered with owner runtime testing pending at build-cycle end.
