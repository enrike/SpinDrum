# SpinDrum — app structure (approved 2026-12-12)

How the original's spins and sound process (`docs/ORIGINAL.md`) fit in the common ixi app template
(ixi-juce-guide). Decisions already taken are in `docs/DECISIONS.md`.

## 1. Project

- Same skeleton as Lauki: `CMakeLists.txt` (JUCE 9.0.6 FetchContent, C++17 as the guide, Standalone + VST3 + LV2, AU on
  macOS, `JUCE_JACK=1` on Linux), `plugin/Source/` (`dsp/`, `ui/`), `plugin/Resources/` (ixi logo, the sound for the first start),
  `plugin/tests/`, `packaging/`, `docs/`, `.github/workflows/build.yml` from the guide's templates.
- `PRODUCT_NAME "SpinDrum"`, `BUNDLE_ID net.ixi-audio.spindrum`, `PLUGIN_CODE Spdr`,
  `LV2URI https://www.ixi-audio.net/plugins/spindrum`, `project(SpinDrum VERSION 0.1.0)`.
- Plugin type: **instrument** (it makes sound by itself, it has no audio input to process): `IS_SYNTH TRUE`,
  AU `aumu`. No MIDI for now (decision 11); an empty MIDI input is kept so hosts treat it as an instrument
  and MIDI can be added later without changing the plugin's type.
- Optional stereo input bus only for SAMPLING (as Lauki / Slicer).
- License GPL-3.0-or-later. Demo sample `Rided0` (from the original) in `plugin/tests/data/` for tests and
  screenshots; nothing embedded in the binary (guide §4).

## 2. Engine (`dsp/SpinEngine`, no JUCE GUI, audio thread)

Everything that sounds runs on the audio thread, so it works with the editor closed and when rendering
offline (guide §6).

- **Spin table**: 10 fixed slots (decision 2). Per slot, written by the message thread as atomics (as Lauki's
  `PadTable`): active, N (1–10), sample id, region start/end, gain dB, pitch (semitones, already computed
  from the position and the grid), pan, beats per turn, mute, hold, reverse.
- **Rotation**: a phase 0…1 per spin, advanced every sample by `turnsPerSecond`. A hit happens when the
  phase crosses `k/N` (k = 0…N−1): **sample-accurate**, no timers. Square k sits at angle `k·360/N` from
  12 o'clock, so the hit is when it passes 12 o'clock (the original's 2° offset is dropped). Restart (Q) sets
  the phase to 0 and plays at once, as the original.
- **Voices**: pool of **32** one-shot voices (the original had 8 channels). Hits of the same spin overlap
  (decision 10). When the pool is full the oldest voice is stolen with a short fade (the original dropped
  the hit). Each voice remembers its spin, so mute / stop / delete affect only that spin's voices (fixes
  `ORIGINAL.md` §6.8).
- **Voice**: reads the region `[start, end]` of the sample, once; resampled at
  `2^(semitones/12) · fileRate/outputRate` with cubic Hermite (as Lauki); 2 ms fade-in and 2 ms fade at the
  end; gain and pan fixed at the hit (as the original). Pan law as Lauki's (StereoPanner). Pitch off → 0
  semitones (fixes §6.2). Pan off → centre.
- **Mute**: no new hits; the spin's sounding voices fade to silence (20 ms) and stay muted (simpler than the
  original's restore-on-unmute, §6.9). **Stop sounds (S key, see §5)**: 30 ms fade-out of the spin's voices.
- **Master**: master volume in dB (−60…+6, as the other apps; fixes §6.1), L/R peak meters, Rec WAV,
  voice count for the top bar's meter (the original's "resource meter").

## 3. Speed and tempo (decision 4)

Decided: **a global tempo in BPM, and each spin's speed as the length of one turn in beats.**

- Global **Tempo** (BPM, 20–300, default 120): a parameter in the standalone; in a DAW it follows the host's
  tempo.
- Per spin **Turn** = beats per turn (e.g. ¼, ½, 1, 2, 3, 4, 6, 8, 12, 16, 24, 32; default 4 = one bar in
  4/4). A spin with N squares and a turn of B beats plays N hits every B beats: a 3 and a 4 with the same
  turn give 3 against 4, as in the original; two spins with turns 3 and 4 also drift into polymeters.
- **Sync** (switch, default on in a DAW): while the host is playing, every spin's phase is computed from the
  host position (`ppq / beatsPerTurn`), so hits fall on the beat grid, restarting the song plays the same
  thing, and offline renders match. With the host stopped (and always in the standalone) the spins run free
  at the tempo. **Q restarts the selected spins on the next beat** (owner decision), synced or free (free spins use the
  internal beat clock at the tempo), so restarted spins start together and on the beat.
- Original speeds for reference: 2.16–28.8 s per turn (10.8 s default) = 4.3–57.6 beats at 120 BPM. A
  turn of 4 beats at 120 BPM = 2 s.

