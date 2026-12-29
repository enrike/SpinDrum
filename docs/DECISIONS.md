# Decisions

Decisions taken with the owner while building SpinDrum. Shared ones go to ixi-juce-guide.
Numbers refer to the questions in `docs/ORIGINAL.md` §7.

## From the analysis of the original (2026-12-12)

- **Port scope**: the spins (objects, interaction) and the sound process are ported; the Director GUI is not.
  The UI follows ixi-juce-guide (top bar, right panel in cards, toasts, sessions…).
- **(2) Spins**: at most **10**, as in the original.
- **(3) Pitch**: semitones; adjustable range (`pitchMin` / `pitchMax`, default −24…+24) and the common pitch
  Grid (Off / Cents / Scale / Harmonic + Scale menu, same as Slicer and Lauki) instead of "Microtones".
- **(4) Speed**: a global tempo in BPM (follows the host in a DAW) and per spin the length of a turn in beats;
  Sync to the host position while its transport plays, free at the tempo otherwise (`docs/DESIGN.md` §3).
- **(5) Direction**: clockwise only.
- **(6) Volume**: in dB, as the other apps; the spin's size still shows it.
- **(7) Look**: N squares on a ring + the numeral, as the original; the numeral turns with the spin (upright since 2026-12-21, see below); squares
  white, flashing in the shape's colour for 100 ms on each hit; a faint 12 o'clock mark on the field.
- **(8) Snapshots**: no "displays"; sessions as in the guide.
- **(9) Bugs of the original** (`ORIGINAL.md` §6): all fixed.
- **(10) Polyphony**: hits of the same spin overlap (no retrigger cut).
- **(11) MIDI**: none for now. Keep in mind for later (MIDI out of the hits, MIDI in to create / restart spins).
- **(12) Demo sample**: only `Rided0`, extracted from the original movie, goes into the repository.

## App structure (2026-12-12)

- `docs/DESIGN.md` approved by the owner.
- **Keys**: R = Sampling (guide, as every app); S = stop the sounds of the selected spins (R in the original);
  Space = pause / resume all rotations; M removed (the pitch Grid replaces Microtones). The rest as the original.
- **Q (restart)**: on the next beat, so restarted spins start together on the beat.

## First version, v0.1.0 (2026-12-12)

Taken while building; the owner can change any of them.

- **Number keys**: a number held + click creates a spin with that many squares; releasing the number without
  having created a spin changes the shape of the selected spins (and of the next new spins). So one key does
  both without clashing.
- **Hold**: the panel's Hold is a toggle per spin; E held is momentary for the selected spins, like the
  original's Hold button. (Changed 2026-12-15, see below.)
- **Esc**: closes the help, otherwise stops all sounds (as every ixi app), not "deselect". (Changed 2026-12-26: "Esc never stops the sound" below.)
- **Right-click a spin**: mute / unmute (guide convention). Changed 2026-12-21: a context menu, see below.
- **Space**: pause / resume every rotation (the sounding hits go on); also shown as a PAUSED badge. (Changed 2026-12-26: "Play / Stop" below.)
- **Look**: default background `#dde1e7` (light grey-blue, the guide's palette); spin size linear in dB between
  52 and 112 px (the original's range), scaled with the field; each shape (number of squares) flashes in
  its colour from the original's `gBlinkColors` table; shape 7 flashes `#9600c8` because the original gave it
  the same blue as shape 5. With many squares the squares get smaller so they never touch.
- **Time**: a free clock anchored to the sample count (the same hits whatever the block size); with Sync to
  host and the host playing, every spin is placed by the song position. Each spin's offset is saved with the
  session / DAW project, so a project plays the same hits every time it is opened.
- **Exact beats**: square positions use a tiny epsilon (1e-9 of a square), so a hit that falls exactly on a
  beat sounds on that sample even when the host's position has rounding noise.
- **LV2**: JUCE's LV2 wrapper passes the song position in samples but not in beats (it drops the host's
  `time:beat`); SpinDrum then computes the beats itself (VST3 / AU get them from the host). See "LV2 and tempo
  changes" below (2026-12-15).
- **Recordings** (SAMPLING) go into the library, onto the selected spins and become the sample of the next new
  spins, as Lauki puts them on the selected pad.
- **Pitch grid Cents** as Lauki: marks on the left of the field and spins stick to them, every 10 cents when
  they are 2 px apart or more, else every 50 cents (10-cent steps alone were too small to see).
- **Voices**: 32 voices; when all are busy the oldest is faded out in 5 ms.
- **MIDI input** is declared (empty) so every host treats SpinDrum as an instrument; it does nothing yet
  (decision 11). In VST3 JUCE therefore also lists MIDI CC parameters, as in the other apps.

## After the first tests (2026-12-13)

- **Session dialogs**: `*.json;*.JSON`, as the guide's template (Linux file choosers are case-sensitive).
- **README**: same shape as Slicer's README (intro, how it works, platforms, download / install, building,
  GitHub builds, code structure, differences from the original, license).
