# SpinDrum (JUCE / C++)

**SpinDrum** is a rhythm instrument by [ixi audio](https://www.ixi-audio.net): a 2D field of spins, rings of
1 to 10 squares that turn clockwise and play a sample every time one of their squares passes 12 o'clock. The
number of squares, the length of a turn and where each spin sits make the rhythm, so a few spins give
polyrhythms (3 against 4, 5 against 7…) and phasing patterns that keep changing. It plays by itself and is meant
to be played live.

![SpinDrum: the field with the spins on the left, the spin, general, sampling and session panel on the right](docs/screenshot.png)

It is a new version of an ixi audio classic. SpinDrum was first made by ixi software in 2003 as a Macromedia
Director app; this is a native rewrite of its spins and sound process in C++ with [JUCE](https://juce.com), with
the user interface of the other ixi audio apps ([Slicer](https://github.com/enrike/slicer),
[Lauki](https://github.com/enrike/Lauki)). It runs as a standalone app and as a VST3 / LV2 / AU plugin inside a
DAW, on Windows, macOS and Linux.

### How it works

- **Spins.** Hold a number key (1…9, 0 = 10) and click the field: a spin with that many squares appears and
  starts to turn. Each square plays the spin's sample when it reaches the top, where a small mark sits above the
  spin. A spin with 3 squares plays 3 hits per turn. Up to 10 spins.
- **Place.** Left / right is the stereo pan, bottom / top the pitch (within the Pitch Range, −12…+12 semitones by
  default). The size of a spin shows its volume. Dragging a spin moves it (the selected spins move together).
- **Time.** Every spin turns at the global Tempo; its Turn is the length of one turn in beats (4 = one bar of
  4/4), so its hits fall on an even grid of the beat. In a DAW the host's tempo is used and, with *Sync to host*,
  the spins follow the song position: the same hits every time the song plays, also when rendering.
- **Restart, hold, stop.** Q restarts the selected spins on the next beat, so spins restarted together play
  together. Hold (press and keep it down, or E held down) stops the rotation of the selected spins until you let go, so a spin
  can be left a little behind the others, as a hand on a record; Play / Stop (Space) in the
  top bar halts every spin and fades out what sounds, and goes on from where they were.
- **Per spin**: sample and region of it, reverse, volume (dB), mute (Z; a muted spin keeps turning in
  silence); right-click a spin for its menu (clone it, copy its sound...), drag it with the right button onto
  another spin to give it its sound (with Shift, all its settings), or drop an audio file on a spin; shape. Hits of the same spin overlap; up to 32 hits sound at the same time.
- **Pitch Grid.** Off, Cents, Scale or Harmonic, as in Slicer and Lauki: a dragged spin sticks to the grid, and
  with Scale or Harmonic every spin plays on it wherever it is.
- **Sessions** store every spin with its phase (the rhythm comes back in time), the settings and the list of
  samples; you can switch between them while playing.
- **All spins at once.** With nothing selected the SPIN card says ALL SPINS and acts on every spin; its volume moves
  them all and keeps the mix.
- **Presets.** Four sessions inside the app (Calm, Rhythm, Melody, Extreme) that play with your own samples.
- **A sound to start with.** The first time, the app comes with one, `plasma`, so the first spin already sounds. Delete it and it does not come back.
- **Background image.** A score, a graphic score, a map or a photo of yours behind the field, to play over it.
- **Full Screen** (V or F11) leaves only the field, for playing live or recording video; Esc comes back.
- **Sampling** records an audio input, SpinDrum's own output or both into a new sample (up to 1 minute), which is
  added to the library and given to the selected spins. **Start at** waits for the sound before recording.
- **Limiter** (SETTINGS, on at first): when many hits together go over 0 dB, it turns the volume down for a moment instead of
  distorting.
- **Rec WAV** records what you hear to a WAV file. In a DAW, the main settings are automatable parameters.

Press **Help** in the app for the full description of every control and the shortcuts.

| Platform | Formats |
|----------|---------|
| Windows (x64) | Standalone (.exe), VST3, LV2 |
| macOS 10.13+ | Standalone (.app), VST3, AU, LV2 (universal arm64 + x86_64) |
| Linux (x86_64, glibc 2.35+) | Standalone (ALSA / JACK), VST3, LV2 |

## Download

Tagged versions are published under *Releases* (`SpinDrum-vX.Y.Z-<Linux|macOS|Windows>.zip`); test builds are
under *Actions* → run → *Artifacts*. Each package has the folders `Standalone/`, `VST3/`, `LV2/` (and `AU/` on
macOS), plus this README and the license.

## Install

SpinDrum is an instrument: put it on an instrument track and rescan plugins in your DAW. It plays by itself (no
MIDI needed); start the host's transport to have the spins follow the song.

- **Linux:** run `Standalone/SpinDrum` (if it does not start after downloading from *Actions*, make it
  executable: `chmod +x Standalone/SpinDrum`). Copy `VST3/SpinDrum.vst3` to `~/.vst3/` and `LV2/SpinDrum.lv2` to
  `~/.lv2/` (or `/usr/lib/vst3/`, `/usr/lib/lv2/` for all users).
- **Windows:** run `Standalone/SpinDrum.exe`. Copy `VST3/SpinDrum.vst3` to `C:\Program Files\Common Files\VST3\`
  and `LV2/SpinDrum.lv2` to `%APPDATA%\LV2\`. The files are not signed: SmartScreen may warn the first time
  (*More info* → *Run anyway*).
- **macOS:** drag `Standalone/SpinDrum.app` to `/Applications`, copy `VST3/SpinDrum.vst3` to
  `~/Library/Audio/Plug-Ins/VST3/`, `AU/SpinDrum.component` to `~/Library/Audio/Plug-Ins/Components/` (Logic,
  GarageBand…) and `LV2/SpinDrum.lv2` to `~/Library/Audio/Plug-Ins/LV2/`. The builds are not notarized yet, so
  macOS says it "cannot be opened" or "is damaged", and a DAW may fail to load the plugins (Logic reports the AU
  as failing validation): remove the download quarantine once, in Terminal, then rescan the plugins (in Logic:
  *Plug-in Manager → Reset & Rescan Selection*):
  `xattr -dr com.apple.quarantine /Applications/SpinDrum.app ~/Library/Audio/Plug-Ins/VST3/SpinDrum.vst3 ~/Library/Audio/Plug-Ins/Components/SpinDrum.component ~/Library/Audio/Plug-Ins/LV2/SpinDrum.lv2`
  For the app alone, right-click `SpinDrum.app` → *Open* → *Open* also works; on macOS 15 (Sequoia) and later
  that is not enough: try to open it once, then *System Settings → Privacy & Security → Open Anyway*.

## Building

Requirements: CMake ≥ 3.22, a C++17 compiler (VS 2022, Xcode 14+, GCC 11+ / Clang 14+).
JUCE 9.0.6 is downloaded automatically. To use your own checkout: `-DJUCE_DIR=/path/to/JUCE`.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
```

Results end up in `build/SpinDrum_artefacts/Release/{Standalone,VST3,AU,LV2}`.
For a universal macOS build add `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"`.

On Linux, install first:

```bash
sudo apt install libasound2-dev libjack-jackd2-dev libx11-dev libxext-dev libxinerama-dev libxrandr-dev libxcursor-dev libxcomposite-dev libxrender-dev libxi-dev libfreetype-dev libfontconfig1-dev lv2-dev
```

Tests (engine at 44.1 / 48 / 96 kHz, processor + editor, sessions, plugin state, editor snapshots, and the built
VST3 / LV2 loaded by a test host):

```bash
ctest --test-dir build -C Release
scripts/run-gui-tests.sh ctest --test-dir build   # on a headless Linux box (needs xvfb and openbox)
```

## Building on GitHub (Windows / macOS / Linux)

`.github/workflows/build.yml` (tab **Actions**; the binaries are under **Artifacts** of each run) builds only
when needed: a push to a work branch builds the Linux Standalone; `v*` tags and manual runs ("Run workflow")
build every format on the three platforms and run the tests and pluginval on each. Pushes to
`main`, pull requests and documentation-only changes build nothing.

To publish a **Release** with one zip per platform (Standalone, VST3, LV2 and AU on macOS, plus `LICENSE` and
this README), create a tag `vX.Y.Z` on `main` (equal to the version in `CMakeLists.txt`), either on the web
("Draft a new release") or from a terminal:

```bash
git tag v0.1.0 origin/main
git push origin v0.1.0
```

The binaries are not code-signed: on macOS run `xattr -dr com.apple.quarantine <file>` the first time (or, for the
app, right-click > Open; on macOS 15 and later *Privacy & Security → Open Anyway*; see Install).

## Code structure

| File | Contents |
|------|----------|
| `plugin/Source/dsp/SpinEngine.*` | Audio engine (audio thread, no GUI): 10 spin slots, rotation and sample-accurate hits, free / host clock, restart on the next beat, 32 one-shot voices with cubic resampling, pan, mute / stop fades |
| `plugin/Source/ixi/snippets/PitchGrid.h` | Pitch grid (Off / Cents / Scale / Harmonic) and its 16 scales, the same file in every ixi app |
| `plugin/Source/Model.*` | State and logic on the message thread: spins, selection, sample library, sessions, sampling |
| `plugin/Source/PluginProcessor.*` | Parameters, host tempo and position, plugin state, Rec WAV |
| `plugin/Source/SampleRecorder.*` | SAMPLING recorder (into `Music/SpinDrum/recordings/rec-NNN.wav`), same as Lauki's and Slicer's |
| `plugin/Source/PluginEditor.*` | Layout, keyboard, file dialogs, drag and drop |
| `plugin/Source/ui/FieldComponent.*` | The 2D field: spins, hits, pitch guides, selection, tooltips |
| `plugin/Source/ui/InspectorComponent.*` | Right panel: SPIN / GENERAL / SAMPLING / SESSIONS / SETTINGS (the last three fold) |
| `plugin/Source/ui/TopBar.*`, `ui/HelpOverlay.*` | Top bar (voices, meters, Vol, Rec WAV) and the help |
| `plugin/Source/StandaloneApp.cpp` | Custom standalone app: Options only has the audio settings; JACK on Linux when a server runs |
| `plugin/Source/ixi/` | Shared parts from [ixi-juce-guide](https://github.com/enrike/ixi-juce-guide) (look, sessions, toasts, standalone window) |
| `plugin/tests/` | Engine tests, processor + editor tests, VST3 / LV2 test host; `data/Rided0.wav` is the original's demo sample |
| `docs/` | `ORIGINAL.md` (analysis of the Director app), `DESIGN.md`, `DECISIONS.md`, `STATUS.md` (read first), `macos-signing.md` |

## Differences from the original

* The Director app's interface is not ported: the panel, top bar, sessions, sampling and help follow the other
  ixi audio apps. The spins look as in the original: N squares turning on a ring and the numeral (upright), size =
  volume, flashing in the colour of their shape on each hit.
* **Time**: the original turned every spin at a speed in milliseconds per degree, driven by the 15 fps frame
  loop. Now a global tempo in BPM (the host's in a DAW) and per spin the length of a turn in beats; hits are
  sample-accurate, and with *Sync to host* the spins follow the song position. Q restarts on the next beat.
* **Pitch** in semitones with an adjustable range and the common pitch Grid, instead of "Microtones".
  **Volume** in dB. A **master volume** that works (it did nothing in the original).
* **Polyphony**: 32 voices instead of 8 sound channels; hits of the same spin overlap, and when every voice is
  busy the oldest fades out instead of the new hit being dropped.
* **Keys**: R = Sampling and S = stop the sounds of the selection (the other way round in the original, for the
  sake of the other ixi apps); M (microtones) is gone; Space is Play / Stop; Esc deselects and never
  stops the sound.
* Bugs of the original fixed: pitch off played a semitone up;
  snapshots lost the speed; muting or stopping a spin could silence another spin's sound; volume could leave its
  range with the keys; the 7-square spin hit at uneven angles.
* Snapshots ("displays") become sessions (`.json` files), which also keep the phase of every spin.
* Runs as a plugin: the spins turn on the audio thread, also with the editor closed and when rendering offline,
  and the DAW project saves the spins with their place in the song.

Before distributing, review `COMPANY_NAME`, `BUNDLE_ID`, `PLUGIN_MANUFACTURER_CODE` / `PLUGIN_CODE` and `LV2URI`
in `CMakeLists.txt`.

## License

Copyright (C) 2026 ixi audio (www.ixi-audio.net)

SpinDrum is free software: you can redistribute it and/or modify it under the terms of the
**GNU General Public License** as published by the Free Software Foundation, either
**version 3** of the License, or (at your option) any later version. See [`LICENSE`](LICENSE).

SpinDrum is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without
even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.

Third-party code used by the builds keeps its own license:
JUCE 9 (AGPLv3 or commercial JUCE license — the AGPLv3 is compatible with the GPLv3),
the VST3 SDK (MIT), and the LV2 headers (ISC).