## 4. Model (`Model`, message thread)

As Lauki's `Model`: the state and the logic, owned by the processor (survives closing the editor).

- Spins: id, position (normalised 0–1 of the field; pitch from y, pan from x), N, sample, region, gain dB,
  turn (beats), mute; the engine's phase is read back for drawing and saved in sessions.
- Selection, z-order (the clicked spin on top), current sample, sample library (loading on a thread pool,
  graveyard), SAMPLING (`SampleRecorder` from Lauki/Slicer), sessions (`SessionStore` template), toasts.
- New spins take the panel's current values (sound, region, volume, turn), as the original.
- Presets: `presets/*.json`, inside the binary (`SessionStore::addPreset`); sessions without the `samples` key (DECISIONS.md "Presets").
- Parameters (APVTS, automatable): master volume, pitchMin, pitchMax, pitchGrid, scale, pan on/off,
  pitch on/off, tempo, sync, limiter. Spins are state, not parameters (guide §6).

## 5. UI

- **Top bar** (template): SpinDrum + v0.1.0 + ixi logo (the site link, guide §3); Play / Stop (Space); master box (voices badge, L/R meters,
  Vol); Rec WAV; Help; the panel and full screen (V, F11) buttons, only icons.
- **Field** (`ui/FieldComponent`): background colour (setting) and an image of the user's over it (DECISIONS.md "Background image"); a faint tick above each spin at 12 o'clock
  (where its hits happen, decision 7); optional pitch grid lines (G, as Slicer/Lauki), at least 3 of them numbered in any Pitch Range. Spins drawn by code: N squares on a
  ring + numeral, size from the volume (dB → the original's 52–112 px range, scaled with the field), mute
  = 30 % opacity, hit = squares flash in the shape colour 100 ms, selection = blue circle 3 px outside (guide §3), selected spins on top, hover tooltip
  (sound, volume dB, pitch, pan, turn). Redraw 15 fps, 60 while dragging.
- **Right panel cards**:
  - **SPIN** (the selected spins, or all of them with none selected: DECISIONS.md "ALL SPINS"): Create (N) · Delete · shape 1–10 · Turn · Volume dB · Mute · Hold · Reverse (under the sample) ·
    Restart · Stop sounds; Sample menu + `Load Sample(s) | delete | delete all`; Region (Start / End, the guide's `RegionEditor.h`).
  - **GENERAL**: Tempo + Sync; Pitch on/off; Pan on/off.
  - The last three fold (guide §3 "Cards that fold").
  - **SAMPLING** (guide, R).
  - **SESSIONS**: the Session rows.
  - **SETTINGS** (guide §3 order; `reset to default` at the end): Pitch Range (min/max, default ±12) + Grid / Scale;
    Background | Hide Guides (G); Image; Limiter. (Pitch Range, Grid and Background were in GENERAL until 2026-12-17.)
- **Mouse** (original): number key held + click on empty space = new spin; click = select (Shift adds);
  drag = move (the group if several are selected); drag on empty space = box selection.
- **Keys**: original meaning where it does not clash with the guide:
  1…9, 0 (+click create / change shape) · arrows move (Shift ×5) · A / W volume · E (held) hold ·
  Q restart · Z mute · Del/Backspace delete · Ctrl/Cmd+A select all · P pan on/off · X pitch on/off ·
  H/? help · Esc cancel a drag / close help / leave full screen / deselect, never the sound (guide) · G guides.
  Clashes: the guide's **R = Sampling** (the original used S to sample and R to stop sounds) → decided:
  **R = Sampling** (guide) and **S = stop the sounds of the selection**. M (microtones) goes away with the
  Grid. Space: Play / Stop.

## 6. Sessions

Guide §5: JSON with `"app": "SpinDrum"`, schema version, settings, samples (path + name), and the spins
(position, N, sample, region, gain, turn, mute, phase), so a session comes back in phase. Name
`spindrum-<sample>-<date>.json`. Switching never stops the sound beyond replacing the spins.

## 7. Tests (as Lauki)

- Engine at 44.1 / 48 / 96 kHz: hit times exact (N hits per turn, turn length from tempo and beats, sync
  from a host position), overlap, stealing, region and pitch, mute / stop fades, pan law.
- Plugin: processor + editor, sessions round trip, state save/restore, keys, editor snapshot.
- Host: VST3 and LV2 binaries in a JUCE host (guide template). pluginval in CI.

## 8. Order of work (v0.1.0)

1. Skeleton from the templates (CMake, CI, standalone, look, toast, sessions) + empty editor; build here.
2. Engine + tests (rotation, hits, voices).
3. Model + field (spins drawn and played, mouse and keys).
4. Panel cards, sessions, sampling, help.
5. Screenshot, README, STATUS; the owner tries the Linux build ("sube").