- **Selection mark** (guide §3, common rule from the Circles session, owner's word): a circle apart from the
  spin, blue `#2563eb`, 1 px, 3 px outside its squares, with a 1 px white line inside (was a dotted square);
  the selected spins are drawn on top of the others and are found first by a click.

## Tests in Ardour (2026-12-15)

- **Play on a hit**: when the host starts, loops or seeks right onto a square, that hit sounds on the first
  sample, as it would if the song had been playing before it (play from bar 1, a loop that starts on a beat).
  Anywhere else a jump still places the spins silently. A spin created in the same block follows its own
  phase and play-now flag. Before, the first downbeat was silent when playing from the start of the song.
- **LV2 and tempo changes** (owner: "corrige el desfase LV2"): while the song plays on (each block starts
  where the last one ended) the beats are added up block by block at each block's tempo; after a start, seek
  or loop they come from the position in samples at the current tempo. Play from the start of a song with
  tempo changes: on the grid, within one block at the old tempo per change (Ardour, blocks of 1024,
  120 -> 100 BPM: 153 samples = 3 ms, was 19200 = 0.4 s). Starting in the middle of the song after a tempo
  change is still off the grid (the wrapper gives no beat to start from); VST3 / AU are exact there.
- **Hold is momentary** (owner, 2026-12-15): the panel's Hold is a button that holds the selected spins while it
  is down, the same as E held, as the original's Hold button; the per-spin Hold switch is gone (and the
  `hold` field of sessions: ignored when read, no longer written). It is how a spin is left a little behind
  another one, as a DJ's hand on a record; with Sync the lag is kept as the spin's offset in the song.

## Shared look (2026-12-17)

The owner reviewed the design of every ixi app (GrainBox `docs/DESIGN-REVIEW.md`, guide branch `look-decisions`)
and decided a shared look; the owner confirmed the seven changes for SpinDrum.

- **Pitch Range + Grid** moved from GENERAL to SETTINGS & SESSIONS, after the Session rows, then
  **Background | Hide Guides** (guide §3 order). The label stays "Pitch Range", format `-12 to +12 st`.
- **Pitch Range default ±12** (was ±24, decision 3 above): parameters, `reset to default`, double-click, sessions
  without a range. Sessions and DAW projects saved with a range keep it.
- Pitch (X) and Pan (P) stay in GENERAL: they are play-time switches with their own keys, not settings.
- **Empty Sample menu**: "— Choose or import audio —" (was "No samples").
- **Background swatch**: no hex label; the hex is in its tooltip ("Field colour #dde1e7. Click to change it").
- **Region**: the guide's `templates/ui/RegionEditor.h` (`ixi::ui::RegionSection`, Lauki's design) replaces
  SpinDrum's own copy: labels `In 0.00s (0%)` | `Dur: 0.00s` | `Out 0.00s (100%)`, a click outside the band moves
  the nearest edge, Full or a double-click resets it with a toast. The region is per-spin state, not a host
  parameter, so the gesture callbacks are not used.
