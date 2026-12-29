# Status (handoff between Claude sessions)

Updated at the end of each session. Read it after CLAUDE.md, docs/DECISIONS.md and docs/ORIGINAL.md.

## Where things are (2026-12-22)

- Port of SpinDrum (ixi software, Macromedia Director 8.5, 2003) to JUCE following
  https://github.com/enrike/ixi-juce-guide. Version **v0.3.0** (released 2026-12-26).
- `first-version` (the whole first version, with the analysis of the original) merged into `main`
  (enrike/SpinDrum#1, 2026-12-13).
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
- (2026-12-14) `selection-mark` (the guide's selection mark: blue circle 3 px outside the spin, selected spins on
  top) tried by the owner on the Linux Standalone (run 49388298767) and merged into `main` (enrike/SpinDrum#2).
  Next work on the branch `next`, started from `main`.
- (2026-12-14) Guide: `session-context` merged (ixi-juce-guide #18): say when a session's context is getting
  too long; the rule is copied into CLAUDE.md.

- (2026-12-15) Ardour 8.4 (Ubuntu package) tested here, headless: sessions made with `ardour8-lua` (Dummy
  backend, a MIDI track with SpinDrum), the plugin state written into the session (LV2: `plugins/<id>/state1/
  state.ttl`, key `<LV2URI>:StateString`; VST3: the `<chunk>` preset in the `.ardour` file), rendered with
  `ardour8-export` and the hit onsets measured against the beat grid (scripts in the session scratchpad, not in
  the repo). Results:
  - Bug found and fixed (branch `daw-ardour`): playing from the start of the song (ppq 0 exactly) skipped the
    first hit; a jump placed every spin silently. Now a host start / loop / seek right on a square plays it
    (DECISIONS.md). Engine tests: 4 new checks that fail without the fix.
  - LV2, one tempo: every hit exactly on the grid (0 samples). LV2 with a tempo change (120 -> 100 BPM at beat
    8): the hits follow the new tempo but shift off the grid (2/3 beat here), as written in DECISIONS.md (JUCE's
    LV2 wrapper gives no ppq). 120 -> 90 looked exact only because 8 beats at 120 = 6 whole beats at 90.
  - VST3 with the same tempo change: on the grid, within +-6 samples (Ardour's position is in ticks, 1920 per
    beat; inaudible).
  - Gotcha: a SpinDrum.lv2 copied into `~/.lv2` (for Ardour) makes the host test fail ("the binary contains
    one plugin": two bundles with the same URI). Remove it before `ctest`.

- (2026-12-15) `hold-momentary` (with `daw-ardour` and `lv2-tempo`: play on a hit, LV2 tempo changes,
  momentary Hold) tried by the owner (Linux Standalone, run 49639306090) and merged into `main`
  (enrike/SpinDrum#3). Full CI of `lv2-tempo` (run 49575350061): Linux and Windows pass; macOS not run yet
  (no hosted macOS runner available twice), a retry is scheduled. Next work on `next`, reset to `main`.

- (2026-12-15) Guide: `host-sync` merged (ixi-juce-guide #19, §6 "Following the host's transport").

- (2026-12-15) **v0.1.0 released**: tag on `main` (6028240) created by the owner; tag build (run 49643077470)
  green on the three platforms after re-running macOS (no hosted macOS arm64 runner the first times);
  https://github.com/enrike/SpinDrum/releases/tag/v0.1.0 (pre-release, the three packages; title and notes set
  by the owner on the web).

- (2026-12-17) Branch `look-decisions` (from `next`), local only: the shared look decided by the owner (message from
  the GrainBox session, guide branch `look-decisions` 046228c), all seven changes: Pitch Range + Grid and
  Background | Hide Guides in SETTINGS & SESSIONS, Pitch Range default ±12, empty Sample menu text, no hex label,
  the guide's Region (`RegionEditor.h`), the ixi logo as the site link, Hide Panel with its icon, new
  `IxiUiKit.h` (DECISIONS.md "Shared look"). Tests 5/5 (4 new Region checks), also built with GCC 11 (the CI's).
  Tried by the owner (Linux Standalone, run 50047713031) and merged into `main` (enrike/SpinDrum#6). Next work on
  `next`, reset to `main`.

- (2026-12-17) Release v0.1.1 (the shared look): the owner created the tag `v0.1.1` before the version bump, on
  1c4f553 (`VERSION 0.1.0`). Branch `release-0.1.1`: `project(SpinDrum VERSION 0.1.1)`. Then the tag must be
  moved to the new `main` (guide §8, "Tag created too early"). Its run (50096149550) built Linux and Windows,
  macOS got no hosted runner, so no Release assets. The owner deleted that tag and its Release; `release-0.1.1`
  merged (enrike/SpinDrum#7, 3a08976); the owner tagged `v0.1.1` on 3a08976: run 50155636722 green on the
  three platforms (macOS got a runner this time), https://github.com/enrike/SpinDrum/releases/tag/v0.1.1
  (pre-release, the three packages; notes with the macOS note).

- (2026-12-21) Branch `code-review` (from `next`), local: the points of Slicer's code review that apply
  (message from the Slicer session, owner's OK; DECISIONS.md "Slicer's code review"): bypass = silence, output
  channels from the output bus (mono downmix), Rec WAV with nothing recorded, sample loading (10-minute limit
  refused, bad_alloc, chunks, stop on close), SAMPLING recorder before prepare, idle repaints (new `IxiUiKit.h`),
  master gain, macOS notes (Sequoia). Tests 5/5 with a new robustness step; ASan + UBSan (`scripts/asan-build.sh`)
  and TSan (plugin and host tests): clean. Not pushed.
  Pushed on the owner's word; Linux Standalone build run 50891240556 green. Waiting for the owner's test.
- (2026-12-21) Branch `context-menu` (from `code-review`), local: right-click a spin opens its menu (as Shell's),
  the numeral stays upright, a right-button drag copies a spin's sound onto another (or onto the selection),
  "copy sound to ▸", clone spin(s) (as Lauki), reverse per spin (DECISIONS.md "Context menu"). Engine 112 checks,
  tests 5/5. Pushed on the owner's word (2026-12-21). Then (local): audio files dropped on a spin go to that
  spin (or its selection). Linux Standalone run 50910963716 green; merged into `main` on the owner's word, with
  `code-review` (enrike/SpinDrum#8, 2026-12-21). The guide's rules (menu, sound drag, file drop on an item):
  enrike/ixi-juce-guide#26, merged; the Lauki, Shell and Slicer sessions were told (owner's word). Next work on
  `next`, from `main`.
- The v0.1.1 Release notes on the web now have the corrected macOS paragraph (Sequoia, `xattr` for the plugins);
  checked 2026-12-22.

- (2026-12-22) Branch `release-0.2.0` (from `next`), local: `project(SpinDrum VERSION 0.2.0)`, the guide's release
  step "macOS notes in the Release" in the CI (with the LV2 line), README screenshot renewed. Tests 5/5. Ardour 8.4
  headless export again, 4 squares, a turn of 4 beats, 14 s at 48 kHz (LV2 and VST3; one tempo and 120 -> 100 BPM at
  beat 8; reverse): every hit is there. LV2 exact with one tempo, 153 samples (3 ms) early after the tempo change, as
  expected; VST3 within 13 samples. Loops were not tried in Ardour (engine tests only). Merged
  (enrike/SpinDrum#9). **v0.2.0 released**: tag on
  a647476, run 51010077693 green on the three platforms, the three packages in
  https://github.com/enrike/SpinDrum/releases/tag/v0.2.0 (pre-release). Work goes on in `next`, from `main`.

- (2026-12-22) Numbered pitch references always in view, whatever the Pitch Range (DECISIONS.md "Pitch references
  always in view"): merged after v0.2.0 (enrike/SpinDrum#10; Linux Standalone run 51031594653), not released yet. Guide §3 and `PitchGrid.h` template: merged
  (enrike/ixi-juce-guide#28; #29 GrainBox's exception; #30 non-linear axes, from Slicer). The other app sessions were
  told. Next work on `next`, from `main`.

- (2026-12-24) `sampling-gain`: the guide's **Gain** in the SAMPLING card (enrike/ixi-juce-guide#33, from Circles;
  DECISIONS.md "SAMPLING Gain"): +6 dB by default for the sources with the output. Window opens at 1280x990; README
  screenshot renewed. Tests 5/5; the output sampled four times in a row stays at -15.03 dB. Linux Standalone run
  51546872791 green; merged on the owner's word (enrike/SpinDrum#11), not released yet. Next work on `next`, from
  `main`.
- Guide news read (2026-12-24): side panel measures (#32: 5 px between widgets; some rows here still have 6, not
  changed) and Rec WAV without a dialog (#31: SpinDrum already does it).

- (2026-12-24) Branch `full-screen` (from `next`), merged with `all-spins`: the guide's full screen (ixi-juce-guide#35;
  DECISIONS.md "Full screen"), the first JUCE app with it. Tests 5/5; the real Standalone driven under openbox and KWin
  5.27 (X11), 1920x1080: in and out with V, F11 and Esc (also held), from normal and from maximised, the size and the
  state come back; closing in full screen keeps the normal position. Not tried: macOS, Windows, Wayland, two
  screens, inside a DAW. The guide's Mute + Lock line (#34) does not apply (no Lock). On `all-spins`: replaced by the
  guide's files (#38, from Slicer), and the maximise button gives the keyboard focus back (the shortcuts stopped
  working after it). `scripts/full-screen-check.sh` passes under KWin and openbox.
- (2026-12-24) `all-spins` merged into `main` (enrike/SpinDrum#12, Linux Standalone run 51589128661 green): the SPIN card acts on every spin with none
  selected (ixi-juce-guide#36, #37; DECISIONS.md "ALL SPINS"). Tests 5/5 (30 new checks); not tried by hand in the app.
- (2026-12-24) `delete-all-spins` merged into `main` (enrike/SpinDrum#13, Linux Standalone run 51591538130 green): the Delete button follows the badge (guide
  a80f78d; DECISIONS.md "ALL SPINS"). Tests 5/5; not tried by hand in the app.
- (2026-12-24) `fold-cards` merged into `main` (enrike/SpinDrum#14, Linux Standalone run 51610635648 green): SESSIONS and SETTINGS are two cards and, with SAMPLING,
  they fold (guide b651433; DECISIONS.md "Cards that fold"). Tests 5/5; clicked in the real Standalone under openbox.
- (2026-12-24) `more-scales` merged into `main` (enrike/SpinDrum#15, Linux Standalone run 51657451983 green): the guide's seven new scales (028d0e3;
  DECISIONS.md "Seven more scales"). Next release: say in its notes that automation of `Scale` may move.
- (2026-12-25) `background-image` merged into `main` (enrike/SpinDrum#16): the guide's background image (DECISIONS.md "Background image"), **linked** since the guide's 83406f6. The
  first trial build (run 51618063479) still copied it into the sessions. Tried with a score in the real Standalone under openbox (button, full
  screen, reopening). Not tried: a real drop from a file manager, macOS, Windows, inside a DAW.
- (2026-12-25) `slider-pixels` merged into `main` (enrike/SpinDrum#17): Amount and Start at move pixel by pixel. ThreadSanitizer with the guide's new
  script, on `background-image` (4f8e294): the plugin tests ran whole, 0 reports, exit 0.
- (2026-12-25) `session-presets` merged into `main` (enrike/SpinDrum#18, Linux Standalone run 51749955474): the four presets (DECISIONS.md "Presets"). The owner heard them as audio files: OK, 3 dB lower
  since. Engine and plugin tests pass on
  Linux; the last run of the host tests was just before the 3 dB. Full CI on `main`: see below.
- (2026-12-25) `error-messages`, `panel-fixes` and `shared-widgets` merged into `main` together (enrike/SpinDrum#19, Linux Standalone run 51805606144, the
  owner said to merge; not built yet on macOS and Windows since). `error-messages`: the guide's red error messages (bc6fc97, 4575aa5; DECISIONS.md "Errors in red"). Tests 5/5 on Linux.
- (2026-12-25) Full CI of `main` (8af9fbf, manual run 51784704430): all green, Linux, macOS and Windows (every format, tests, pluginval).
  macOS on the second try: the first time no hosted arm64 runner was free. Its package is not notarized.
- (2026-12-25) `panel-fixes`: the badge of GENERAL is as wide as its text ("FREE (" in a
  DAW), and a click on the panel (background, labels, buttons) no longer gives the keyboard focus to the Turn menu. Tests 5/5 on Linux; the focus
  tried with real clicks and arrow keys in the Standalone, before and after; the badge not seen in a real DAW.
- (2026-12-25) `shared-widgets`: the guide's `IxiUiKit.h` and `BackImage.h` (e16c8fc) replace
  SpinDrum's; its own drawing of Pitch Range is gone (same look), and the background image keeps up to 2560 px. Tests 5/5 on Linux.
- (2026-12-25) `image-lines` merged into `main` (enrike/SpinDrum#20, Linux Standalone run 51814976164, tried by the owner: OK): the guide's new `BackImage.h` (64c6a94, from Slicer): even thin lines in
  a score, up to 3840 px. Tests 5/5 on Linux, with a new check that failed with the old file.
- (2026-12-25) `esc-region-hint` merged into `main` on 2026-12-26 (enrike/SpinDrum#21, Linux Standalone run 51857375108, tried by the
  owner: OK; ASan + UBSan clean): after Esc the shortcuts go on working (they did nothing until the next
  click; guide §10, SYNC row 19), and Region says "Select a spin" when none is selected (guide §3, row 20). Tests 5/5 on Linux; Esc tried with real
  keys in the Standalone, before and after.
- (2026-12-26) `esc-stops` merged into `main` (enrike/SpinDrum#22, Linux Standalone run 51915488630, tried by the owner: OK): Esc never stops the sound (guide §3, e1d73c7, SYNC row 21; DECISIONS.md "Esc never
  stops the sound"). Tests 5/5 on Linux; tried with real keys and mouse in the Standalone under openbox: menu, drag, full screen (also with Esc
  held), deselect, and the shortcuts after it. Not tried: macOS, Windows, inside a DAW.
  Also there: Panel and Full Screen are icons without text (guide ac33e4d, row 22), with the guide's new `IxiUiKit.h`; clicked in the Standalone.
  And Play / Stop in the top bar (guide b91be1b, row 23; DECISIONS.md "Play / Stop"): button and Space tried in the Standalone, which had no sound card
  here, so the silence and the fade are only seen in the tests. The bar now fits from 820 px. docs/screenshot.png still shows the old bar.
  And "copy all" (guide e0eb980, row 24; DECISIONS.md "Copy sound and copy all"), with the spin's menu in the app's colours. Tests 5/5; the menu and the drag
  with Shift tried with a real mouse in the Standalone.
- (2026-12-26) Merged with v0.3.0: the guide's `IxiUiKit.h` with the colour of the menu header (e719c1b); SpinDrum's own line for it is gone. Tests 5/5.
- (2026-12-26) Branch `release-0.3.0` merged into `main` (enrike/SpinDrum#23, 53d59bd). **v0.3.0 released**: tag on 53d59bd, run 51923866310 green on the three platforms (tests, pluginval),
  the three packages in https://github.com/enrike/SpinDrum/releases/tag/v0.3.0. Notes and pre-release set by the owner. `project(SpinDrum VERSION 0.3.0)`, README screenshot renewed (Play / Stop, icons). Built with GCC 11 (the CI's).
  Tests all pass (engine at 44.1 / 48 / 96 kHz, plugin, host with the VST3 and the LV2) and pluginval level 5 on the VST3. Ardour 8.4 headless export again, 4 squares, a turn of
  4 beats, 14 s at 48 kHz (LV2 and VST3; one tempo and 120 -> 100 BPM at beat 8; forwards and reversed): every hit is there. LV2 exact with one tempo, 153 samples (3 ms) early after
  the tempo change, as in v0.2.0; VST3 within 8 samples. Not tried: the plugin's window in Ardour, loops there.
- (2026-12-28) Branch `guide-27-dec` merged into `main` (enrike/SpinDrum#24, cf1b760), after the owner tried the Linux Standalone (run 52286518220): "all OK". The guide's rows 27 to 36 (DECISIONS.md "The guide's rows of 26 and 27 December"):
  limiter at the output, Pitch Range dragged by its middle, the wheel changes no value, the system's sound card (JACK), recordings that end when the sample
  rate changes, two fixes of threads (plugin state, SAMPLING), the AU signed on macOS, the CI's group. Not tried: the sound card part (no card nor JACK
  here), the macOS signing, the limiter by ear.
  Tests on Linux: engine at 44.1 / 48 / 96 kHz, plugin, host (VST3 and LV2), pluginval level 5: all pass; the new checks of SAMPLING, `R`, state, wheel and
  NaN fail with the old code. Ardour 8.4 headless export: every hit is there, 3 ms late (DECISIONS.md).
- (2026-12-28) Branch `built-in-sound` merged into `main` (enrike/SpinDrum#25) on the owner's word: row 26 of the guide, the sound `plasma` for the first start (DECISIONS.md).
  Owner's trial (run 52311433376): all OK but two things. Save gave no file name: JUCE gives zenity none when the folder does not exist (the trial's HOME had no
  Documents); it now starts in the home folder then. And the owner asked for "3 Melody" with a Pitch Range of +13 to +29 (done).
- (2026-12-29) Branch `release-0.4.0` (from `main`, fd2ffd3), **local, not pushed**: `project(SpinDrum VERSION 0.4.0)`, README screenshot. Tests all pass on Linux
  (engine at 44.1 / 48 / 96 kHz, plugin, host with the VST3 and the LV2), also with Address + UB sanitizer; pluginval level 5 on the VST3; Ardour 8.4 headless export: every hit is there, 3 ms late, as
  in DECISIONS.md. Next: push, the manual full build of the branch, merge, and the owner's tag.
- **Guide: dae6e22** (ixi-juce-guide `main`, 2026-12-27). Every file copied from `templates/` is identical.

## Pending

- The three platforms are built only for a release (owner, 2026-12-26). The last one: v0.3.0.
- See the badge "FREE (HOST STOPPED)" in a real DAW: with the plugins of v0.3.0.
- Guide fixes (owner's OK, 2026-12-22): no app uses Alt + drag (Shell: M + drag), and the item rules do not apply
  to Slicer (its layers share one sample). Merged: enrike/ixi-juce-guide#27.
  Shell is implementing the three rules; Lauki has not answered yet.
- Not tried yet: Ardour by the owner (GUI, loops, sync with tempo changes, sampling from a host input),
  Reaper, Bitwig. LV2: a start in the middle of the song after a tempo change is still off the grid.
- Idea (not asked): a fine "nudge" of the selected spins (a few ms per press), for exact lags.
- To think about (owner, 2026-12-25), not decided: the **sound sources** of the Clinamen prototype (called Circles until 2026-12-26) here too, and in which other apps they make sense.
  Circles (`web/index.html`) has six per pad: Sample, Lines, Spectral, Breath, Pluck and Klang, with Detune in all of them. First thoughts, to discuss:
  - SpinDrum: Pluck and Klang fit as they are, struck once per hit and then ringing by themselves; the spin's height already gives the pitch.
    Lines, Spectral and Breath are continuous in Circles: here they would need an envelope and a length per hit. Region and Reverse only mean
    something with a Sample.
  - Other apps: Lauki (pads with pitch and pan) and StockSynth (boxes that play a sample) look like the best candidates; Slicer, Shell and GrainBox
    work on a recorded sound, so less so. If more than one gets them: one DSP file in the guide's `templates/`, agreed there first.
- Later (owner: "could be interesting"): MIDI out of the hits / MIDI in.
