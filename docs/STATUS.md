# Status (handoff between Claude sessions)

Updated at the end of each session. Read it after CLAUDE.md, docs/DECISIONS.md and docs/ORIGINAL.md.

## Where things are (2026-12-13)

- Port of SpinDrum (ixi software, Macromedia Director 8.5, 2003) to JUCE following
  https://github.com/enrike/ixi-juce-guide. Version **v0.1.0** (not released).
- `first-version` (the whole first version, with the analysis of the original) merged into `main`
  (enrike/SpinDrum#1, 2026-12-13). Next work on the branch `next`. Not released yet: a `v0.1.0` tag on `main`
  would publish it (the owner creates the tag).
- First version done, built and tested here (Linux):
  - `dsp/SpinEngine` — spins, free / host clock, Q on the next beat, hold / pause, 32 voices, region, pitch,
    pan, mute / stop fades, saved offsets. `plugin/tests/engine_tests.cpp`: 101 checks at 44.1 / 48 / 96 kHz.
  - `Model` (spins, selection, library, sessions, sampling), `PluginProcessor` (host tempo / position, Rec WAV),
    editor: TopBar, field (`ui/FieldComponent`), panel (`ui/InspectorComponent`: SPIN, GENERAL, SAMPLING,
    SETTINGS & SESSIONS), help, keys and mouse as docs/DESIGN.md §5 and DECISIONS.md.
  - `plugin/tests/plugin_tests.cpp` (processor + editor, snapshots) and `host_tests.cpp` (the built VST3 and
    LV2 loaded by a JUCE host: state, Sync repeatability, hit on the beat, editor). `ctest` 5/5 under
    `scripts/run-gui-tests.sh`.
  - `.github/workflows/build.yml` from the guide (CI on demand), README, `docs/screenshot.png`.
- The original files (`spinDrum9.dir`) are not in the repo; only `plugin/tests/data/Rided0.wav` (owner's word).

- Owner tests of the Linux Standalone: group drag now snaps every spin to the grid; the crash deleting a spin
  (removeSpins erased from `selected` while walking it) is fixed; Load Sample(s) lists upper-case files
  (RIDED0.WAV). The owner says all is OK. Address + UB sanitizer run of the tests: clean.
- Lauki, Slicer and SonicPen sessions were told about the case-sensitive Linux file chooser filter (owner's word).

- CI: Windows runners no longer have `unzip`; pluginval's zip is opened with `7z` there (Lauki #20; now also in
  the guide's template, ixi-juce-guide #11).
- (2026-12-13) Session dialogs list upper-case files too: `"*.json;*.JSON"`, copied from the guide's
  `SessionStore.h` (ixi-juce-guide #9). README rewritten in the shape of Slicer's (how it works, building,
  GitHub builds, code structure, differences from the original, license).
- First full CI run (manual, 93f50e8, run 49080324041): Linux and macOS pass (tests + pluginval); Windows built
  but one plugin test failed: it looked for "moved/tone.wav" in the path, which uses backslashes there. Fixed in the
  test (compare folder and file names); the app itself found the moved sample.
- Second full CI run (manual, 8863f87, run 49081889702): **all green**, Linux, macOS and Windows build every
  format, pass the tests and pluginval (also the `7z` step on Windows).

## Pending

- Branch `selection-mark` (from `next`, pushed 2026-12-14, not merged): the guide's new selection mark (blue
  circle, selected spins on top). Built, tests 5/5, screenshot shown to the owner. Local branch `next` is
  contained in it: continue from `selection-mark` and merge it when the owner says "mergea".
- Guide: branch `session-context` of ixi-juce-guide (pushed, not merged): new working rule "say when a
  session's context is getting too long" (README §1, templates/CLAUDE.md).
- Release v0.1.0 when the owner asks (tag on `main`, created by the owner).
- Not tried in a real DAW yet: Sync with Ardour / Reaper / Bitwig (LV2 computes the beats from samples, see
  DECISIONS.md), sampling from a host input.
- Later (owner: "could be interesting"): MIDI out of the hits / MIDI in.