- **Top bar**: the ixi logo is the site link (`ixi::ui::LogoLink`); the `www.ixi-audio.net` text link is gone.
  Hide Panel has the panel icon and the text, 104 px. No Play / Stop button in SpinDrum (the spins always turn).
- `IxiUiKit.h` copied from the guide (adds `playIcon`, `stopIcon`, `panelIcon`, `LogoLink`).

## Slicer's code review (2026-12-21)

Points sent by the Slicer session (Slicer v0.4.1, guide §6, §10); the owner said to apply them.

- **Bypass = silence**: `processBlockBypassed` clears the buffer (JUCE's default leaves the input in it).
- **Output channels from the output bus**: the buffer has max (inputs, outputs) channels, so a mono output with a
  stereo input now gets the mono downmix on channel 0 (before, only the left channel was heard).
- **Rec WAV**: stopping with nothing recorded (no block reached the file) deletes the file and says "Nothing was
  recorded." (24-bit stereo, try-lock and frame count were already as the guide).
- **Sample loading**: files longer than **10 minutes are refused** with a toast (they were cut to 10 minutes); the
  memory is reserved with a `std::bad_alloc` catch ("not enough memory" toast instead of ending the app or the
  host); files are read straight into the sample in chunks of 1M frames (no second copy while loading) and the
  loader stops between files and chunks when the model is destroyed.
- **SAMPLING recorder**: `process` returns at once before `prepare()` (it looped forever with an empty buffer).
- **Idle repaints**: `IxiUiKit.h` copied from the guide's `main` (buttons repaint only on a real change); the
  waveform peaks are copied only when the sample changes.
- **Master volume**: smoothed only while it moves, then one plain gain per block; the one-pole snaps to its target
  in the last 0.01 % (in float it stalls short of it).
- Not applied: host gestures left open (§10) — SpinDrum opens and closes a gesture on each change, no drag keeps
  one open.
- Tests: a robustness step in the plugin tests (bypass, mono output with a stereo input, Rec WAV format and frame
  count, nothing recorded, recorder before prepare, a file over the limit). `scripts/asan-build.sh` from the guide.
- macOS notes: right-click → Open is not enough on macOS 15 (Sequoia) and later (*Privacy & Security → Open
  Anyway*): README and the Release-notes rule in CLAUDE.md.

## Context menu (2026-12-21)

- **Right-click a spin opens its context menu** (owner: like Shell's; was mute / unmute). It acts on the selection
  when the spin is part of it, otherwise it selects that spin first. Order as Shell's (guide §3): header
  "Spin N (k squares)" or "N spins"; the spins' state and sound: mute / unmute, restart, stop sounds, import
  sound…, sound ▸ (library, current ticked); separator; their settings: squares ▸, turn ▸ (current ticked),
  full region (disabled when it is already full), delete spin(s); separator; the whole field: stop all sounds,
  pause all / resume all. Lower case, as Shell. Right-click on empty space: nothing.
- **The numeral stays upright** (owner, 2026-12-21; changes decision 7a): only the squares turn. It is a little
  cheaper to draw (no rotation of its path).
- **Menu order, as Shell's (the guide's standard)**: header; the sound: mute / unmute, reverse sound (ticked),
  import sound…, sound ▸, copy sound to ▸; separator; this app's own: restart, stop sounds, squares ▸, turn ▸,
  full region, clone spin(s), delete spin(s); separator; the whole field: stop all sounds, pause all / resume all.
- **Right button: a click opens the menu, a drag copies the sound** (owner, 2026-12-21: a way, the same in every
  app, to take the sound of one object to another; the menu alone is no good when the objects cannot be told
  apart). Right-drag (Ctrl-drag on a Mac) from a spin onto another: it gets the sound (sample, region, reverse).
  Dropped on a selected spin, every selected spin but the source gets it. Feedback: the copy cursor, a dotted
  line from the spin to the pointer, the spins that will get it ringed in blue; a toast says what was copied.
  On the field, on itself, Esc, or a lost mouse-up: nothing. Less than 4 px is a click, and the menu now opens at
  mouse up. The press selects nothing (the selection may be the target). Because the spins have numbers, the
  menu also has "copy sound to ▸" (spin N), to that spin alone.
- **Clone spin(s)** (owner: as Lauki's Clone pad): in the menu; a copy of each selected spin (everything but its
  place and phase) the widest spin's size + 8 px to the right (to the left at the edge), same pitch; it sounds at
  once like a new spin; the copies get selected; up to 10 spins (a toast says when the maximum stopped it).
- **Reverse** (owner, 2026-12-21): per spin, in the SPIN card (Reverse, violet as Lauki's REV) under the sample,
  and in the menu (reverse sound). The voice plays its region from the end to the start at a negative rate, with
  the same attack, end fade and length. New spins take the panel's; saved in sessions and the plugin state
  ("reverse", absent = forwards); copied with the sound. No key (R is Sampling).
- **Audio files dropped on a spin** (owner, 2026-12-21, for every app with items tied to sounds): the first
  file goes to that spin, or to the selection when the spin is selected (the same rule as the right-button
  drag); all of them go to the library. The selection does not change, and the panel's sound changes only
  when the selected spin got it. While dragging over a spin, the spins that will get it are ringed and a label
  at the top of the field says "Drop here: spin N (k squares) gets this sound" instead of the full-window
  overlay; elsewhere it works as before (the selected spins and the panel get it).

## Pitch references always in view (2026-12-22)

- Owner: with a narrow Pitch Range (zoom) the numbers on the field disappeared, because only the octaves (-12, 0,
  +12...) had one. Now the numbered references follow the range: the widest step of 12, 6, 3, 1, 0.5 or 0.1
  semitones that leaves **at least 3 numbers inside the field** (`pitchLabelStepCents` in `dsp/PitchGrid.h`, also in
  the guide's template). So ±12 shows -6, 0, +6; +1 to +8 every semitone; +4 to +5 every 10 cents (`+4.5 st`).
- With Off and Cents each numbered reference has its line; with Scale and Harmonic the full lines stay for the
  grid's own notes and the reference is a short tick at the left. Harmonic also shows the semitones now; its
  h1, h2... labels moved to the right side (guide §3).

## SAMPLING Gain (2026-12-24)

- Owner: as the other apps (guide §6, from Circles). A **Gain** slider under Source: -24 to +24 dB, step 0.1,
  double-click = the default, one value per source, kept with the card's settings (plugin state, `recGain_<source>`).
  It is applied before the meter and Start at, so they show what is recorded.
- Defaults: 0 dB for the inputs, **+6 dB** for the two sources with SpinDrum's output. That is the loss of one lap: a
  spin plays at -6 dB; a stereo recording at the centre with the master at 0 dB loses nothing else. The plugin tests
  sample the output into the spin that plays it four times in a row and compare the level.
- With Input + SpinDrum output the same gain raises the input too.
- The panel is 26 px taller: the window opens at 1280x990 (was 960), so it still fits without scrolling (guide §4).
- A change while recording ramps over one block (no click).

## Full screen (2026-12-24)

- Owner: as the guide (§3 "Full screen", from Circles). Only the field, with the **Full Screen** button (after Hide
  Panel), **V** or **F11**; Esc, the same keys or "Exit Full Screen" (shown while the pointer is within 60 px of the top)
  come back. Not saved. In a plugin the field fills the plugin's window.
- **The Esc that leaves does not stop the sound**, not even held down: that key is ignored until it is released
  (`fullKey`, asked to the X server as the other held keys). The same for V and F11, so auto-repeat does not flicker.
- **JUCE**: the guide's `FullScreen.h` / `.cpp` and `MaximiseButton.h` (from Slicer, ixi-juce-guide#38; SpinDrum's own first
  version did the same and was replaced, so every app has one code). SpinDrum's own, in `setFull`: the title bar's Options
  button is hidden too.
- **Maximise button**: its click left the keyboard focus on the title bar, so no shortcut worked until a click on the field;
  now it gives it back (guide). Found with the guide's `scripts/full-screen-check.sh`.
- The Full Screen button hides when the top bar is too narrow for it; the keys always work.

## ALL SPINS: the SPIN card with nothing selected (2026-12-24)

- Owner (guide §3 "What the item cards act on", from Circles; proposal approved): with none selected the SPIN card acts on
  **every spin**, with the badge ALL SPINS in solid amber, 11 px; the card stays white (it only set the next spins before). Badges: NEW SPINS (no spins), SPIN n, "3 SPINS",
  ALL SPINS (none selected, or all of them when there are two or more: a lone selected spin stays "SPIN 1").
- **Volume** of several spins is relative: the slider shows the loudest and moves them all; `GainMix` remembers the
  distances until something else changes one of them, so the ones that reached -60 dB come back. Double-click: all at
  -6 dB. A / W go the same way. The other controls give the same value to all; mixed values light nothing.
- Restart, Stop sounds, Hold and the keys Q, S, E, Z, A / W act on all too. Region and clone need a selected spin;
  Region says "Select a spin" in place of the waveform (guide §3, 25 Dec 2026). With no spins it stays on: it prepares the first one.
- **Delete** (guide a80f78d, owner; at first it never acted on all): the button follows the badge. Selected spins go at
  once; all of them, with none selected, only after "Sure?" (3 s). Clicks less than 0.6 s after the previous one neither
  ask nor confirm; selecting a spin takes the question away. The Del key only deletes selected spins.
- Where SpinDrum differs from the guide or the guide says nothing (owner's OK):
  - With **no spins** the card is not disabled: it prepares the first one, as before (NEW SPINS).
  - A sound **loaded or recorded** with none selected goes to the library and the next spins, never to all.
  - The **number keys**, arrows and Del with none selected do as before: a number sets only the next spins' shape.
- The next spins take the values given to all. What is lost: preparing the next spin with other values while there are
  spins; create it (it gets selected) and change it.
- `IxiUiKit.h` got three additions, to offer to the guide: `Badge::Tone::all`, `SegmentedToggle::setMixed()` and
  `ConfirmButton::asks` / `minGapMs`.

## Cards that fold (2026-12-24)

- Owner (guide §3 "Cards that fold", b651433, from Circles): SETTINGS & SESSIONS is two cards; SAMPLING, SESSIONS and
  SETTINGS open and close with a click on their title line, the meter and the badges included. First time: SETTINGS open,
  the other two closed. Kept in the plugin state (`openSampling`, `openSessions`, `openSettings`), not in the session
  files; `reset to default` and `new session` do not touch them.
- `reset to default` moved from `SessionRow` to the last row of SETTINGS. SESSIONS closed shows the session's name, cut with
  an ellipsis; SETTINGS the scale or the grid, nothing when it is Off.
- Heights at 1280 wide: 833 px as it opens the first time, 997 with the three open. The window still opens at 990 (946 for
  the panel), so with the three open it scrolls; a taller window would not fit a 1080 px screen.
- To offer to the guide: `FoldHead` (`IxiUiKit.h`) and `SessionRow.h` without `reset to default`.

## The SPIN card does not show a colour (2026-12-24)

- Owner: the guide's "The colour of the item" (§3, 4aad1b2: a square of the selected item's colour before the card's title)
  does not apply here. The spins are white and only flash, 100 ms on each hit, in the colour of their shape, so the
  square would not tell which spin is selected.

## Background image (2026-12-24)

- Owner, for every app with a field (guide §3, SETTINGS, d110f38): a picture of the user's behind the field, "for scores etc.".
  PNG or JPG, `Load Image` or dropped on the window (also over a spin). Amount 35 %, Fit Stretch. It never touches the sound.
- `ixi/look/BackImage.h` (the guide's since e16c8fc) reads, reduces and draws; `Model::fieldImage` holds the current one. Reading is
  done on the loader's thread, and only the last request counts.
- **Phones' photos**: JUCE ignores the orientation the camera writes (EXIF), so they would lie on their side; `BackImage` turns
  them. The header is read first and pictures over 100 megapixels are refused, before they take the memory.
- **Sessions link it, like the samples** (owner, guide §3, 24 Dec 2026; the first version carried a copy): `settings.image = { path,
  name, amount (0..1), fit ("stretch" | "crop") }`, also in the plugin state; no image data. Found by its path, or by its name next to
  the session file (`SessionStore::resolveFile`). Not found: the plain colour, its name in the toast, and the link stays, so that
  saving again does not lose it. A file changed since then is read again.
  - Sessions with the copy inside (`data`, no `path`) still open and keep it. The first trial build (ad6253c, never released) kept the
    copies apart in its plugin state (`IMAGE` children): they are given back to their sessions.
  - The guide's `BackImage.h` (e16c8fc) only reads (`load`, `unpack`), up to 3840 px on the longest side instead of 1600 (153b2d7), and scales it so that the
    thin lines of a score weigh the same all over; before, some came out with a third of the ink of others.
- **Dropping**: a folder's pictures are ignored (sample folders often bring a cover). With several images, the first. A session
  dropped with an image: the session first, then the image.
- The field's cached layer (colour, image, guides) is now drawn at the screen's real scale, so image and guides are sharp on a
  high-density screen. The ink is white or black by the colour and the image together (`Model::isFieldDark`).
- Panel at 1280 wide: 860 px as it opens the first time, 910 with an image; it still fits in the 946 of the default window.

## In step with the guide (2026-12-24)

- Owner (guide §1 "Stay in sync"): no app goes its own way. What several apps will have is agreed in the guide first, the
  files of `plugin/Source/ixi` stay identical to its `templates/`, and STATUS says which guide commit the app follows.
- The panel follows the guide's measures: 5 px between widgets (three rows had 6) and 1 px between two sliders in a row
  (SAMPLING: Gain and Start at, the only pair).
- SpinDrum's differences with the guide, all with the owner's yes: "ALL SPINS" (no spins, loading, number keys) and the
  colour of the SPIN card, above.

## Seven more scales (2026-12-24)

- Owner, SpinDrum first (guide §3, 028d0e3): Phrygian, Spanish, Harmonic minor, Pelog, Iwato, Bhairav and Diminished, after
  the nine there were. `PitchGrid.h` is now the guide's file, unchanged, in `ixi/snippets/` (SpinDrum had its own copy).
- Pelog has its real tuning (0, 120, 270, 670, 785 cents), so the field draws the notes with `forEachScaleNote`, not semitone by
  semitone. The line, the place where a dragged spin lands and the pitch it plays are the same (tested at +6.7 st).
- Sessions and plugin states keep the scale by its id, so the old ones open as they were. Two things do change:
  - **Automation of `Scale` recorded in a DAW** may point to another scale: the host keeps it as 0..1 and the list is longer.
    To say in the Release notes.
  - A spin exactly halfway between two notes, below 0 st, now takes the upper one, as it always did above 0 st (all the
    old scales compared at every cent of every range: only these exact ties differ).

## Sliders pixel by pixel (2026-12-24)

- Owner (guide §3): each pixel of a slider is a value of its own; the text may be rounded, the value applied is not. Only
  Amount (1 %) and Start at (1 dB) were coarser: both are continuous now. Volume, Tempo, Gain and the master volume already
  had steps (0.1) finer than a pixel, also in the host parameters. Pitch Range stays in whole semitones, its natural step.

## Presets (2026-12-24)

- Owner (guide §5): four sessions inside the app, `presets/1 Calm.json`, `2 Rhythm`, `3 Melody`, `4 Extreme`, without samples. A session
  without the `samples` key keeps the user's library and background image (`applySessionJson`, `keepSounds`); the ones the app
  saves always have the key, so they behave as before.
- The spins are made anew, so "each keeps the sound it has" goes by the spin's number: the new spin 1 takes the sound of the old
  spin 1. The ones without any take the current sound. With several samples in use, the preset plays with all of them.
- **Nothing loaded**: the spins are silent and the toast says to load a sample; that first load goes to all of them, also with none
  selected (`soundForSilentSpins`). It is the one exception to "a sound loaded with none selected is for the next spins", and
  only right after such a preset: the toast has just promised it.
- What they are: 1, four spins with turns of 8 to 24 beats at 60 BPM, one of them reversed. 2, a bar of 4 at 112 BPM: 4 against 3
  and 5, with an off-beat. 3, one note per spin in the minor pentatonic, with turns of 4, 5, 6 and 8 beats, so the melody changes. 4,
  ten spins over the whole range on the harmonic series, up to 40 hits per beat at 180 BPM.
- They start a tenth of a beat before the first hits, so that something sounds as soon as they load.
- The owner listened to the four with Rided0 (25 Dec 2026): all OK, only a little loud; every spin is 3 dB lower since.
- Levels: with one second of sine at full scale, all under 0 dBFS (tested, 20 s each). A long and loud sample overlaps with itself
  more and can go over: there was no limiter then (since 2026-12-28 there is one, at the end of this file).

## Errors in red (2026-12-25)

- Owner (guide §3, 1f85c9d and ecf5a07; first asked for in Slicer): what **could not be done or found** is a red message that stays 5 s, with the guide's
  `Toast.h` unchanged. `notifyToast (text, true)`; the listeners get `toast (text, isError)`.
- Red here: samples or background image missing (also after "Session "x" loaded."), audio or images that cannot be read, files over the
  limit, a full library, a session that cannot be applied or written, files that are not SpinDrum sessions, Rec WAV or SAMPLING that cannot start.
- Grey, as warnings: the maximum of 10 spins, nothing selected, a spin without a sound to copy, "Nothing was recorded.", "Nothing
  imported." after a cancel, recording only the output for lack of an input, a preset with no sample loaded yet.
- For the sessions, `SessionStore::messageIsError` (proposed from here); `Model::selectSession` also sets it when a sample or the image is missing.
- Sessions dropped on the window go through `SessionStore::importFiles`, as the dialog: the message now ends with "Imported N session(s)." too.

## Esc never stops the sound (2026-12-26)

- Owner (guide §3, e1d73c7): pressed by mistake it would leave a concert in silence. Each press does one thing, the first that applies: cancels
  the drag, closes the menu or Help, leaves a text box, leaves full screen, clears the selection, nothing. It replaces "stops all sounds".
- Cancelling a drag: the spins go back to where they were, the box leaves the selection there was before it, a sound is not copied.
- With the mouse button down on something else (a slider, Hold), Esc does nothing: without the selection they would act on every spin.
- **One press held down is one press** (`escDown`), also when a menu took it: its auto-repeat does not reach the selection.
- A toast is not closed by Esc: the one of full screen says "Esc or V: back", and that is what Esc does.
- To silence everything: Stop (Space), see "Play / Stop" below, or S with no spin selected.

## Panel and Full Screen: only the icon (2026-12-26)

- Owner (guide §3, ac33e4d): no text, 32 px each, with the guide's `setPanelButton` and `setFullScreenButton`; the tooltip says what they do. It
  replaces "Hide Panel has the panel icon and the text, 104 px" and the "Full Screen" text button. "Exit Full Screen" keeps its text.
- Full Screen is always in the bar now ("Play / Stop" below).

## Play / Stop (2026-12-26)

- Owner (guide §3, b91be1b): the button of the other apps, left of the master box, and Space. Stop holds every spin and fades out what sounds (30 ms);
  Play goes on from where they were. It replaces "Pause all", "Stop all sounds" (GENERAL and the spin's menu, which now has one item, stop / play)
  and the PAUSED badge. "Stop sounds (S)" stays.
- The engine does the fade (`Params::paused`), not a command: a hit of the block before Stop cannot escape it.
- As with the old pause: the app opens playing; a session or preset opened while stopped stays stopped, `new session` plays; a spin created while
  stopped waits for Play; with Sync, the time stopped is kept as the spins' lag in the song, as with Hold.
- **Narrow windows**: the bar did not fit under about 1020 px (the master box went over the title). Now the buttons always stay and the numbers go, in this
  order: the L / R peaks, the Vol value, the voices. At the narrowest, 820 px, everything else fits.

## Copy sound and copy all (2026-12-26)

- Owner (guide §3, e0eb980): "copy all to ▸" in the menu, and the right-button drag with Shift. It copies the sound (sample, region, reverse), the squares,
  the turn and the volume. The other spin keeps its place (pitch and pan), number, mute and selection.
- **It also keeps its angle**: with the same angle the two would hit at the same time, as one. To put them together: Restart (Q).
- **A spin without a sound** copies the rest and the other one keeps its own sound: a drag must not leave a spin silent. The label says "copy all".
- The label next to the pointer follows Shift during the drag, also with the mouse still; what it says at the release is what is done.
- "delete spin" in rose. The spin's menu now has the app's colours (white, guide §3): it was dark, JUCE's default, because a menu does not take the look
  of the component that opens it.

## The guide's rows of 26 and 27 December (2026-12-28)

- **Limiter** (guide §6, `ixi/source/Limiter.h`): after Vol and before the meters, Rec WAV and SAMPLING. `Limiter` ON | OFF is the last row of SETTINGS, over
  `reset to default`; an amber label says how much it turns down. On by default, also for older sessions and states: only those that went over 0 dBFS
  sound different. The meters are now computed after it (`SpinEngine::meter`).
- Everything comes out 3 ms late, on or off, and the plugin tells the host (`setLatencySamples`). In the Standalone nobody makes up for it.
- **In Ardour the synced hits come 3 ms after the beat** (8.4, exported next to a reference click: 144 samples in LV2, 138 to 151 in VST3; every hit is there, also with a
  tempo change and reversed). Ardour knows the latency and moves audio and MIDI ahead, but it gives a plugin the song position of its output, not of its input
  (`Route::process_output_buffers`), so what a plugin places by that position is late by its own latency. Left as it is: 3 ms are not heard, and other hosts
  may give the other position.
- The four presets carry `"limiter": true`. The test of their level turns it off, or it would always pass.
- **Pitch Range**: the guide's `RangeSlider`. Dragging between the thumbs moves the whole range.
- **The mouse wheel** changes no value: over a slider or a menu it scrolls the panel.
- **Standalone on Linux with JACK**: the guide's `SystemSoundCard.h` in place of our `preferJack`: the system's default card at every start, until the user chooses one.
- **Recordings end when the sample rate changes** (SAMPLING and Rec WAV); what there was is saved, and it is told in red.
- **Two fixes of threads**: a host that asks for the state while a new one is being applied gets the new one; SAMPLING stopped just when the sound starts it stays stopped.
- `R` held counts once. A value that is not a number, from a host, takes the parameter's default: in Vol it left the engine silent for ever.
- 0 is written without a sign in dB and semitones: the value is rounded first.

## The sound inside the app (2026-12-28)

- `plasma`, given by the owner for this, who confirmed that it may be distributed (guide §4, SYNC row 26). `plugin/Resources/plasma.flac`: 1.54 s, stereo, 44.1 kHz, 16 bits. The owner's file was an ADPCM WAV
  with its peak at -5 dB; raised 2 dB, to -3, the peak of `Rided0` (owner: "normalise it if needed"). Nothing else was changed.
- As in Lauki and StockSynth: only at the first start (a state without it does not get it); in the sessions its path is `builtin:plasma`; deleted, it does not come back.
- It is the current sound, and the field stays empty: SpinDrum still starts in silence, and the first spin, or a preset, sounds.
- A version before this one opens a session with it as one with a missing sample.
- **"3 Melody" goes from +13 to +29 st** (it was -18 to +18), so that the melody is heard better (owner, 2026-12-29). The spins keep their places on the field, so
  the notes are others, closer together, still in the minor pentatonic.
