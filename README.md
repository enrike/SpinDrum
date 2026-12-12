# SpinDrum

A rhythm toy by [ixi audio](https://www.ixi-audio.net): spins turn on a 2D field and every square of a spin
plays a sample when it passes 12 o'clock. The number of squares, the length of a turn and where the spin sits
(X = stereo pan, Y = pitch) make the rhythm. Standalone app plus VST3 and LV2 instrument plugins for Windows,
macOS and Linux (and AU on macOS), built with JUCE. License: GPL v3.

![SpinDrum: the field with the spins on the left, the spin, general, sampling and session panel on the right](docs/screenshot.png)

SpinDrum started as a Macromedia Director app by ixi software; this is a new version of its spins and sound
process, with the user interface of the other ixi audio apps.

## How it works

- Hold a number key (1…9, 0 = 10) and click the field: a spin with that many squares appears and starts to turn.
- Each square plays the spin's sample when it reaches the top. A turn lasts a number of beats of the tempo
  (in a DAW, the host's tempo; with *Sync to host* the hits follow the song position).
- Up = higher pitch, left/right = stereo pan. The size of a spin shows its volume.
- Every spin has its own sample (or a region of it), volume, mute and hold. Q restarts the selected spins on the
  next beat, so they play together.
- Samples can be loaded or recorded (SAMPLING: the input or SpinDrum's own output); sessions keep everything.

Press **Help** in the app for the full description and the shortcuts.

## Download

Tagged versions are published under *Releases* (`SpinDrum-vX.Y.Z-<Linux|macOS|Windows>.zip`); test builds are
under *Actions* → run → *Artifacts*. Each package has the folders `Standalone/`, `VST3/`, `LV2/` (and `AU/` if
present), plus this README and the license.

| Platform | Formats |
|---|---|
| Linux (x86_64, glibc 2.35+) | Standalone (ALSA / JACK), VST3, LV2 |
| Windows (x64) | Standalone, VST3, LV2 |
| macOS 10.13+ (universal: Apple Silicon and Intel) | Standalone, VST3, AU, LV2 |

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
  `~/Library/Audio/Plug-Ins/VST3/`, `AU/SpinDrum.component` to `~/Library/Audio/Plug-Ins/Components/` and
  `LV2/SpinDrum.lv2` to `~/Library/Audio/Plug-Ins/LV2/`. The builds are not notarized yet, so macOS says it
  "cannot be opened" or "is damaged", and a DAW may fail to load the plugins: remove the download quarantine
  once, in Terminal, then rescan the plugins:
  `xattr -dr com.apple.quarantine /Applications/SpinDrum.app ~/Library/Audio/Plug-Ins/VST3/SpinDrum.vst3 ~/Library/Audio/Plug-Ins/Components/SpinDrum.component ~/Library/Audio/Plug-Ins/LV2/SpinDrum.lv2`

## Build

Requirements: CMake ≥ 3.22 and a C++17 compiler. JUCE 9.0.6 is downloaded automatically (or use a local copy
with `-DJUCE_DIR=/path/to/JUCE`).
On Linux (Debian/Ubuntu): `sudo apt install libasound2-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxext-dev libxi-dev libfreetype-dev libfontconfig1-dev libjack-jackd2-dev lv2-dev`

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Output in `build/SpinDrum_artefacts/Release/`: `Standalone/`, `VST3/SpinDrum.vst3`, `LV2/SpinDrum.lv2` and, on
macOS, `AU/SpinDrum.component`. For a universal macOS build add `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"`.
Tests: `ctest --test-dir build -C Release` (on a headless Linux: `scripts/run-gui-tests.sh ctest --test-dir build`,
which needs `xvfb` and `openbox`).

## Building on GitHub

The workflow (`.github/workflows/build.yml`) runs on demand: a push to a work branch builds the Linux Standalone
only; a `v*` tag or a manual run (*Actions → Build → Run workflow*) builds the three platforms with every format,
runs the tests and pluginval, and a tag also creates the Release with the packages.

## Contents

- `plugin/Source/` — plugin code (the spin engine in `dsp/`, user interface in `ui/`).
- `plugin/tests/` — engine tests, integration tests (processor + editor) and a VST3/LV2 test host;
  `data/Rided0.wav` is the demo sample of the original.
- `packaging/` — macOS signing script used by the CI.
- `docs/ORIGINAL.md` — analysis of the original Director app; `docs/DESIGN.md` — structure of this version;
  `docs/DECISIONS.md` — decisions; `docs/STATUS.md` — status (read first).
- `docs/macos-signing.md` — how to sign and notarize the macOS builds.

## License

GPL v3 or later (`LICENSE`). JUCE is used under its AGPLv3 option.
